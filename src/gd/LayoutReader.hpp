#pragma once

#include "core/LayoutRecognizer.hpp"

#include <cstddef>
#include <vector>

class LevelEditorLayer;

namespace autobuild::gd {

struct EditorLayoutReadResult {
    std::vector<autobuild::core::RawLayoutObject> objects;
    std::vector<autobuild::core::RawLayoutObject> existingSmartObjects;
    std::size_t skippedObjects = 0;
    bool isPlaytestActive = false;
};

[[nodiscard]] EditorLayoutReadResult readEditorLayout(LevelEditorLayer const* editorLayer);

}
