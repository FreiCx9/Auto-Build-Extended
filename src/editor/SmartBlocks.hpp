#pragma once

#include <Geode/utils/cocos.hpp>
#include <cocos2d.h>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

class GameObject;

namespace autobuild {

struct SmartTarget {
    int smartID = 2895;
    cocos2d::CCPoint pos;
    int rotation = 0;
    bool flipX = false;
    bool flipY = false;
};

std::optional<int> validRotation(GameObject* obj);
bool lessSmartTarget(const SmartTarget& a, const SmartTarget& b);
std::optional<std::size_t> findSmartTargetIndex(
    const std::vector<SmartTarget>& sortedTargets,
    const SmartTarget& key
);
std::string serializeSmartTargets(
    const std::vector<SmartTarget>& objects,
    bool referenceOnly = false
);
geode::Ref<cocos2d::CCArray> collectNearbyObjects(const std::vector<SmartTarget>& targets);
std::optional<SmartTarget> normalizeSmartBlock(GameObject* obj);
std::vector<SmartTarget> recognizeSmartTargets(cocos2d::CCArray* objects);
bool placeSmartBlocks();
bool pasteTemplateBase();
bool pasteActiveTemplate();
void restoreUndoHistory(cocos2d::CCArray* priorUndo, cocos2d::CCArray* priorRedo = nullptr);

}
