#pragma once

#include <array>
#include <cocos2d.h>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace autobuild {

enum class ExtendedType {
    SpikeFull,
    SpikeFlat,
    SpikeMedium,
    SpikeSmall,
    SawLarge,
    SawMedium,
    SawSmall,
    Orb,
    GravityPortal,
    GameModePortal,
    SizePortal,
    SpeedSlow,
    SpeedNormal,
    SpeedFast,
    SpeedFaster,
    SpeedFastest,
    DualPortal,
    MirrorPortal,
};

inline constexpr std::size_t kExtendedCategoryCount = 18;

struct ExtendedTarget {
    ExtendedType type = ExtendedType::SpikeFull;
    cocos2d::CCPoint pos;
    float rotation = 0.f;
    bool flipX = false;
    bool flipY = false;
};

std::vector<ExtendedTarget> recognizeExtendedTargets(cocos2d::CCArray* objects);
bool captureExtendedDecoration(cocos2d::CCArray* objects, bool quietIfEmpty = false);
void clearExtendedTemplates(int templateID);
void pruneExtendedTemplates(cocos2d::CCArray* smartTemplates);
std::array<std::size_t, kExtendedCategoryCount> extendedTemplateObjectCounts();
std::vector<std::pair<std::string, std::string>> activeExtendedDesigns();
cocos2d::CCArray* pasteExtendedDecoration(const std::vector<ExtendedTarget>& targets);
void removeObjectsWithoutUndo(cocos2d::CCArray* objects);
bool verifyPastedObjects(cocos2d::CCArray* pasted, std::size_t expectedCount);

}
