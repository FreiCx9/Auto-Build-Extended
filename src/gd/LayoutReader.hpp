#pragma once

#include "core/LayoutRecognizer.hpp"

#include <cstddef>
#include <vector>

class LevelEditorLayer;
class SmartGameObject;

namespace autobuild::gd {

struct EditorLayoutReadResult {
    std::vector<core::RawLayoutObject> objects;
    std::vector<core::RawLayoutObject> existingSmartObjects;
    std::vector<SmartGameObject*> existingSmartNodes;
    std::size_t skippedObjects = 0;
    bool isPlaytestActive = false;
};

[[nodiscard]] EditorLayoutReadResult readEditorLayout(LevelEditorLayer const* editorLayer);

}
