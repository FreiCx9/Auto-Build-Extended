#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"
#include "utils/ObjectString.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/cocos.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr CCPoint kBakeAnchor{500.f, 500.f};

struct RelativeTransform {
    bool flipX = false;
    bool flipY = false;
    int rotationCW = 0;

    bool operator==(const RelativeTransform&) const = default;
};

struct ExtendedTemplate {
    std::vector<std::string> segments;
    int baseRot = 0;
    bool baseFlipX = false;
    bool baseFlipY = false;
};

struct VariantCache {
    ExtendedType type = ExtendedType::SpikeFull;
    RelativeTransform tf;
    std::vector<std::string> segments;
};

std::array<ExtendedTemplate, 18> g_extendedTemplates;

std::optional<ExtendedType> extendedTypeForID(int objectID) {
    switch (objectID) {
    case 8:
    case 216:
        return ExtendedType::SpikeFull;
    case 39:
    case 217:
        return ExtendedType::SpikeFlat;
    case 103:
    case 218:
        return ExtendedType::SpikeMedium;
    case 392:
    case 458:
        return ExtendedType::SpikeSmall;
    case 88:
    case 186:
    case 397:
    case 675:
    case 678:
    case 1705:
    case 1708:
    case 1734:
        return ExtendedType::SawLarge;
    case 89:
    case 187:
    case 398:
    case 676:
    case 679:
    case 1706:
    case 1709:
    case 1735:
        return ExtendedType::SawMedium;
    case 98:
    case 188:
    case 399:
    case 677:
    case 680:
    case 1707:
    case 1710:
    case 1736:
        return ExtendedType::SawSmall;
    case 36:
    case 84:
    case 141:
    case 1022:
    case 1330:
    case 1333:
        return ExtendedType::Orb;
    case 10:
    case 11:
    case 2926:
        return ExtendedType::GravityPortal;
    case 12:
    case 13:
    case 47:
    case 111:
    case 660:
    case 745:
    case 1331:
    case 1933:
        return ExtendedType::GameModePortal;
    case 99:
    case 101:
        return ExtendedType::SizePortal;
    case 200:
        return ExtendedType::SpeedSlow;
    case 201:
        return ExtendedType::SpeedNormal;
    case 202:
        return ExtendedType::SpeedFast;
    case 203:
        return ExtendedType::SpeedFaster;
    case 1334:
        return ExtendedType::SpeedFastest;
    case 286:
    case 287:
        return ExtendedType::DualPortal;
    case 45:
    case 46:
        return ExtendedType::MirrorPortal;
    default:
        return std::nullopt;
    }
}

const char* extendedTypeName(ExtendedType type) {
    switch (type) {
    case ExtendedType::SpikeFull: return "full spike";
    case ExtendedType::SpikeFlat: return "flat spike";
    case ExtendedType::SpikeMedium: return "medium spike";
    case ExtendedType::SpikeSmall: return "small spike";
    case ExtendedType::SawLarge: return "large saw";
    case ExtendedType::SawMedium: return "medium saw";
    case ExtendedType::SawSmall: return "small saw";
    case ExtendedType::Orb: return "orb";
    case ExtendedType::GravityPortal: return "gravity portal";
    case ExtendedType::GameModePortal: return "game mode portal";
    case ExtendedType::SizePortal: return "size portal";
    case ExtendedType::SpeedSlow: return "slow speed portal";
    case ExtendedType::SpeedNormal: return "normal speed portal";
    case ExtendedType::SpeedFast: return "fast speed portal";
    case ExtendedType::SpeedFaster: return "faster speed portal";
    case ExtendedType::SpeedFastest: return "fastest speed portal";
    case ExtendedType::DualPortal: return "dual portal";
    case ExtendedType::MirrorPortal: return "mirror portal";
    }
    return "object";
}

RelativeTransform computeRelativeTransform(
    const ExtendedTemplate& tpl,
    const ExtendedTarget& target
) {
    const bool baseMirrored = tpl.baseFlipX != tpl.baseFlipY;
    const bool targetMirrored = target.flipX != target.flipY;
    const int baseAngle = (tpl.baseRot + (tpl.baseFlipX ? 180 : 0)) % 360;
    const int targetAngle = (target.rotation + (target.flipX ? 180 : 0)) % 360;

    if (baseMirrored == targetMirrored) {
        return {.rotationCW = (targetAngle - baseAngle + 360) % 360};
    }

    const int rotAfterFlipX = (targetAngle + baseAngle + 180) % 360;
    if (rotAfterFlipX == 180) {
        return {.flipY = true};
    }
    return {.flipX = true, .rotationCW = rotAfterFlipX};
}

bool lessExtendedTarget(const ExtendedTarget& a, const ExtendedTarget& b) {
    const float ay = worldYToSaveY(a.pos.y);
    const float by = worldYToSaveY(b.pos.y);
    if (ay != by) return ay < by;
    if (a.pos.x != b.pos.x) return a.pos.x < b.pos.x;
    if (a.type != b.type) return a.type < b.type;
    if (a.rotation != b.rotation) return a.rotation < b.rotation;
    if (a.flipX != b.flipX) return a.flipX < b.flipX;
    return a.flipY < b.flipY;
}

bool equalExtendedTarget(const ExtendedTarget& a, const ExtendedTarget& b) {
    return worldYToSaveY(a.pos.y) == worldYToSaveY(b.pos.y) &&
        a.pos.x == b.pos.x &&
        a.type == b.type &&
        a.rotation == b.rotation &&
        a.flipX == b.flipX &&
        a.flipY == b.flipY;
}

std::optional<ExtendedTarget> recognizeExtendedTarget(GameObject* obj) {
    if (obj->m_isTrigger || obj->m_isNoTouch) {
        return std::nullopt;
    }
    const auto type = extendedTypeForID(obj->m_objectID);
    if (!type) {
        return std::nullopt;
    }

    const auto rot = validRotation(obj);
    if (!rot) {
        return std::nullopt;
    }

    return ExtendedTarget{
        .type = *type,
        .pos = obj->getPosition(),
        .rotation = *rot,
        .flipX = obj->m_isFlipX,
        .flipY = obj->m_isFlipY,
    };
}

bool isAllowedDecoObject(const GameObject* obj) {
    if (obj->m_isTrigger ||
        obj->m_isStartPos ||
        obj->m_classType == GameObjectClassType::Smart ||
        obj->m_objectID == 747 ||
        obj->m_objectID == 749 ||
        obj->m_objectID == 2064 ||
        obj->m_objectID == 2902) {
        return false;
    }
    switch (obj->m_objectType) {
    case GameObjectType::SecretCoin:
    case GameObjectType::UserCoin:
    case GameObjectType::Collectible:
        return false;
    default:
        return true;
    }
}

CCArray* pastePreservingLayers(std::string saveString) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    const bool prevKeepLayer = editorLayer->m_keepEditorLayer;
    editorLayer->m_keepEditorLayer = true;
    auto* pasted = editorUI->pasteObjects(std::move(saveString), false, true);
    editorLayer->m_keepEditorLayer = prevKeepLayer;
    return pasted;
}

std::optional<std::vector<std::string>> bakeVariant(
    const ExtendedTemplate& tpl,
    const RelativeTransform& tf
) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();

    auto bakeInput = fmt::format(
        "1,8,2,{},3,{},34,1;",
        kBakeAnchor.x,
        worldYToSaveY(kBakeAnchor.y)
    );
    for (const auto& seg : tpl.segments) {
        const auto shifted = shiftObjectString(seg, kBakeAnchor.x, kBakeAnchor.y);
        if (!shifted) {
            return std::nullopt;
        }
        bakeInput += *shifted;
    }

    auto* pasted = pastePreservingLayers(std::move(bakeInput));
    if (!verifyPastedObjects(pasted, 1 + tpl.segments.size())) {
        return std::nullopt;
    }

    std::vector<GameObject*> groupParents;
    // use the spike as the pivot, not the whole deco
    for (unsigned int i = 1; i < pasted->count(); ++i) {
        auto* go = static_cast<GameObject*>(pasted->objectAtIndex(i));
        if (go->m_hasGroupParent) {
            groupParents.push_back(go);
            go->m_hasGroupParent = false;
        }
    }

    if (tf.flipY) {
        editorUI->flipObjectsY(pasted);
    }
    if (tf.flipX) {
        editorUI->flipObjectsX(pasted);
    }
    if (tf.rotationCW != 0) {
        editorUI->rotateObjects(pasted, static_cast<float>(tf.rotationCW), CCPointZero, false);
    }

    for (auto* go : groupParents) {
        go->m_hasGroupParent = true;
    }

    const auto anchorPos = static_cast<GameObject*>(pasted->objectAtIndex(0))->getPosition();
    std::vector<std::string> segments;
    segments.reserve(pasted->count() - 1);
    for (unsigned int i = 1; i < pasted->count(); ++i) {
        auto* go = static_cast<GameObject*>(pasted->objectAtIndex(i));
        const auto seg = shiftObjectString(go->getSaveString(editorLayer), -anchorPos.x, -anchorPos.y);
        if (!seg) {
            removeObjectsWithoutUndo(pasted);
            return std::nullopt;
        }
        segments.push_back(*seg);
    }

    removeObjectsWithoutUndo(pasted);
    return segments;
}

const std::vector<std::string>* getVariantSegments(
    std::vector<VariantCache>& variants,
    ExtendedType type,
    const ExtendedTemplate& tpl,
    const RelativeTransform& tf
) {
    if (!tf.flipX && !tf.flipY && tf.rotationCW == 0) {
        return &tpl.segments;
    }
    for (const auto& entry : variants) {
        if (entry.type == type && entry.tf == tf) {
            return &entry.segments;
        }
    }
    auto baked = bakeVariant(tpl, tf);
    if (!baked) {
        return nullptr;
    }
    variants.push_back({type, tf, std::move(*baked)});
    return &variants.back().segments;
}

}

std::vector<ExtendedTarget> recognizeExtendedTargets(CCArray* objects) {
    std::vector<ExtendedTarget> targets;
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        if (const auto out = recognizeExtendedTarget(obj)) {
            targets.push_back(*out);
        }
    }
    std::sort(targets.begin(), targets.end(), lessExtendedTarget);
    targets.erase(std::unique(targets.begin(), targets.end(), equalExtendedTarget), targets.end());
    return targets;
}

void removeObjectsWithoutUndo(CCArray* objects) {
    if (!objects) {
        return;
    }
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    for (unsigned int i = objects->count(); i > 0; --i) {
        auto* obj = static_cast<GameObject*>(objects->objectAtIndex(i - 1));
        editorUI->deselectObject(obj);
        editorLayer->removeObject(obj, true);
    }
}

bool verifyPastedObjects(CCArray* pasted, std::size_t expectedCount) {
    if (!pasted) {
        return false;
    }
    if (static_cast<std::size_t>(pasted->count()) < expectedCount) {
        removeObjectsWithoutUndo(pasted);
        Notification::create("Could not place decoration objects", NotificationIcon::Warning)->show();
        return false;
    }
    return true;
}

void captureExtendedDecoration() {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create("Stop playtest first", NotificationIcon::Warning)->show();
        return;
    }

    auto selectedObjects = Ref(editorUI->getSelectedObjects());
    if (selectedObjects->count() < 2) {
        Notification::create("Select 1 supported object and its decoration", NotificationIcon::Warning)->show();
        return;
    }

    std::optional<ExtendedTarget> anchor;
    std::vector<GameObject*> decoNodes;
    decoNodes.reserve(selectedObjects->count());

    for (auto* obj : CCArrayExt<GameObject*, false>(selectedObjects)) {
        if (const auto target = recognizeExtendedTarget(obj)) {
            if (anchor) {
                Notification::create("Select 1 supported object and its decoration", NotificationIcon::Warning)->show();
                return;
            }
            anchor = *target;
            continue;
        }
        if (isAllowedDecoObject(obj)) {
            decoNodes.push_back(obj);
        }
    }

    if (!anchor || decoNodes.empty()) {
        Notification::create("Select 1 supported object and its decoration", NotificationIcon::Warning)->show();
        return;
    }

    ExtendedTemplate tpl;
    tpl.baseRot = anchor->rotation;
    tpl.baseFlipX = anchor->flipX;
    tpl.baseFlipY = anchor->flipY;
    tpl.segments.reserve(decoNodes.size());
    for (auto* obj : decoNodes) {
        const auto seg = shiftObjectString(obj->getSaveString(editorLayer), -anchor->pos.x, -anchor->pos.y);
        if (!seg) {
            Notification::create("Could not capture decoration", NotificationIcon::Warning)->show();
            return;
        }
        tpl.segments.push_back(*seg);
    }

    Notification::create(
        fmt::format("Captured {} decoration ({} objects)", extendedTypeName(anchor->type), tpl.segments.size()),
        NotificationIcon::Info
    )->show();
    g_extendedTemplates[static_cast<std::size_t>(anchor->type)] = std::move(tpl);
}

std::size_t extendedTemplateObjectCount(ExtendedType type) {
    return g_extendedTemplates[static_cast<std::size_t>(type)].segments.size();
}

CCArray* pasteExtendedDecoration(const std::vector<ExtendedTarget>& targets) {
    std::vector<VariantCache> variants;
    std::string combinedSave;
    std::size_t expectedObjects = 0;

    for (const auto& target : targets) {
        const auto& tpl = g_extendedTemplates[static_cast<std::size_t>(target.type)];
        const auto tf = computeRelativeTransform(tpl, target);
        const auto* segments = getVariantSegments(variants, target.type, tpl, tf);
        if (!segments) {
            return nullptr;
        }

        for (const auto& seg : *segments) {
            const auto shifted = shiftObjectString(seg, target.pos.x, target.pos.y);
            if (!shifted) {
                return nullptr;
            }
            combinedSave += *shifted;
            ++expectedObjects;
        }
    }

    auto* pasted = pastePreservingLayers(std::move(combinedSave));
    return verifyPastedObjects(pasted, expectedObjects) ? pasted : nullptr;
}

}
