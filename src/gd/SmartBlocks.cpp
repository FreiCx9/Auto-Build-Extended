#include "gd/SmartBlocks.hpp"
#include "gd/LayoutReader.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/file.hpp>
#include <cocos2d.h>

#include <algorithm>
#include <utility>

using namespace geode::prelude;

namespace autobuild::gd {

namespace {

// even an empty paste adds an undo entry and clears redo
void restoreUndoHistory(
    LevelEditorLayer* editorLayer,
    CCArray* priorUndo,
    CCArray* priorRedo
) {
    editorLayer->m_undoObjects->removeAllObjects();
    editorLayer->m_undoObjects->addObjectsFromArray(priorUndo);
    editorLayer->m_redoObjects->removeAllObjects();
    editorLayer->m_redoObjects->addObjectsFromArray(priorRedo);
}

}

PlaceSmartBlocksResult placeSmartBlocks(LevelEditorLayer* editorLayer) {
    auto* editorUI = editorLayer ? editorLayer->m_editorUI : nullptr;
    if (!editorUI) {
        return {};
    }
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        return {.status = PlaceSmartStatus::PlaytestActive};
    }

    auto selectedObjects = Ref(editorUI->getSelectedObjects());
    const bool hasSelection = selectedObjects && selectedObjects->count() > 0;
    const auto read = hasSelection
        ? readLayoutObjects(selectedObjects)
        : readEditorLayout(editorLayer);

    const auto recognized = core::recognizeLayout(read.objects);
    if (recognized.objects.empty()) {
        return {.status = PlaceSmartStatus::NoLayoutObjects};
    }

    const auto existingContext = hasSelection
        ? readNearbyLayoutContext(editorLayer, recognized.objects, 0.f)
        : EditorLayoutReadResult{};
    const auto& existingSmartObjects = hasSelection
        ? existingContext.existingSmartObjects
        : read.existingSmartObjects;

    const auto missing = core::filterMissingSmartObjects(
        recognized.objects,
        existingSmartObjects
    );
    if (missing.empty()) {
        return {.status = PlaceSmartStatus::AllAlreadyExist};
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(core::serializeSmartObjects(missing), false, false);
    if (!pasted) {
        return {.status = PlaceSmartStatus::PasteBlocked};
    }

    const auto createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount == 0) {
        restoreUndoHistory(editorLayer, priorUndo, priorRedo);
        editorUI->updateButtons();
        return {.status = PlaceSmartStatus::NoObjectsPlaced};
    }

    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateObjectInfoLabel();

    if (createdCount < missing.size()) {
        return {
            .status = PlaceSmartStatus::Partial,
            .createdObjects = createdCount,
            .expectedObjects = missing.size(),
        };
    }

    auto stats = recognized.stats;
    stats.skippedObjects += read.skippedObjects;

    return {
        .status = PlaceSmartStatus::Placed,
        .createdObjects = createdCount,
        .alreadyExisting = recognized.objects.size() - missing.size(),
        .stats = stats,
    };
}

PasteTemplateBaseResult pasteTemplateBase(LevelEditorLayer* editorLayer) {
    auto* editorUI = editorLayer ? editorLayer->m_editorUI : nullptr;
    if (!editorUI) {
        return {};
    }
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        return {.status = PasteTemplateStatus::PlaytestActive};
    }

    auto saveString = file::readString(
        Mod::get()->getResourcesDir() / "template-base.txt"
    ).unwrapOrDefault();
    const auto expectedCount = static_cast<std::size_t>(std::ranges::count(saveString, ';'));
    if (saveString.empty() || expectedCount == 0) {
        return {.status = PasteTemplateStatus::ResourceLoadFailed};
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(std::move(saveString), false, false);
    if (!pasted) {
        return {.status = PasteTemplateStatus::PasteBlocked};
    }

    const auto createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount == 0) {
        restoreUndoHistory(editorLayer, priorUndo, priorRedo);
        editorUI->updateButtons();
        return {.status = PasteTemplateStatus::NoObjectsPlaced};
    }

    const auto winSize = CCDirector::get()->getWinSize();
    const auto screenCenter = CCPoint{
        winSize.width * 0.5f,
        (winSize.height + editorUI->m_toolbarHeight) * 0.5f,
    };
    const auto worldCenter = editorLayer->m_objectLayer->convertToNodeSpace(screenCenter);
    editorUI->repositionObjectsToCenter(pasted, editorUI->getGridSnappedPos(worldCenter), false);

    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateObjectInfoLabel();

    if (createdCount < expectedCount) {
        return {
            .status = PasteTemplateStatus::Partial,
            .createdObjects = createdCount,
            .expectedObjects = expectedCount,
        };
    }

    return {
        .status = PasteTemplateStatus::Pasted,
        .createdObjects = createdCount,
    };
}

}
