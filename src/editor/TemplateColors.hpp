#pragma once

#include <cocos2d.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace cocos2d {
class CCArray;
}

class GJSmartPrefab;
class GJSmartTemplate;
class LevelEditorLayer;

namespace autobuild {

struct ColorRemapPlan {
    int templateID = 0;
    std::unordered_map<int, int> cachedMap;
    std::unordered_map<int, std::string> colorDefs;
};

struct RemapPrepareResult {
    bool ok = false;
    ColorRemapPlan plan;
    std::string error;
};

struct ResolvedTemplateColor {
    cocos2d::ccColor3B rgb{255, 255, 255};
    bool blending = false;
    float opacity = 1.f;
};

std::unordered_map<int, ResolvedTemplateColor> resolveSavedTemplateColors(int templateID);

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
void clearSessionColorCache();

RemapPrepareResult prepareGeneratedColorRemap(
    GJSmartTemplate* smartTemplate,
    cocos2d::CCArray* generatedObjects
);

bool objectMatchesTemplateColors(
    LevelEditorLayer* editorLayer,
    const GameObject* existingObj,
    const GameObject* generatedObj,
    const ColorRemapPlan& plan
);

RemapPrepareResult allocateAndCommitColorRemap(
    LevelEditorLayer* editorLayer,
    cocos2d::CCArray* survivingObjects,
    const ColorRemapPlan& plan
);

}
