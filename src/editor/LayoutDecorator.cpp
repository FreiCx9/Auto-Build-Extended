#include "editor/LayoutDecorator.hpp"
#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"
#include "editor/TemplateColors.hpp"
#include "utils/Lang.hpp"
#include "utils/ObjectString.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/cocos.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr std::size_t kWarningLimit = 4000;

struct NativePassResult {
    bool ok = false;
    UndoObject* undo = nullptr;
    std::size_t dupes = 0;
};

void applySelection(EditorUI* editorUI, CCArray* objects) {
    editorUI->deselectAll();
    const auto count = objects->count();
    if (count == 1) {
        editorUI->selectObject(static_cast<GameObject*>(objects->objectAtIndex(0)), true);
    } else if (count > 1) {
        editorUI->selectObjects(objects, true);
    }
}

void restoreHistoryAndSelection(
    EditorUI* editorUI,
    CCArray* priorUndo,
    CCArray* priorRedo,
    CCArray* priorSelection
) {
    restoreUndoHistory(priorUndo, priorRedo);
    applySelection(editorUI, priorSelection);
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();
}

std::size_t pruneExistingDuplicates(
    CCArray* generatedObjects,
    const ColorRemapPlan* colorPlan = nullptr
) {
    if (!generatedObjects || generatedObjects->count() == 0) {
        return 0;
    }

    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();

    std::unordered_set<GameObject*> generatedSet;
    generatedSet.reserve(generatedObjects->count());
    std::unordered_set<int> generatedIDs;

    const auto firstPos = static_cast<GameObject*>(generatedObjects->objectAtIndex(0))->getPosition();
    float minX = firstPos.x;
    float maxX = firstPos.x;
    float minY = firstPos.y;
    float maxY = firstPos.y;

    for (auto* obj : CCArrayExt<GameObject*, false>(generatedObjects)) {
        const auto pos = obj->getPosition();
        minX = std::min(minX, pos.x);
        maxX = std::max(maxX, pos.x);
        minY = std::min(minY, pos.y);
        maxY = std::max(maxY, pos.y);
        generatedSet.insert(obj);
        generatedIDs.insert(obj->m_objectID);
    }

    minX -= 1.f;
    maxX += 1.f;
    minY -= 1.f;
    maxY += 1.f;

    const bool checkTemplateColors = colorPlan && !colorPlan->colorDefs.empty();
    std::unordered_map<std::string, std::size_t> existingCounts;
    std::unordered_map<std::string, std::vector<GameObject*>> structuralExisting;

    for (auto* obj : CCArrayExt<GameObject*, false>(editorLayer->m_objects)) {
        const auto pos = obj->getPosition();
        if (pos.x < minX || pos.x > maxX || pos.y < minY || pos.y > maxY ||
            generatedSet.contains(obj) ||
            obj->m_classType == GameObjectClassType::Smart ||
            !generatedIDs.contains(obj->m_objectID)) {
            continue;
        }
        const auto save = obj->getSaveString(editorLayer);
        if (checkTemplateColors) {
            structuralExisting[stripColorKeys(save, true)].push_back(obj);
        } else {
            ++existingCounts[stripColorKeys(save)];
        }
    }

    if (structuralExisting.empty() && existingCounts.empty()) {
        return 0;
    }

    std::size_t removedCount = 0;
    for (unsigned int i = generatedObjects->count(); i > 0; --i) {
        auto* obj = static_cast<GameObject*>(generatedObjects->objectAtIndex(i - 1));
        const auto save = obj->getSaveString(editorLayer);

        if (checkTemplateColors) {
            const auto it = structuralExisting.find(stripColorKeys(save, true));
            if (it == structuralExisting.end()) {
                continue;
            }
            auto& bucket = it->second;
            auto matchIt = std::find_if(bucket.begin(), bucket.end(), [&](const GameObject* existing) {
                return objectMatchesTemplateColors(editorLayer, existing, obj, *colorPlan);
            });
            if (matchIt == bucket.end()) {
                continue;
            }
            bucket.erase(matchIt);
        } else {
            const auto it = existingCounts.find(stripColorKeys(save));
            if (it == existingCounts.end() || it->second == 0) {
                continue;
            }
            --it->second;
        }

        // don't release the obj before removing it
        Ref<GameObject> keepAlive = obj;
        generatedObjects->removeObjectAtIndex(i - 1);
        editorUI->deselectObject(obj);
        editorLayer->removeObject(obj, true);
        ++removedCount;
    }

    return removedCount;
}

NativePassResult runNativePass(
    bool hasSelection,
    const std::vector<SmartTarget>& targets,
    bool includeNearbyRefs,
    CCArray* priorUndo,
    bool pruneDuplicates
) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    auto contextObjects = hasSelection
        ? collectNearbyObjects(targets)
        : Ref(editorLayer->m_objects);

    std::vector<SmartGameObject*> matchedExisting(targets.size(), nullptr);
    std::vector<SmartTarget> existingSmartKeys;
    for (auto* obj : CCArrayExt<GameObject*, false>(contextObjects)) {
        const auto norm = normalizeSmartBlock(obj);
        if (!norm) {
            continue;
        }
        if (hasSelection) {
            existingSmartKeys.push_back(*norm);
        }
        if (const auto matchIndex = findSmartTargetIndex(targets, *norm)) {
            auto* smartNode = static_cast<SmartGameObject*>(obj);
            if (!smartNode->m_referenceOnly) {
                matchedExisting[*matchIndex] = smartNode;
            }
        }
    }

    auto buildSmartObjects = Ref(CCArray::create());
    std::vector<SmartTarget> missing;
    missing.reserve(targets.size());
    for (std::size_t i = 0; i < matchedExisting.size(); ++i) {
        if (auto* existingNode = matchedExisting[i]) {
            buildSmartObjects->addObject(existingNode);
        } else {
            missing.push_back(targets[i]);
        }
    }

    std::vector<SmartTarget> neighborRefs;
    if (hasSelection) {
        std::sort(existingSmartKeys.begin(), existingSmartKeys.end(), lessSmartTarget);
        existingSmartKeys.erase(
            std::unique(existingSmartKeys.begin(), existingSmartKeys.end(), [](const SmartTarget& a, const SmartTarget& b) {
                return !lessSmartTarget(a, b) && !lessSmartTarget(b, a);
            }),
            existingSmartKeys.end()
        );
        if (!includeNearbyRefs) {
            for (const auto& existing : existingSmartKeys) {
                if ((existing.smartID == 2895) == (targets[0].smartID == 2895) &&
                    !findSmartTargetIndex(targets, existing)) {
                    neighborRefs.push_back(existing);
                }
            }
        }
        for (const auto& nearby : recognizeSmartTargets(contextObjects)) {
            if (!includeNearbyRefs && (nearby.smartID == 2895) != (targets[0].smartID == 2895)) {
                continue;
            }
            if (!findSmartTargetIndex(targets, nearby) &&
                !std::binary_search(existingSmartKeys.begin(), existingSmartKeys.end(), nearby, lessSmartTarget)) {
                neighborRefs.push_back(nearby);
            }
        }
    }

    Ref<CCArray> tempSmartObjects;
    const auto expectedTempCount = missing.size() + neighborRefs.size();
    if (expectedTempCount > 0) {
        std::string tempSaveString = serializeSmartTargets(missing) + serializeSmartTargets(neighborRefs, true);
        auto* pasted = editorUI->pasteObjects(std::move(tempSaveString), false, true);
        if (!verifyPastedObjects(pasted, expectedTempCount)) {
            return {.ok = false};
        }
        tempSmartObjects = pasted;
        buildSmartObjects->addObjectsFromArray(pasted);
    }

    const auto nearbyRestore = includeNearbyRefs
        ? appendNearbySmartRefs(buildSmartObjects)
        : std::vector<std::pair<SmartGameObject*, bool>>{};

    editorUI->createSmartObjectsFromTemplate(
        GameLevelManager::get()->m_smartTemplate,
        buildSmartObjects,
        false,
        true,
        false,
        false
    );

    for (const auto& [obj, wasReferenceOnly] : nearbyRestore) {
        obj->m_referenceOnly = wasReferenceOnly;
    }

    removeObjectsWithoutUndo(tempSmartObjects);

    auto* priorLastUndo = static_cast<UndoObject*>(priorUndo->lastObject());
    auto* lastUndo = static_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());
    if (!lastUndo || lastUndo == priorLastUndo || !lastUndo->m_objects || lastUndo->m_objects->count() == 0) {
        restoreUndoHistory(priorUndo);
        return {.ok = true};
    }

    const auto dupes = pruneDuplicates ? pruneExistingDuplicates(lastUndo->m_objects) : 0;
    if (lastUndo->m_objects->count() == 0) {
        restoreUndoHistory(priorUndo);
        return {.ok = true, .dupes = dupes};
    }

    return {.ok = true, .undo = lastUndo, .dupes = dupes};
}

}

DecorateResult decorateEditorLayout(bool ignoreWarning, bool remapColors) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create(tr("stop-playtest-first"), NotificationIcon::Warning)->show();
        return {};
    }

    auto selectedObjects = Ref(editorUI->getSelectedObjects());
    const bool hasSelection = selectedObjects->count() > 0;
    if (!hasSelection && !Mod::get()->getSettingValue<bool>("entire-level")) {
        Notification::create(tr("select-objects-first"), NotificationIcon::Warning)->show();
        return {};
    }
    auto* sourceObjects = hasSelection ? selectedObjects.data() : editorLayer->m_objects;

    const auto recognized = recognizeSmartTargets(sourceObjects);
    auto extendedTargets = recognizeExtendedTargets(sourceObjects);
    if (recognized.empty() && extendedTargets.empty()) {
        Notification::create(tr("no-compatible-layout"), NotificationIcon::Warning)->show();
        return {};
    }

    const auto extendedCounts = extendedTemplateObjectCounts();
    std::erase_if(extendedTargets, [&](const ExtendedTarget& target) {
        return extendedCounts[static_cast<std::size_t>(target.type)] == 0;
    });

    auto* smartTemplate = GameLevelManager::get()->m_smartTemplate;
    const bool wantBlocks = smartTemplate && smartTemplate->m_prefabArrays->count() > 0 && !recognized.empty();
    const bool wantExtended = !extendedTargets.empty();
    if (!wantBlocks && !wantExtended) {
        Notification::create(tr("select-matching-template"), NotificationIcon::Warning)->show();
        return {};
    }

    std::size_t targetCount = wantBlocks ? recognized.size() : 0;
    for (const auto& target : extendedTargets) {
        targetCount += extendedCounts[static_cast<std::size_t>(target.type)];
    }
    /*
    auto build doesn't handle too many objects very well
    so at least warn the user and let them decide if they wanna
    (probably) freeze the game and lose all their unsaved progress
    (don't ask how i know xD)
    */
    if (!ignoreWarning && targetCount > kWarningLimit) {
        return {.confirmCount = targetCount};
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());

    UndoObject* finalUndo = nullptr;
    std::size_t totalDupes = 0;

    if (wantBlocks) {
        const bool connectSlopes = Mod::get()->getSettingValue<bool>("connect-slopes-to-blocks");
        if (connectSlopes) {
            const auto native = runNativePass(hasSelection, recognized, true, priorUndo, !remapColors);
            if (!native.ok) {
                restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
                return {};
            }
            finalUndo = native.undo;
            totalDupes += native.dupes;
        } else {
            std::vector<SmartTarget> blockTargets;
            std::vector<SmartTarget> slopeTargets;
            for (const auto& t : recognized) {
                if (t.smartID == 2895) {
                    blockTargets.push_back(t);
                } else {
                    slopeTargets.push_back(t);
                }
            }
            if (!blockTargets.empty()) {
                const auto blockPass = runNativePass(hasSelection, blockTargets, false, priorUndo, !remapColors);
                if (!blockPass.ok) {
                    restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
                    return {};
                }
                finalUndo = blockPass.undo;
                totalDupes += blockPass.dupes;
            }
            if (!slopeTargets.empty()) {
                auto slopePrior = Ref(editorLayer->m_undoObjects->shallowCopy());
                const auto slopePass = runNativePass(hasSelection, slopeTargets, false, slopePrior, !remapColors);
                if (!slopePass.ok) {
                    if (finalUndo) {
                        removeObjectsWithoutUndo(finalUndo->m_objects);
                    }
                    restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
                    return {};
                }
                totalDupes += slopePass.dupes;
                if (slopePass.undo) {
                    if (finalUndo) {
                        finalUndo->m_objects->addObjectsFromArray(slopePass.undo->m_objects);
                        Ref<UndoObject> mergedUndo = finalUndo;
                        restoreUndoHistory(priorUndo);
                        editorLayer->addToUndoList(mergedUndo, false);
                    } else {
                        finalUndo = slopePass.undo;
                    }
                }
            }
        }
    }

    const bool createdByNative = finalUndo != nullptr;

    if (wantExtended) {
        auto* extPasted = pasteExtendedDecoration(extendedTargets);
        if (!extPasted) {
            if (finalUndo) {
                removeObjectsWithoutUndo(finalUndo->m_objects);
            }
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            return {};
        }

        if (!remapColors) {
            totalDupes += pruneExistingDuplicates(extPasted);
        }
        if (extPasted->count() > 0) {
            if (finalUndo) {
                finalUndo->m_objects->addObjectsFromArray(extPasted);
            } else {
                finalUndo = UndoObject::createWithArray(extPasted, UndoCommand::Paste);
                editorLayer->addToUndoList(finalUndo, false);
            }
        }
    }

    if (!finalUndo) {
        restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
        if (totalDupes > 0) {
            Notification::create(tr("no-new-deco-added"), NotificationIcon::Info)->show();
        } else {
            Notification::create(tr("no-deco-generated"), NotificationIcon::Warning)->show();
        }
        return {};
    }

    if (remapColors) {
        const auto prep = prepareGeneratedColorRemap(smartTemplate, finalUndo->m_objects);
        if (!prep.ok) {
            removeObjectsWithoutUndo(finalUndo->m_objects);
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            FLAlertLayer::create(tr("remap-colors-title").c_str(), prep.error, tr("ok").c_str())->show();
            return {};
        }

        totalDupes += pruneExistingDuplicates(finalUndo->m_objects, &prep.plan);
        if (finalUndo->m_objects->count() == 0) {
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            Notification::create(tr("no-new-deco-added"), NotificationIcon::Info)->show();
            return {};
        }

        const auto commit = allocateAndCommitColorRemap(editorLayer, finalUndo->m_objects, prep.plan);
        if (!commit.ok) {
            removeObjectsWithoutUndo(finalUndo->m_objects);
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            FLAlertLayer::create(tr("remap-colors-title").c_str(), commit.error, tr("ok").c_str())->show();
            return {};
        }
    }

    if (wantExtended || totalDupes > 0) {
        applySelection(editorUI, finalUndo->m_objects);
    }
    if (!createdByNative) {
        editorLayer->m_buildStats.noteAction();
    }
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();

    const auto createdObjects = static_cast<std::size_t>(finalUndo->m_objects->count());
    if (totalDupes > 0) {
        Notification::create(
            fmt::format(fmt::runtime(tr("added-deco-dupes")), createdObjects, totalDupes),
            NotificationIcon::Info
        )->show();
    } else {
        Notification::create(
            fmt::format(fmt::runtime(tr("added-deco")), createdObjects),
            NotificationIcon::Info
        )->show();
    }
    return {.decorated = true};
}

}
