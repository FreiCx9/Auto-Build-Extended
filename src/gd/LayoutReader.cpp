#include "gd/LayoutReader.hpp"

#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>
#include <cocos2d.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>

using namespace geode::prelude;

namespace autobuild::gd {

using core::RawObjectKind;

namespace {

RawObjectKind classifyObject(const GameObject* obj) {
    if (obj->m_isTrigger) {
        return RawObjectKind::Other;
    }

    switch (obj->m_objectType) {
    case GameObjectType::Solid:
        return RawObjectKind::Solid;
    case GameObjectType::Slope:
        return obj->m_slopeIsHazard
            ? RawObjectKind::Other
            : RawObjectKind::Slope;
    default:
        return RawObjectKind::Other;
    }
}

core::RawLayoutObject readRawObject(GameObject* obj, RawObjectKind kind) {
    const auto pos = obj->getPosition();

    core::RawLayoutObject item;
    item.objectID = obj->m_objectID;
    item.kind = kind;
    item.isNoTouch = obj->m_isNoTouch;
    item.x = pos.x;
    item.y = pos.y;
    item.width = obj->m_width;
    item.height = obj->m_height;
    item.rotationX = obj->getRotationX();
    item.rotationY = obj->getRotationY();
    item.skewX = obj->getSkewX();
    item.skewY = obj->getSkewY();
    item.scaleX = obj->getRScaleX();
    item.scaleY = obj->getRScaleY();
    item.flipX = obj->m_isFlipX;
    item.flipY = obj->m_isFlipY;
    return item;
}

void appendLayoutObject(GameObject* obj, EditorLayoutReadResult& result) {
    if (obj->m_classType == GameObjectClassType::Smart) {
        if (auto* smartObj = typeinfo_cast<SmartGameObject*>(obj)) {
            result.existingSmartObjects.push_back(readRawObject(obj, RawObjectKind::Other));
            result.existingSmartNodes.push_back(smartObj);
        }
        ++result.skippedObjects;
        return;
    }

    const auto kind = classifyObject(obj);
    if (obj->m_objectID <= 0 || kind == RawObjectKind::Other || obj->m_isNoTouch) {
        ++result.skippedObjects;
        return;
    }

    result.objects.push_back(readRawObject(obj, kind));
}

std::uint64_t packCell(std::int32_t cx, std::int32_t cy) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cx)) << 32) |
        static_cast<std::uint32_t>(cy);
}

std::int32_t cellCoord(float value, float cellSize) {
    return static_cast<std::int32_t>(std::floor(value / cellSize));
}

}

EditorLayoutReadResult readLayoutObjects(CCArray* objects) {
    EditorLayoutReadResult result;
    if (!objects) {
        return result;
    }

    result.objects.reserve(objects->count());
    for (auto* objPtr : CCArrayExt<CCObject*, false>(objects)) {
        if (auto* obj = typeinfo_cast<GameObject*>(objPtr)) {
            appendLayoutObject(obj, result);
        }
    }

    return result;
}

EditorLayoutReadResult readEditorLayout(const LevelEditorLayer* editorLayer) {
    return readLayoutObjects(editorLayer ? editorLayer->m_objects : nullptr);
}

EditorLayoutReadResult readNearbyLayoutContext(
    const LevelEditorLayer* editorLayer,
    std::span<const core::RecognizedSmartObject> targets,
    float margin
) {
    EditorLayoutReadResult result;
    if (!editorLayer || !editorLayer->m_objects || targets.empty()) {
        return result;
    }

    constexpr float kCellSize = 30.f;
    const float searchRadius = std::max(margin, 1.f);
    std::unordered_set<std::uint64_t> activeCells;
    activeCells.reserve(targets.size() * (margin > 0.f ? 16 : 1));
    for (const auto& target : targets) {
        const auto minCx = cellCoord(target.worldX - searchRadius, kCellSize);
        const auto maxCx = cellCoord(target.worldX + searchRadius, kCellSize);
        const auto minCy = cellCoord(target.worldY - searchRadius, kCellSize);
        const auto maxCy = cellCoord(target.worldY + searchRadius, kCellSize);
        for (std::int32_t cy = minCy; cy <= maxCy; ++cy) {
            for (std::int32_t cx = minCx; cx <= maxCx; ++cx) {
                activeCells.insert(packCell(cx, cy));
            }
        }
    }

    for (auto* objPtr : CCArrayExt<CCObject*, false>(editorLayer->m_objects)) {
        auto* obj = typeinfo_cast<GameObject*>(objPtr);
        if (!obj) {
            continue;
        }
        const auto pos = obj->getPosition();
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) {
            continue;
        }
        if (activeCells.contains(packCell(cellCoord(pos.x, kCellSize), cellCoord(pos.y, kCellSize)))) {
            appendLayoutObject(obj, result);
        }
    }

    return result;
}

}
