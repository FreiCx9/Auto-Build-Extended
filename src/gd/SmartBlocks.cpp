#include "gd/SmartBlocks.hpp"
#include "gd/LayoutReader.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>

namespace autobuild::gd {

PlaceSmartBlocksResult placeSmartBlocks(LevelEditorLayer* editorLayer) {
    auto* editorUI = editorLayer ? editorLayer->m_editorUI : nullptr;
    if (!editorUI) {
        return {};
    }

    auto const read = readEditorLayout(editorLayer);
    if (read.isPlaytestActive) {
        return {.status = PlaceSmartStatus::PlaytestActive};
    }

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

    auto const saveString = core::serializeSmartObjects(missing);
    auto* pasted = editorUI->pasteObjects(saveString, false, false);
    if (!pasted) {
        return {.status = PlaceSmartStatus::PasteBlocked};
    }

    auto const createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount == 0) {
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

    return {
        .status = PlaceSmartStatus::Placed,
        .createdObjects = createdCount,
        .alreadyExisting = recognized.objects.size() - missing.size(),
        .skippedObjects = read.skippedObjects + recognized.stats.skippedObjects,
        .stats = recognized.stats,
    };
}

}
