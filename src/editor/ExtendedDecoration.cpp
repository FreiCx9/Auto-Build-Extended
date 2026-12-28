#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"
#include "editor/TemplateColors.hpp"
#include "utils/Lang.hpp"
#include "utils/ObjectString.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/cocos.hpp>
#include <fmt/format.h>
#include <matjson.hpp>
#include <matjson/stl_serialize.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr CCPoint kBakeAnchor{500.f, 500.f};
constexpr float kCaptureZone = 100.f;
constexpr std::string_view kSavedTemplatesKey = "extended-templates";

struct RelativeTransform {
    bool flipX = false;
    bool flipY = false;
    float rotationCW = 0.f;

    bool operator==(const RelativeTransform&) const = default;
};

struct ExtendedTemplate {
    std::vector<std::string> segments;
    float baseRot = 0.f;
    bool baseFlipX = false;
    bool baseFlipY = false;
};

struct VariantCache {
    ExtendedType type = ExtendedType::SpikeFull;
    RelativeTransform tf;
    std::vector<std::string> segments;
};

const char* extendedTypeKey(ExtendedType type) {
    switch (type) {
    case ExtendedType::SpikeFull: return "spike-full";
    case ExtendedType::SpikeFlat: return "spike-flat";
    case ExtendedType::SpikeMedium: return "spike-medium";
    case ExtendedType::SpikeSmall: return "spike-small";
    case ExtendedType::SawLarge: return "saw-large";
    case ExtendedType::SawMedium: return "saw-medium";
    case ExtendedType::SawSmall: return "saw-small";
    case ExtendedType::Orb: return "orb";
    case ExtendedType::GravityPortal: return "gravity-portal";
    case ExtendedType::GameModePortal: return "game-mode-portal";
    case ExtendedType::SizePortal: return "size-portal";
    case ExtendedType::SpeedSlow: return "speed-slow";
    case ExtendedType::SpeedNormal: return "speed-normal";
    case ExtendedType::SpeedFast: return "speed-fast";
    case ExtendedType::SpeedFaster: return "speed-faster";
    case ExtendedType::SpeedFastest: return "speed-fastest";
    case ExtendedType::DualPortal: return "dual-portal";
    case ExtendedType::MirrorPortal: return "mirror-portal";
    }
    return "unknown";
}

GJSmartTemplate* activeSmartTemplate() {
    return GameLevelManager::get()->m_smartTemplate;
}

const matjson::Value* findCategory(int templateID, ExtendedType type) {
    const auto& cat = Mod::get()->getSaveContainerConst()[kSavedTemplatesKey][std::to_string(templateID)][extendedTypeKey(type)];
    return cat.isObject() ? &cat : nullptr;
}

std::optional<ExtendedTemplate> loadExtendedTemplate(int templateID, ExtendedType type) {
    const auto* catPtr = findCategory(templateID, type);
    if (!catPtr) {
        return std::nullopt;
    }
    const auto& cat = *catPtr;
    auto segments = cat["segments"].as<std::vector<std::string>>().unwrapOrDefault();
    if (segments.empty()) {
        return std::nullopt;
    }

    return ExtendedTemplate{
        .segments = std::move(segments),
        .baseRot = normalizeAngle(static_cast<float>(cat["rot"].as<double>().unwrapOr(0.0))),
        .baseFlipX = cat["flipX"].as<bool>().unwrapOr(false),
        .baseFlipY = cat["flipY"].as<bool>().unwrapOr(false),
    };
}

void saveExtendedTemplates(int templateID, const std::vector<std::pair<ExtendedType, ExtendedTemplate>>& entries) {
    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedTemplatesKey);
    if (!saved.isObject()) {
        saved = matjson::Value::object();
    }
    const auto tplKey = std::to_string(templateID);
    if (!saved[tplKey].isObject()) {
        saved[tplKey] = matjson::Value::object();
    }
    for (const auto& [type, tpl] : entries) {
        saved[tplKey].set(extendedTypeKey(type), matjson::makeObject({
            {"rot", tpl.baseRot},
            {"flipX", tpl.baseFlipX},
            {"flipY", tpl.baseFlipY},
            {"segments", tpl.segments},
        }));
    }
    Mod::get()->setSavedValue(kSavedTemplatesKey, saved);
    (void)Mod::get()->saveData();
}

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

RelativeTransform computeRelativeTransform(
    const ExtendedTemplate& tpl,
    const ExtendedTarget& target
) {
    const bool baseMirrored = tpl.baseFlipX != tpl.baseFlipY;
    const bool targetMirrored = target.flipX != target.flipY;
    const float baseAngle = normalizeAngle(tpl.baseRot + (tpl.baseFlipX ? 180.f : 0.f));
    const float targetAngle = normalizeAngle(target.rotation + (target.flipX ? 180.f : 0.f));

    if (baseMirrored == targetMirrored) {
        return {.rotationCW = normalizeAngle(targetAngle - baseAngle)};
    }

    const float rotAfterFlipX = normalizeAngle(targetAngle + baseAngle + 180.f);
    if (rotAfterFlipX == 180.f) {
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

    const auto rot = validFreeRotation(obj);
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
    if (tf.rotationCW != 0.f) {
        editorUI->rotateObjects(pasted, tf.rotationCW, CCPointZero, false);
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
    if (!tf.flipX && !tf.flipY && tf.rotationCW == 0.f) {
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
        Notification::create(tr("could-not-place-deco"), NotificationIcon::Warning)->show();
        return false;
    }
    return true;
}

bool captureExtendedDecoration(CCArray* objects, bool quietIfEmpty) {
    auto* editorLayer = LevelEditorLayer::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create(tr("stop-playtest-first"), NotificationIcon::Warning)->show();
        return false;
    }

    auto* smartTemplate = activeSmartTemplate();
    if (!smartTemplate) {
        Notification::create(tr("select-smart-template-first"), NotificationIcon::Warning)->show();
        return false;
    }

    if (!objects || objects->count() < 2) {
        if (!quietIfEmpty) {
            Notification::create(tr("select-1-supported"), NotificationIcon::Warning)->show();
        }
        return false;
    }

    std::vector<ExtendedTarget> anchors;
    std::vector<GameObject*> decoNodes;
    bool hasNativeSmart = false;
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        if (const auto target = recognizeExtendedTarget(obj)) {
            anchors.push_back(*target);
            continue;
        }
        if (obj->m_classType == GameObjectClassType::Smart) {
            hasNativeSmart = true;
            continue;
        }
        if (isAllowedDecoObject(obj)) {
            decoNodes.push_back(obj);
        }
    }

    if (anchors.empty() || decoNodes.empty()) {
        if (!quietIfEmpty) {
            Notification::create(tr("select-1-supported"), NotificationIcon::Warning)->show();
        }
        return false;
    }

    for (std::size_t i = 0; i < anchors.size(); ++i) {
        for (std::size_t j = i + 1; j < anchors.size(); ++j) {
            if (anchors[i].type == anchors[j].type) {
                Notification::create(tr("ambiguous-selection"), NotificationIcon::Warning)->show();
                return false;
            }
        }
    }

    const bool useZone = anchors.size() > 1 || hasNativeSmart;

    std::vector<std::vector<GameObject*>> buckets(anchors.size());
    for (auto* deco : decoNodes) {
        std::size_t owner = buckets.size();
        int matches = 0;
        for (std::size_t i = 0; i < anchors.size(); ++i) {
            if (!useZone ||
                (std::abs(deco->getPositionX() - anchors[i].pos.x) <= kCaptureZone &&
                 std::abs(deco->getPositionY() - anchors[i].pos.y) <= kCaptureZone)) {
                ++matches;
                owner = i;
            }
        }
        if (matches > 1) {
            Notification::create(tr("ambiguous-selection"), NotificationIcon::Warning)->show();
            return false;
        }
        if (matches == 1) {
            buckets[owner].push_back(deco);
        }
    }

    std::vector<std::pair<ExtendedType, ExtendedTemplate>> toSave;
    for (std::size_t i = 0; i < anchors.size(); ++i) {
        // keep the old template if empty
        if (buckets[i].empty()) {
            continue;
        }
        ExtendedTemplate tpl;
        tpl.baseRot = anchors[i].rotation;
        tpl.baseFlipX = anchors[i].flipX;
        tpl.baseFlipY = anchors[i].flipY;
        tpl.segments.reserve(buckets[i].size());
        for (auto* obj : buckets[i]) {
            const auto seg = shiftObjectString(obj->getSaveString(editorLayer), -anchors[i].pos.x, -anchors[i].pos.y);
            if (!seg) {
                Notification::create(tr("could-not-capture-deco"), NotificationIcon::Warning)->show();
                return false;
            }
            tpl.segments.push_back(*seg);
        }
        toSave.emplace_back(anchors[i].type, std::move(tpl));
    }

    if (toSave.empty()) {
        if (!quietIfEmpty) {
            Notification::create(tr("no-deco-captured"), NotificationIcon::Warning)->show();
        }
        return false;
    }

    saveExtendedTemplates(smartTemplate->m_nameIndex, toSave);

    std::unordered_set<int> usedColors;
    for (const auto& [_, tpl] : toSave) {
        for (const auto& seg : tpl.segments) {
            const auto chs = extractCustomColorChannels(seg);
            usedColors.insert(chs.begin(), chs.end());
        }
    }
    captureTemplateColors(smartTemplate->m_nameIndex, usedColors, editorLayer);

    Notification::create(
        fmt::format(
            fmt::runtime(tr(toSave.size() == 1 ? "captured-category" : "captured-categories")),
            toSave.size()
        ),
        NotificationIcon::Info
    )->show();
    return true;
}

void clearExtendedTemplates(int templateID) {
    const auto key = std::to_string(templateID);
    if (!Mod::get()->getSaveContainerConst()[kSavedTemplatesKey].contains(key)) {
        return;
    }
    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedTemplatesKey);
    saved.erase(key);
    Mod::get()->setSavedValue(kSavedTemplatesKey, saved);
    (void)Mod::get()->saveData();
}

void pruneExtendedTemplates(CCArray* smartTemplates) {
    // null doesn't mean empty
    if (!smartTemplates) {
        return;
    }
    const auto& current = Mod::get()->getSaveContainerConst()[kSavedTemplatesKey];

    std::vector<std::string> validKeys;
    validKeys.reserve(smartTemplates->count());
    for (auto* tpl : CCArrayExt<GJSmartTemplate*, false>(smartTemplates)) {
        if (tpl) {
            validKeys.push_back(std::to_string(tpl->m_nameIndex));
        }
    }

    std::vector<std::string> staleKeys;
    for (const auto& entry : current) {
        if (const auto key = entry.getKey()) {
            if (std::ranges::find(validKeys, *key) == validKeys.end()) {
                staleKeys.push_back(*key);
            }
        }
    }
    if (staleKeys.empty()) {
        return;
    }
    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedTemplatesKey);
    for (const auto& key : staleKeys) {
        saved.erase(key);
    }
    Mod::get()->setSavedValue(kSavedTemplatesKey, saved);
    (void)Mod::get()->saveData();
}

std::array<std::size_t, kExtendedCategoryCount> extendedTemplateObjectCounts() {
    std::array<std::size_t, kExtendedCategoryCount> counts{};
    if (auto* smartTemplate = activeSmartTemplate()) {
        for (std::size_t i = 0; i < counts.size(); ++i) {
            if (const auto* cat = findCategory(smartTemplate->m_nameIndex, static_cast<ExtendedType>(i))) {
                counts[i] = (*cat)["segments"].size();
            }
        }
    }
    return counts;
}

std::vector<std::pair<std::string, std::string>> activeExtendedDesigns() {
    std::vector<std::pair<std::string, std::string>> designs;
    auto* smartTemplate = activeSmartTemplate();
    if (!smartTemplate) {
        return designs;
    }
    for (std::size_t i = 0; i < kExtendedCategoryCount; ++i) {
        const auto type = static_cast<ExtendedType>(i);
        const auto* cat = findCategory(smartTemplate->m_nameIndex, type);
        if (!cat || !cat->contains("segments") || !(*cat)["segments"].isArray()) {
            continue;
        }
        std::string combined;
        for (const auto& seg : (*cat)["segments"]) {
            if (seg.isString()) {
                combined += seg.asString().unwrapOr("");
            }
        }
        if (!combined.empty()) {
            designs.emplace_back(extendedTypeKey(type), std::move(combined));
        }
    }
    return designs;
}

CCArray* pasteExtendedDecoration(const std::vector<ExtendedTarget>& targets) {
    auto* smartTemplate = activeSmartTemplate();
    if (!smartTemplate) {
        return nullptr;
    }

    std::array<std::optional<ExtendedTemplate>, kExtendedCategoryCount> loaded;
    std::vector<VariantCache> variants;
    std::string combinedSave;
    std::size_t expectedObjects = 0;

    for (const auto& target : targets) {
        auto& slot = loaded[static_cast<std::size_t>(target.type)];
        if (!slot) {
            slot = loadExtendedTemplate(smartTemplate->m_nameIndex, target.type);
            if (!slot) {
                return nullptr;
            }
        }
        const auto tf = computeRelativeTransform(*slot, target);
        const auto* segments = getVariantSegments(variants, target.type, *slot, tf);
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
