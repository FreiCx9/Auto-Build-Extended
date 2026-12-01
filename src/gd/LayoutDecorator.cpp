#include "gd/LayoutDecorator.hpp"
#include "core/LayoutRecognizer.hpp"
#include "gd/DecorationDedup.hpp"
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
#include <cocos2d.h>

#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace autobuild::gd {

namespace {

//additional space to capture neighbors of 2x1 slopes
constexpr float kNeighborMargin = 90.f;

void replaceArrayContents(CCArray* target, CCArray* source) {
    target->removeAllObjects();
    target->addObjectsFromArray(source);
}

void removeObjectsWithoutUndo(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    CCArray* objects
) {
    if (!objects) {
        return;
    }
    for (unsigned int i = objects->count(); i > 0; --i) {
        if (auto* obj = typeinfo_cast<GameObject*>(objects->objectAtIndex(i - 1))) {
            editorUI->deselectObject(obj);
            editorLayer->removeObject(obj, true);
        }
    }
}

void applySelection(EditorUI* editorUI, CCArray* objects) {
    editorUI->deselectAll();
    const auto count = objects->count();
    if (count == 1) {
        if (auto* obj = typeinfo_cast<GameObject*>(objects->objectAtIndex(0))) {
            editorUI->selectObject(obj, true);
        }
    } else if (count > 1) {
        editorUI->selectObjects(objects, true);
    }
}

void restoreHistoryAndSelection(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    CCArray* priorUndo,
    CCArray* priorRedo,
    CCArray* priorSelection
) {
    replaceArrayContents(editorLayer->m_undoObjects, priorUndo);
    replaceArrayContents(editorLayer->m_redoObjects, priorRedo);
    applySelection(editorUI, priorSelection);
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();
}

}

DecorateLayoutResult decorateEditorLayout(LevelEditorLayer* editorLayer, bool ignoreWarning) {
    auto* editorUI = editorLayer ? editorLayer->m_editorUI : nullptr;
    if (!editorUI) {
        return {};
    }
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        return {.status = DecorateStatus::PlaytestActive};
    }

    auto* smartTemplate = GameLevelManager::get()->m_smartTemplate;
    if (!smartTemplate || !smartTemplate->m_prefabArrays || smartTemplate->m_prefabArrays->count() == 0) {
        return {.status = DecorateStatus::NoActiveTemplate};
    }

    auto selectedObjects = Ref(editorUI->getSelectedObjects());
    const bool hasSelection = selectedObjects && selectedObjects->count() > 0;
    const auto read = hasSelection
        ? readLayoutObjects(selectedObjects)
        : readEditorLayout(editorLayer);

    const auto recognized = core::recognizeLayout(read.objects);
    if (recognized.objects.empty()) {
        return {.status = DecorateStatus::NoLayoutObjects};
    }
    /*
    auto build doesn't handle too many objects very well
    so at least warn the user and let them decide if they wanna
    (probably) freeze the game and lose all their unsaved progress
    (don't ask how i know xD)
    */
    if (!ignoreWarning && recognized.objects.size() > kDecorateWarningThreshold) {
        return {
            .status = DecorateStatus::ConfirmationRequired,
            .recognizedObjects = recognized.objects.size(),
        };
    }

    EditorLayoutReadResult nearbyContext;
    if (hasSelection) {
        nearbyContext = readNearbyLayoutContext(editorLayer, recognized.objects, kNeighborMargin);
    }
    const auto& context = hasSelection ? nearbyContext : read;

    std::vector<SmartGameObject*> matchedExisting(recognized.objects.size(), nullptr);
    for (std::size_t i = 0; i < context.existingSmartObjects.size(); ++i) {
        const auto matchIndex = core::findSmartObjectIndex(
            recognized.objects,
            context.existingSmartObjects[i]
        );
        if (!matchIndex) {
            continue;
        }
        SmartGameObject* candidate = context.existingSmartNodes[i];
        // auto build doesnt decorate reference-only blocks
        if (!candidate->m_referenceOnly) {
            matchedExisting[*matchIndex] = candidate;
        }
    }

    auto buildSmartObjects = Ref(CCArray::createWithCapacity(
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

    std::vector<core::RecognizedSmartObject> neighborRefs;
    if (hasSelection) {
        const auto nearbyRecognized = core::recognizeLayout(context.objects);
        neighborRefs = core::filterMissingSmartObjects(
            nearbyRecognized.objects,
            context.existingSmartObjects,
            recognized.objects
        );
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());
    auto* priorLastUndo = typeinfo_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());

    Ref<CCArray> tempSmartObjects;
    const auto expectedTempCount = missing.size() + neighborRefs.size();
    if (expectedTempCount > 0) {
        std::string tempSaveString = core::serializeSmartObjects(missing);
        if (!neighborRefs.empty()) {
            tempSaveString += core::serializeSmartObjects(neighborRefs, true);
        }
        auto* pasted = editorUI->pasteObjects(std::move(tempSaveString), false, true);
        if (!pasted) {
            return {.status = DecorateStatus::PasteBlocked};
        }
        if (static_cast<std::size_t>(pasted->count()) < expectedTempCount) {
            removeObjectsWithoutUndo(editorLayer, editorUI, pasted);
            restoreHistoryAndSelection(editorLayer, editorUI, priorUndo, priorRedo, selectedObjects);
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

    auto* lastUndo = typeinfo_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());
    if (!lastUndo || lastUndo == priorLastUndo || !lastUndo->m_objects || lastUndo->m_objects->count() == 0) {
        restoreHistoryAndSelection(editorLayer, editorUI, priorUndo, priorRedo, selectedObjects);
        return {.status = DecorateStatus::NoDecorationGenerated};
    }

    const auto duplicatesSkipped = pruneExistingDuplicates(
        editorLayer,
        editorUI,
        lastUndo->m_objects
    );
    const auto createdCount = static_cast<std::size_t>(lastUndo->m_objects->count());
    if (createdCount == 0) {
        restoreHistoryAndSelection(editorLayer, editorUI, priorUndo, priorRedo, selectedObjects);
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
