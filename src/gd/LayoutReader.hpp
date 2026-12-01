#pragma once

#include "core/LayoutRecognizer.hpp"

#include <cstddef>
#include <span>
#include <vector>

class LevelEditorLayer;
class SmartGameObject;

namespace cocos2d {
class CCArray;
}

namespace autobuild::gd {

struct EditorLayoutReadResult {
    std::vector<core::RawLayoutObject> objects;
    std::vector<core::RawLayoutObject> existingSmartObjects;
    std::vector<SmartGameObject*> existingSmartNodes;
    std::size_t skippedObjects = 0;
};

EditorLayoutReadResult readEditorLayout(const LevelEditorLayer* editorLayer);
EditorLayoutReadResult readLayoutObjects(cocos2d::CCArray* objects);
EditorLayoutReadResult readNearbyLayoutContext(
    const LevelEditorLayer* editorLayer,
    std::span<const core::RecognizedSmartObject> targets,
    float margin
);

}
