#include "gd/LayoutReader.hpp"

#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>

namespace autobuild::gd {

using core::RawObjectKind;

namespace {

RawObjectKind classifyObject(GameObject const* obj) noexcept {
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

core::RawLayoutObject readRawObject(GameObject* obj, RawObjectKind kind) noexcept {
    auto const pos = obj->getPosition();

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

}

EditorLayoutReadResult readEditorLayout(LevelEditorLayer const* editorLayer) {
    EditorLayoutReadResult result;
    if (!editorLayer || !editorLayer->m_objects) {
        return result;
    }
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        result.isPlaytestActive = true;
        return result;
    }

    result.objects.reserve(editorLayer->m_objects->count());
    for (auto* objPtr : geode::cocos::CCArrayExt<cocos2d::CCObject*, false>(editorLayer->m_objects)) {
        auto* obj = geode::cast::typeinfo_cast<GameObject*>(objPtr);
        if (!obj) {
            continue;
        }

        if (obj->m_classType == GameObjectClassType::Smart) {
            if (auto* smartObj = geode::cast::typeinfo_cast<SmartGameObject*>(obj)) {
                result.existingSmartObjects.push_back(readRawObject(obj, RawObjectKind::Other));
                result.existingSmartNodes.push_back(smartObj);
            }
            ++result.skippedObjects;
            continue;
        }

        auto const kind = classifyObject(obj);
        if (obj->m_objectID <= 0 || kind == RawObjectKind::Other || obj->m_isNoTouch) {
            ++result.skippedObjects;
            continue;
        }

        result.objects.push_back(readRawObject(obj, kind));
    }

    return result;
}

}
