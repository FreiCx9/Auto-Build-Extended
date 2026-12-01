#pragma once

#include <cstddef>

class LevelEditorLayer;

namespace autobuild::gd {

inline constexpr std::size_t kDecorateWarningThreshold = 4000;

enum class DecorateStatus {
    Decorated,
    AlreadyDecorated,
    NoDecorationGenerated,
    PlaytestActive,
    NoLayoutObjects,
    NoActiveTemplate,
    ConfirmationRequired,
    PasteBlocked,
    NoObjectsPlaced,
    Unavailable,
};

struct DecorateLayoutResult {
    DecorateStatus status = DecorateStatus::Unavailable;
    std::size_t createdObjects = 0;
    std::size_t duplicateObjectsSkipped = 0;
    std::size_t recognizedObjects = 0;
};

[[nodiscard]] DecorateLayoutResult decorateEditorLayout(
    LevelEditorLayer* editorLayer,
    bool ignoreWarning = false
);

}
