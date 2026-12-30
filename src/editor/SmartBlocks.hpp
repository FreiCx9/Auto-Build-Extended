#pragma once

#include <Geode/utils/cocos.hpp>
#include <cocos2d.h>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class GameObject;
class GJSmartTemplate;
class SmartGameObject;

namespace autobuild {

struct SmartTarget {
    int smartID = 2895;
    cocos2d::CCPoint pos;
    int rotation = 0;
    bool flipX = false;
    bool flipY = false;
};

float normalizeAngle(float deg);
std::optional<float> validFreeRotation(GameObject* obj);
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
std::vector<std::pair<SmartGameObject*, bool>> appendNearbySmartRefs(cocos2d::CCArray* buildObjects);
std::optional<SmartTarget> normalizeSmartBlock(GameObject* obj);
std::vector<SmartTarget> recognizeInteriorTargets(cocos2d::CCArray* objects);
GJSmartTemplate* getInteriorSmartTemplate();
void setInteriorSmartTemplate(int templateID);
void clearInteriorTemplateIfMatches(int templateID);
std::vector<SmartTarget> recognizeSmartTargets(cocos2d::CCArray* objects);
bool objectHasGroup(GameObject* obj, int groupID);
SmartTarget flipSmartTargetY(const SmartTarget& target, float centerY);
geode::Ref<cocos2d::CCArray> expandConnectedStructures(
    cocos2d::CCArray* selected,
    cocos2d::CCArray* allObjects
);
void setSuppressStructureExpand(bool suppress);
bool isStructureExpandSuppressed();
bool placeSmartBlocks();
bool pasteTemplateBase();
bool pasteActiveTemplate();
void restoreUndoHistory(cocos2d::CCArray* priorUndo, cocos2d::CCArray* priorRedo = nullptr);

}
