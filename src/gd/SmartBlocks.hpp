#pragma once

#include "core/LayoutRecognizer.hpp"

#include <cstddef>

class LevelEditorLayer;

namespace autobuild::gd {

enum class PlaceSmartStatus {
    Placed,
    Partial,
    AllAlreadyExist,
    PlaytestActive,
    NoLayoutObjects,
    PasteBlocked,
    NoObjectsPlaced,
    Unavailable,
};

struct PlaceSmartBlocksResult {
    PlaceSmartStatus status = PlaceSmartStatus::Unavailable;
    std::size_t createdObjects = 0;
    std::size_t expectedObjects = 0;
    std::size_t alreadyExisting = 0;
    core::LayoutRecognitionStats stats{};
};

enum class PasteTemplateStatus {
    Pasted,
    Partial,
    PlaytestActive,
    ResourceLoadFailed,
    PasteBlocked,
    NoObjectsPlaced,
    Unavailable,
};

struct PasteTemplateBaseResult {
    PasteTemplateStatus status = PasteTemplateStatus::Unavailable;
    std::size_t createdObjects = 0;
    std::size_t expectedObjects = 0;
};

[[nodiscard]] PlaceSmartBlocksResult placeSmartBlocks(LevelEditorLayer* editorLayer);
[[nodiscard]] PasteTemplateBaseResult pasteTemplateBase(LevelEditorLayer* editorLayer);

}
