#pragma once

#include <cstddef>

class EditorUI;
class LevelEditorLayer;

namespace cocos2d {
class CCArray;
}

namespace autobuild::gd {

std::size_t pruneExistingDuplicates(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    cocos2d::CCArray* generatedObjects
);

}
