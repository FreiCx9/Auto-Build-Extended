#pragma once

#include <cocos2d.h>
#include <cstddef>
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

struct ExtendedTarget {
    ExtendedType type = ExtendedType::SpikeFull;
    cocos2d::CCPoint pos;
    int rotation = 0;
    bool flipX = false;
    bool flipY = false;
};

std::vector<ExtendedTarget> recognizeExtendedTargets(cocos2d::CCArray* objects);
void captureExtendedDecoration();
std::size_t extendedTemplateObjectCount(ExtendedType type);
cocos2d::CCArray* pasteExtendedDecoration(const std::vector<ExtendedTarget>& targets);
void removeObjectsWithoutUndo(cocos2d::CCArray* objects);
bool verifyPastedObjects(cocos2d::CCArray* pasted, std::size_t expectedCount);

}
