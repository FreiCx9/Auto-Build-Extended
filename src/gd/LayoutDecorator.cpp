#include "gd/LayoutDecorator.hpp"
#include "core/DecorationMatcher.hpp"
#include "core/LayoutRecognizer.hpp"
#include "gd/LayoutReader.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace autobuild::gd {

namespace {

void replaceArrayContents(cocos2d::CCArray* target, cocos2d::CCArray* source) {
    target->removeAllObjects();
    target->addObjectsFromArray(source);
}

void removeObjectsWithoutUndo(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    cocos2d::CCArray* objects
) {
    for (auto* objPtr : geode::cocos::CCArrayExt<cocos2d::CCObject*, false>(objects)) {
        if (auto* obj = geode::cast::typeinfo_cast<GameObject*>(objPtr)) {
            editorUI->deselectObject(obj);
            editorLayer->removeObject(obj, true);
        }
    }
}

void applySelection(EditorUI* editorUI, cocos2d::CCArray* objects) {
    editorUI->deselectAll();
    auto const count = objects->count();
    if (count == 1) {
        if (auto* obj = geode::cast::typeinfo_cast<GameObject*>(objects->objectAtIndex(0))) {
            editorUI->selectObject(obj, true);
        }
    } else if (count > 1) {
        editorUI->selectObjects(objects, true);
    }
}

void restoreHistoryAndSelection(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    cocos2d::CCArray* priorUndo,
    cocos2d::CCArray* priorRedo,
    cocos2d::CCArray* priorSelection
) {
    replaceArrayContents(editorLayer->m_undoObjects, priorUndo);
    replaceArrayContents(editorLayer->m_redoObjects, priorRedo);
    applySelection(editorUI, priorSelection);
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();
}

bool isFlexibleStyleEligible(GameObject const* obj) noexcept {
    if (obj->m_isTrigger ||
        obj->m_classType == GameObjectClassType::Effect ||
        obj->m_classType == GameObjectClassType::Smart) {
        return false;
    }
    switch (obj->m_objectType) {
    case GameObjectType::Solid:
    case GameObjectType::Slope:
        return obj->m_isNoTouch;
    case GameObjectType::Hazard:
    case GameObjectType::Decoration:
    case GameObjectType::AnimatedHazard:
        return true;
    default:
        return false;
    }
}

std::size_t pruneExistingDuplicates(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    cocos2d::CCArray* generatedObjects
) {
    std::vector<GameObject*> generated;
    generated.reserve(generatedObjects->count());
    std::unordered_set<GameObject*> generatedSet;
    generatedSet.reserve(generatedObjects->count());
    std::unordered_set<int> generatedIDs;

    float minX = 0.f;
    float maxX = 0.f;
    float minY = 0.f;
    float maxY = 0.f;

    for (auto* objPtr : geode::cocos::CCArrayExt<cocos2d::CCObject*, false>(generatedObjects)) {
        auto* obj = geode::cast::typeinfo_cast<GameObject*>(objPtr);
        if (!obj) {
            continue;
        }
        auto const pos = obj->getPosition();
        if (generated.empty()) {
            minX = maxX = pos.x;
            minY = maxY = pos.y;
        } else {
            minX = std::min(minX, pos.x);
            maxX = std::max(maxX, pos.x);
            minY = std::min(minY, pos.y);
            maxY = std::max(maxY, pos.y);
        }
        generated.push_back(obj);
        generatedSet.insert(obj);
        generatedIDs.insert(obj->m_objectID);
    }

    if (generated.empty()) {
        return 0;
    }

    minX -= 1.f;
    maxX += 1.f;
    minY -= 1.f;
    maxY += 1.f;

    std::unordered_map<std::string, core::ExactMatchBucket> exactCounts;
    for (auto* objPtr : geode::cocos::CCArrayExt<cocos2d::CCObject*, false>(editorLayer->m_objects)) {
        auto* obj = geode::cast::typeinfo_cast<GameObject*>(objPtr);
        if (!obj ||
            generatedSet.contains(obj) ||
            obj->m_classType == GameObjectClassType::Smart ||
            !generatedIDs.contains(obj->m_objectID)) {
            continue;
        }
        auto const pos = obj->getPosition();
        if (pos.x < minX || pos.x > maxX || pos.y < minY || pos.y > maxY) {
            continue;
        }
        auto [it, inserted] = exactCounts.try_emplace(
            core::stripColorKeyIndices(obj->getSaveString(editorLayer))
        );
        if (inserted) {
            it->second.flexibleEligible = isFlexibleStyleEligible(obj);
        }
        ++(it->second.remaining);
    }

    if (exactCounts.empty()) {
        return 0;
    }

    std::vector<core::GeneratedDedupeEntry> generatedEntries;
    generatedEntries.reserve(generated.size());
    for (auto* obj : generated) {
        generatedEntries.push_back({
            .exactKey = core::stripColorKeyIndices(obj->getSaveString(editorLayer)),
            .flexibleEligible = isFlexibleStyleEligible(obj),
        });
    }

    auto const matched = core::findExistingDuplicates(exactCounts, generatedEntries);
    auto const removedCount = static_cast<std::size_t>(
        std::count(matched.begin(), matched.end(), 1)
    );
    if (removedCount == 0) {
        return 0;
    }

    auto kept = geode::Ref(cocos2d::CCArray::createWithCapacity(
        static_cast<unsigned int>(generated.size() - removedCount)
    ));
    for (std::size_t i = 0; i < generated.size(); ++i) {
        auto* obj = generated[i];
        if (matched[i]) {
            editorUI->deselectObject(obj);
            editorLayer->removeObject(obj, true);
        } else {
            kept->addObject(obj);
        }
    }

    replaceArrayContents(generatedObjects, kept);
    return removedCount;
}

}

DecorateLayoutResult decorateEditorLayout(LevelEditorLayer* editorLayer) {
    auto* editorUI = editorLayer ? editorLayer->m_editorUI : nullptr;
    if (!editorUI) {
        return {};
    }

    auto* smartTemplate = GameLevelManager::get()->m_smartTemplate;
    if (!smartTemplate || !smartTemplate->m_prefabArrays || smartTemplate->m_prefabArrays->count() == 0) {
        return {.status = DecorateStatus::NoActiveTemplate};
    }

    auto const read = readEditorLayout(editorLayer);
    if (read.isPlaytestActive) {
        return {.status = DecorateStatus::PlaytestActive};
    }

    auto const recognized = core::recognizeLayout(read.objects);
    if (recognized.objects.empty()) {
        return {.status = DecorateStatus::NoLayoutObjects};
    }

    std::vector<SmartGameObject*> matchedExisting(recognized.objects.size(), nullptr);
    for (std::size_t i = 0; i < read.existingSmartObjects.size(); ++i) {
        auto const matchIndex = core::findRecognizedSmartObjectIndex(
            recognized.objects,
            read.existingSmartObjects[i]
        );
        if (!matchIndex) {
            continue;
        }
        auto* candidate = read.existingSmartNodes[i];
        auto*& slot = matchedExisting[*matchIndex];
        if (!slot || (slot->m_referenceOnly && !candidate->m_referenceOnly)) {
            slot = candidate;
        }
    }

    auto buildSmartObjects = geode::Ref(cocos2d::CCArray::createWithCapacity(
        static_cast<unsigned int>(recognized.objects.size())
    ));
    std::vector<core::RecognizedSmartObject> missing;
    missing.reserve(recognized.objects.size());

    for (std::size_t i = 0; i < matchedExisting.size(); ++i) {
        if (auto* existingNode = matchedExisting[i]) {
            buildSmartObjects->addObject(existingNode);
        } else {
            missing.push_back(recognized.objects[i]);
        }
    }

    auto priorUndo = geode::Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = geode::Ref(editorLayer->m_redoObjects->shallowCopy());
    auto priorSelection = geode::Ref(editorUI->getSelectedObjects());
    auto* priorLastUndo = geode::cast::typeinfo_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());

    geode::Ref<cocos2d::CCArray> tempSmartObjects;

    if (!missing.empty()) {
        auto const saveString = core::serializeSmartObjects(missing);
        auto* pasted = editorUI->pasteObjects(saveString, false, true);
        if (!pasted) {
            return {.status = DecorateStatus::PasteBlocked};
        }
        if (static_cast<std::size_t>(pasted->count()) < missing.size()) {
            removeObjectsWithoutUndo(editorLayer, editorUI, pasted);
            restoreHistoryAndSelection(
                editorLayer,
                editorUI,
                priorUndo,
                priorRedo,
                priorSelection
            );
            return {.status = DecorateStatus::NoObjectsPlaced};
        }
        tempSmartObjects = pasted;
        buildSmartObjects->addObjectsFromArray(pasted);
    }

    editorUI->createSmartObjectsFromTemplate(
        smartTemplate,
        buildSmartObjects,
        true,
        true,
        false,
        false
    );

    removeObjectsWithoutUndo(editorLayer, editorUI, tempSmartObjects);

    auto* lastUndo = geode::cast::typeinfo_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());

    if (!lastUndo || lastUndo == priorLastUndo || !lastUndo->m_objects || lastUndo->m_objects->count() == 0) {
        restoreHistoryAndSelection(
            editorLayer,
            editorUI,
            priorUndo,
            priorRedo,
            priorSelection
        );
        return {.status = DecorateStatus::NoDecorationGenerated};
    }

    auto const duplicatesSkipped = pruneExistingDuplicates(
        editorLayer,
        editorUI,
        lastUndo->m_objects
    );
    auto const createdCount = static_cast<std::size_t>(lastUndo->m_objects->count());

    if (createdCount == 0) {
        restoreHistoryAndSelection(
            editorLayer,
            editorUI,
            priorUndo,
            priorRedo,
            priorSelection
        );
        return {.status = DecorateStatus::AlreadyDecorated};
    }

    if (duplicatesSkipped > 0) {
        applySelection(editorUI, lastUndo->m_objects);
    }

    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();

    return {
        .status = DecorateStatus::Decorated,
        .createdObjects = createdCount,
        .duplicateObjectsSkipped = duplicatesSkipped,
    };
}

}
