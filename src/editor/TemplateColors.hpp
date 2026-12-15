#pragma once

#include <string_view>
#include <unordered_set>

namespace cocos2d {
class CCArray;
}

class GJSmartPrefab;
class GJSmartTemplate;
class LevelEditorLayer;

namespace autobuild {

std::unordered_set<int> extractCustomColorChannels(std::string_view saveStrings);

void captureTemplateColors(
    int templateID,
    const std::unordered_set<int>& channels,
    LevelEditorLayer* editorLayer
);

void captureNativeTemplateColors(
    GJSmartTemplate* smartTemplate,
    const std::unordered_set<GJSmartPrefab*>& priorPrefabs,
    LevelEditorLayer* editorLayer
);

void clearTemplateColors(int templateID);
void pruneTemplateColors(cocos2d::CCArray* smartTemplates);

}
