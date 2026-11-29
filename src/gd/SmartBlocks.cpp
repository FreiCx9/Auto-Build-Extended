#include "gd/SmartBlocks.hpp"
#include "gd/LayoutReader.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/file.hpp>
#include <cocos2d.h>

#include <utility>

namespace autobuild::gd {

namespace {

// for now
constexpr std::size_t kTemplateBaseCount = 162;

// even an empty paste adds an undo entry and clears redo
void restoreUndoHistory(
    LevelEditorLayer* editorLayer,
    cocos2d::CCArray* priorUndo,
    cocos2d::CCArray* priorRedo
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

    auto const read = readEditorLayout(editorLayer);

    auto const recognized = core::recognizeLayout(read.objects);
    if (recognized.objects.empty()) {
        return {.status = PlaceSmartStatus::NoLayoutObjects};
    }

    auto const missing = core::filterMissingSmartObjects(
        recognized.objects,
        read.existingSmartObjects
    );
    if (missing.empty()) {
        return {.status = PlaceSmartStatus::AllAlreadyExist};
    }

    auto priorUndo = geode::Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = geode::Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(core::serializeSmartObjects(missing), false, false);
    if (!pasted) {
        return {.status = PlaceSmartStatus::PasteBlocked};
    }

    auto const createdCount = static_cast<std::size_t>(pasted->count());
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

    auto saveString = geode::utils::file::readString(
        geode::Mod::get()->getResourcesDir() / "template-base.txt"
    ).unwrapOrDefault();
    if (saveString.empty()) {
        return {.status = PasteTemplateStatus::ResourceLoadFailed};
    }

    auto priorUndo = geode::Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = geode::Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(std::move(saveString), false, false);
    if (!pasted) {
        return {.status = PasteTemplateStatus::PasteBlocked};
    }

    auto const createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount == 0) {
        restoreUndoHistory(editorLayer, priorUndo, priorRedo);
        editorUI->updateButtons();
        return {.status = PasteTemplateStatus::NoObjectsPlaced};
    }

    auto const winSize = cocos2d::CCDirector::get()->getWinSize();
    auto const screenCenter = cocos2d::CCPoint{
        winSize.width * 0.5f,
        (winSize.height + editorUI->m_toolbarHeight) * 0.5f,
    };
    auto const worldCenter = editorLayer->m_objectLayer->convertToNodeSpace(screenCenter);
    editorUI->repositionObjectsToCenter(pasted, editorUI->getGridSnappedPos(worldCenter), false);

    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateObjectInfoLabel();

    if (createdCount < kTemplateBaseCount) {
        return {
            .status = PasteTemplateStatus::Partial,
            .createdObjects = createdCount,
            .expectedObjects = kTemplateBaseCount,
        };
    }

    return {
        .status = PasteTemplateStatus::Pasted,
        .createdObjects = createdCount,
    };
}

}
