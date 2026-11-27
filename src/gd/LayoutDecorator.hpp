#pragma once

#include <cstddef>

class LevelEditorLayer;

namespace autobuild::gd {

enum class DecorateStatus {
    Decorated,
    AlreadyDecorated,
    NoDecorationGenerated,
    PlaytestActive,
    NoLayoutObjects,
    NoActiveTemplate,
    PasteBlocked,
    NoObjectsPlaced,
    Unavailable,
};

struct DecorateLayoutResult {
    DecorateStatus status = DecorateStatus::Unavailable;
    std::size_t createdObjects = 0;
    std::size_t duplicateObjectsSkipped = 0;
};

[[nodiscard]] DecorateLayoutResult decorateEditorLayout(LevelEditorLayer* editorLayer);

}
