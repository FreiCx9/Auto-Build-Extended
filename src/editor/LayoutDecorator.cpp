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
#include <cmath>
#include <limits>
#include <optional>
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
    setSuppressStructureExpand(true);
    editorUI->deselectAll();
    const auto count = objects->count();
    if (count == 1) {
        editorUI->selectObject(static_cast<GameObject*>(objects->objectAtIndex(0)), true);
    } else if (count > 1) {
        editorUI->selectObjects(objects, true);
    }
    setSuppressStructureExpand(false);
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

void dedupeTargets(std::vector<SmartTarget>& targets) {
    if (targets.size() <= 1) {
        return;
    }
    std::sort(targets.begin(), targets.end(), lessSmartTarget);
    targets.erase(
        std::unique(targets.begin(), targets.end(), [](const SmartTarget& a, const SmartTarget& b) {
            return !lessSmartTarget(a, b) && !lessSmartTarget(b, a);
        }),
        targets.end()
    );
}

void flipObjectsAroundY(EditorUI* editorUI, CCArray* objects, float centerY) {
    if (!objects || objects->count() == 0) {
        return;
    }
    auto* first = static_cast<GameObject*>(objects->objectAtIndex(0));
    const float yBefore = first->getPositionY();
    editorUI->flipObjectsY(objects);
    const float yAfter = first->getPositionY();
    const float dy = (2.f * centerY - yBefore) - yAfter;
    if (std::abs(dy) > 1e-4f) {
        for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
            editorUI->moveObject(obj, {0.f, dy});
        }
    }
}

NativePassResult runNativePass(
    GJSmartTemplate* smartTemplate,
    bool hasSelection,
    const std::vector<SmartTarget>& inputTargets,
    bool includeNearbyRefs,
    CCArray* priorUndo,
    bool pruneDuplicates,
    bool isInteriorPass = false,
    bool connectInterior = false,
    std::optional<float> flipCenterY = std::nullopt,
    const std::vector<SmartTarget>* crossRefs = nullptr
) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();

    std::vector<SmartTarget> flippedTargets;
    const std::vector<SmartTarget>& targets = [&]() -> const std::vector<SmartTarget>& {
        if (!flipCenterY) {
            return inputTargets;
        }
        flippedTargets.reserve(inputTargets.size());
        for (const auto& t : inputTargets) {
            flippedTargets.push_back(flipSmartTargetY(t, *flipCenterY));
        }
        dedupeTargets(flippedTargets);
        return flippedTargets;
    }();

    std::vector<SmartGameObject*> matchedExisting(targets.size(), nullptr);
    std::vector<SmartTarget> existingSmartKeys;
    const bool useExisting = !flipCenterY;
    const bool collectExistingKeys = useExisting && (hasSelection || connectInterior);
    auto contextObjects = useExisting
        ? (hasSelection ? collectNearbyObjects(targets) : Ref(editorLayer->m_objects))
        : Ref<CCArray>();
    if (useExisting && contextObjects) {
        for (auto* obj : CCArrayExt<GameObject*, false>(contextObjects)) {
            const auto norm = normalizeSmartBlock(obj);
            if (!norm) {
                continue;
            }
            if (collectExistingKeys) {
                existingSmartKeys.push_back(*norm);
            }
            if (const auto matchIndex = findSmartTargetIndex(targets, *norm)) {
                auto* smartNode = static_cast<SmartGameObject*>(obj);
                if (!smartNode->m_referenceOnly) {
                    matchedExisting[*matchIndex] = smartNode;
                }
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
    if (flipCenterY && connectInterior && crossRefs) {
        for (const auto& ref : *crossRefs) {
            const auto flippedRef = flipSmartTargetY(ref, *flipCenterY);
            if (!findSmartTargetIndex(targets, flippedRef)) {
                neighborRefs.push_back(flippedRef);
            }
        }
        dedupeTargets(neighborRefs);
    } else if (collectExistingKeys) {
        dedupeTargets(existingSmartKeys);
        if (hasSelection && !includeNearbyRefs && !isInteriorPass) {
            for (const auto& existing : existingSmartKeys) {
                if ((existing.smartID == 2895) == (targets[0].smartID == 2895) &&
                    !findSmartTargetIndex(targets, existing)) {
                    neighborRefs.push_back(existing);
                }
            }
        }

        auto appendRefs = [&](const std::vector<SmartTarget>& candidates, bool filterKind) {
            for (const auto& nearby : candidates) {
                if (filterKind && (nearby.smartID == 2895) != (targets[0].smartID == 2895)) {
                    continue;
                }
                if (!findSmartTargetIndex(targets, nearby) &&
                    !std::binary_search(existingSmartKeys.begin(), existingSmartKeys.end(), nearby, lessSmartTarget)) {
                    neighborRefs.push_back(nearby);
                }
            }
        };

        if (!isInteriorPass) {
            if (hasSelection) {
                appendRefs(recognizeSmartTargets(contextObjects), !includeNearbyRefs);
            }
            if (connectInterior) {
                appendRefs(recognizeInteriorTargets(contextObjects), false);
            }
        } else {
            if (hasSelection) {
                appendRefs(recognizeInteriorTargets(contextObjects), false);
            }
            if (connectInterior) {
                appendRefs(recognizeSmartTargets(contextObjects), false);
            }
        }

        dedupeTargets(neighborRefs);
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

    const auto nearbyRestore = (useExisting && includeNearbyRefs)
        ? appendNearbySmartRefs(buildSmartObjects)
        : std::vector<std::pair<SmartGameObject*, bool>>{};

    editorUI->createSmartObjectsFromTemplate(
        smartTemplate,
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

    if (flipCenterY) {
        flipObjectsAroundY(editorUI, lastUndo->m_objects, *flipCenterY);
    }

    const auto dupes = pruneDuplicates ? pruneExistingDuplicates(lastUndo->m_objects) : 0;
    if (lastUndo->m_objects->count() == 0) {
        restoreUndoHistory(priorUndo);
        return {.ok = true, .dupes = dupes};
    }

    return {.ok = true, .undo = lastUndo, .dupes = dupes};
}

}

DecorateResult decorateEditorLayout(bool ignoreWarning, bool remapColors, bool flipY, int flipYGroup) {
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

    const bool useFlipGroup = flipY && flipYGroup > 0;
    Ref<CCArray> normalSources;
    Ref<CCArray> flippedSources;
    if (useFlipGroup) {
        normalSources = CCArray::create();
        flippedSources = CCArray::create();
        for (auto* obj : CCArrayExt<GameObject*, false>(sourceObjects)) {
            if (objectHasGroup(obj, flipYGroup)) {
                flippedSources->addObject(obj);
            } else {
                normalSources->addObject(obj);
            }
        }
    }

    const auto normalRecognized = recognizeSmartTargets(useFlipGroup ? normalSources.data() : sourceObjects);
    const auto normalInterior = recognizeInteriorTargets(useFlipGroup ? normalSources.data() : sourceObjects);
    const auto flippedRecognized = useFlipGroup ? recognizeSmartTargets(flippedSources) : std::vector<SmartTarget>{};
    const auto flippedInterior = useFlipGroup ? recognizeInteriorTargets(flippedSources) : std::vector<SmartTarget>{};
    auto extendedTargets = recognizeExtendedTargets(sourceObjects);
    if (normalRecognized.empty() && flippedRecognized.empty() &&
        normalInterior.empty() && flippedInterior.empty() &&
        extendedTargets.empty()) {
        Notification::create(tr("no-compatible-layout"), NotificationIcon::Warning)->show();
        return {};
    }

    const auto extendedCounts = extendedTemplateObjectCounts();
    std::erase_if(extendedTargets, [&](const ExtendedTarget& target) {
        return extendedCounts[static_cast<std::size_t>(target.type)] == 0;
    });

    auto* smartTemplate = GameLevelManager::get()->m_smartTemplate;
    auto* interiorTemplate = getInteriorSmartTemplate();
    const bool hasSmartTpl = smartTemplate && smartTemplate->m_prefabArrays->count() > 0;
    const bool hasInteriorTpl = interiorTemplate && interiorTemplate->m_prefabArrays->count() > 0;
    const bool wantBlocks = hasSmartTpl && (!normalRecognized.empty() || !flippedRecognized.empty());
    const bool wantInterior = hasInteriorTpl && (!normalInterior.empty() || !flippedInterior.empty());
    const bool wantExtended = !extendedTargets.empty();
    if (!wantBlocks && !wantInterior && !wantExtended) {
        Notification::create(tr("select-matching-template"), NotificationIcon::Warning)->show();
        return {};
    }

    std::size_t targetCount = (wantBlocks ? normalRecognized.size() + flippedRecognized.size() : 0) +
        (wantInterior ? normalInterior.size() + flippedInterior.size() : 0);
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

    auto exteriorObjects = Ref(CCArray::create());
    auto interiorObjects = Ref(CCArray::create());
    bool createdByNative = false;
    std::size_t totalDupes = 0;
    const bool connectInterior = Mod::get()->getSettingValue<bool>("connect-interior-to-exterior");
    const bool connectSlopes = Mod::get()->getSettingValue<bool>("connect-slopes-to-blocks");

    auto runGroupPasses = [&](const std::vector<SmartTarget>& blocks, const std::vector<SmartTarget>& interior, bool doFlip) -> bool {
        const bool groupBlocks = hasSmartTpl && !blocks.empty();
        const bool groupInterior = hasInteriorTpl && !interior.empty();
        if (!groupBlocks && !groupInterior) {
            return true;
        }

        std::optional<float> flipCenterY;
        if (doFlip) {
            float minY = std::numeric_limits<float>::max();
            float maxY = std::numeric_limits<float>::lowest();
            auto expandY = [&](const std::vector<SmartTarget>& list) {
                for (const auto& t : list) {
                    minY = std::min(minY, t.pos.y);
                    maxY = std::max(maxY, t.pos.y);
                }
            };
            if (groupBlocks) {
                expandY(blocks);
            }
            if (groupInterior) {
                expandY(interior);
            }
            flipCenterY = (minY + maxY) * 0.5f;
        }

        if (groupBlocks) {
            if (connectSlopes) {
                auto passPrior = Ref(editorLayer->m_undoObjects->shallowCopy());
                const auto native = runNativePass(smartTemplate, hasSelection, blocks, true, passPrior, !remapColors, false, connectInterior, flipCenterY, &interior);
                if (!native.ok) {
                    return false;
                }
                if (native.undo) {
                    exteriorObjects->addObjectsFromArray(native.undo->m_objects);
                    createdByNative = true;
                }
                totalDupes += native.dupes;
            } else {
                std::vector<SmartTarget> blockTargets;
                std::vector<SmartTarget> slopeTargets;
                for (const auto& t : blocks) {
                    if (t.smartID == 2895) {
                        blockTargets.push_back(t);
                    } else {
                        slopeTargets.push_back(t);
                    }
                }
                if (!blockTargets.empty()) {
                    auto passPrior = Ref(editorLayer->m_undoObjects->shallowCopy());
                    const auto blockPass = runNativePass(smartTemplate, hasSelection, blockTargets, false, passPrior, !remapColors, false, connectInterior, flipCenterY, &interior);
                    if (!blockPass.ok) {
                        return false;
                    }
                    if (blockPass.undo) {
                        exteriorObjects->addObjectsFromArray(blockPass.undo->m_objects);
                        createdByNative = true;
                    }
                    totalDupes += blockPass.dupes;
                }
                if (!slopeTargets.empty()) {
                    auto passPrior = Ref(editorLayer->m_undoObjects->shallowCopy());
                    const auto slopePass = runNativePass(smartTemplate, hasSelection, slopeTargets, false, passPrior, !remapColors, false, false, flipCenterY);
                    if (!slopePass.ok) {
                        return false;
                    }
                    if (slopePass.undo) {
                        exteriorObjects->addObjectsFromArray(slopePass.undo->m_objects);
                        createdByNative = true;
                    }
                    totalDupes += slopePass.dupes;
                }
            }
        }

        if (groupInterior) {
            auto passPrior = Ref(editorLayer->m_undoObjects->shallowCopy());
            const auto interiorPass = runNativePass(interiorTemplate, hasSelection, interior, connectInterior, passPrior, !remapColors, true, connectInterior, flipCenterY, &blocks);
            if (!interiorPass.ok) {
                return false;
            }
            if (interiorPass.undo) {
                interiorObjects->addObjectsFromArray(interiorPass.undo->m_objects);
                createdByNative = true;
            }
            totalDupes += interiorPass.dupes;
        }
        return true;
    };

    if (!runGroupPasses(normalRecognized, normalInterior, flipY && !useFlipGroup) ||
        !runGroupPasses(flippedRecognized, flippedInterior, true)) {
        removeObjectsWithoutUndo(exteriorObjects);
        removeObjectsWithoutUndo(interiorObjects);
        restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
        return {};
    }

    if (wantExtended) {
        auto* extPasted = pasteExtendedDecoration(extendedTargets);
        if (!extPasted) {
            removeObjectsWithoutUndo(exteriorObjects);
            removeObjectsWithoutUndo(interiorObjects);
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            return {};
        }

        if (!remapColors) {
            totalDupes += pruneExistingDuplicates(extPasted);
        }
        if (extPasted->count() > 0) {
            exteriorObjects->addObjectsFromArray(extPasted);
        }
    }

    if (exteriorObjects->count() == 0 && interiorObjects->count() == 0) {
        restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
        if (totalDupes > 0) {
            Notification::create(tr("no-new-deco-added"), NotificationIcon::Info)->show();
        } else {
            Notification::create(tr("no-deco-generated"), NotificationIcon::Warning)->show();
        }
        return {};
    }

    if (remapColors) {
        auto failRemap = [&](const std::string& error) -> DecorateResult {
            removeObjectsWithoutUndo(exteriorObjects);
            removeObjectsWithoutUndo(interiorObjects);
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            FLAlertLayer::create(tr("remap-colors-title").c_str(), error, tr("ok").c_str())->show();
            return {};
        };

        RemapPrepareResult exteriorPrep;
        if (exteriorObjects->count() > 0) {
            exteriorPrep = prepareGeneratedColorRemap(smartTemplate, exteriorObjects);
            if (!exteriorPrep.ok) {
                return failRemap(exteriorPrep.error);
            }
        }

        RemapPrepareResult interiorPrep;
        if (interiorObjects->count() > 0) {
            interiorPrep = prepareGeneratedColorRemap(interiorTemplate, interiorObjects);
            if (!interiorPrep.ok) {
                return failRemap(interiorPrep.error);
            }
        }

        if (exteriorObjects->count() > 0) {
            totalDupes += pruneExistingDuplicates(exteriorObjects, &exteriorPrep.plan);
        }
        if (interiorObjects->count() > 0) {
            totalDupes += pruneExistingDuplicates(interiorObjects, &interiorPrep.plan);
        }
        if (exteriorObjects->count() == 0 && interiorObjects->count() == 0) {
            restoreHistoryAndSelection(editorUI, priorUndo, priorRedo, selectedObjects);
            Notification::create(tr("no-new-deco-added"), NotificationIcon::Info)->show();
            return {};
        }

        if (exteriorObjects->count() > 0) {
            if (const auto commit = allocateAndCommitColorRemap(editorLayer, exteriorObjects, exteriorPrep.plan); !commit.ok) {
                return failRemap(commit.error);
            }
        }
        if (interiorObjects->count() > 0) {
            if (const auto commit = allocateAndCommitColorRemap(editorLayer, interiorObjects, interiorPrep.plan); !commit.ok) {
                return failRemap(commit.error);
            }
        }
    }

    auto allObjects = Ref(CCArray::create());
    allObjects->addObjectsFromArray(exteriorObjects);
    allObjects->addObjectsFromArray(interiorObjects);

    restoreUndoHistory(priorUndo);
    auto* finalUndo = UndoObject::createWithArray(allObjects, UndoCommand::Paste);
    editorLayer->addToUndoList(finalUndo, false);

    applySelection(editorUI, allObjects);
    if (!createdByNative) {
        editorLayer->m_buildStats.noteAction();
    }
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();

    const auto createdObjects = static_cast<std::size_t>(allObjects->count());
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
