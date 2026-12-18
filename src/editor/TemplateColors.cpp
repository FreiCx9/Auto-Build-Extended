#include "editor/TemplateColors.hpp"
#include "utils/Lang.hpp"

#include <Geode/binding/ColorAction.hpp>
#include <Geode/binding/EffectGameObject.hpp>
#include <Geode/binding/EnterEffectObject.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GameObjectCopy.hpp>
#include <Geode/binding/GameToolbox.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GJSmartPrefab.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/GJSpriteColor.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/general.hpp>
#include <Geode/utils/string.hpp>
#include <fmt/format.h>
#include <matjson.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr int kMaxCustomColorChannel = 999;
constexpr std::string_view kSavedColorsKey = "template-colors";
constexpr std::string_view kDefaultColorDef = "1_255_2_255_3_255_7_1_15_1_8_1";

std::unordered_map<int, std::unordered_map<int, int>> g_sessionCache;
std::unordered_map<int, std::vector<Ref<GameObject>>> g_sessionObjects;

bool isCustomChannel(int id) {
    return id >= 1 && id <= kMaxCustomColorChannel;
}

int activeColorID(const GJSpriteColor* color) {
    if (!color) {
        return 0;
    }
    if (color->m_colorID != 0) {
        return color->m_colorID;
    }
    return color->m_defaultColorID;
}

ColorAction* findColorAction(GJEffectManager* em, int channelID) {
    return em->m_colorActionVector[channelID];
}

// no native method to save individual colors
std::string serializeColorAction(const ColorAction* action) {
    if (!action) {
        return std::string(kDefaultColorDef);
    }

    std::string out = fmt::format("1_{}_2_{}_3_{}_", action->m_fromColor.r, action->m_fromColor.g, action->m_fromColor.b);
    if (action->m_paused) {
        out += "19_1_";
    }
    if (action->m_toColor.r != 0 || action->m_toColor.g != 0 || action->m_toColor.b != 0) {
        out += fmt::format("11_{}_12_{}_13_{}_", action->m_toColor.r, action->m_toColor.g, action->m_toColor.b);
    }
    if (action->m_playerColor != 0) {
        out += fmt::format("4_{}_", action->m_playerColor);
    }
    if (action->m_duration != 0.f) {
        out += fmt::format("16_{}_", action->m_duration);
    }
    if (action->m_blending) {
        out += "5_1_";
    }
    out += fmt::format("7_{}_15_{}_", action->m_fromOpacity, action->m_toOpacity);
    if (action->m_copyOpacity) {
        out += "17_1_";
    }
    if (action->m_copyID != 0) {
        out += fmt::format("9_{}_", action->m_copyID);
    }
    const auto& hsv = action->m_copyHSV;
    if (hsv.h != 0.f || hsv.s != 1.f || hsv.v != 1.f ||
        hsv.absoluteSaturation || hsv.absoluteBrightness) {
        out += fmt::format("10_{}_", GameToolbox::stringFromHSV(hsv, "a"));
    }
    if (action->m_deltaTime > 0.f) {
        out += fmt::format("14_{}_", action->m_deltaTime);
    }
    out += "8_1";
    return out;
}

std::vector<int> collectCopyOrder(
    const std::unordered_set<int>& roots,
    const std::function<int(int)>& nextCopyID
) {
    std::unordered_set<int> visited;
    std::vector<int> ordered;

    std::vector<int> sorted(roots.begin(), roots.end());
    std::sort(sorted.begin(), sorted.end());

    for (const int root : sorted) {
        std::vector<int> chain;
        int id = root;
        while (isCustomChannel(id) && !visited.contains(id)) {
            visited.insert(id);
            chain.push_back(id);
            id = nextCopyID(id);
        }

        // parents first
        std::reverse(chain.begin(), chain.end());
        for (const int orderedID : chain) {
            ordered.push_back(orderedID);
        }
    }
    return ordered;
}

bool isDefaultColorAction(const ColorAction* action) {
    return action->m_fromColor.r == 255 &&
        action->m_fromColor.g == 255 &&
        action->m_fromColor.b == 255 &&
        !action->m_blending &&
        action->m_fromOpacity == 1.f &&
        action->m_copyID == 0 &&
        action->m_playerColor < 1;
}

void markGameObjectColors(
    GameObject* obj,
    std::array<bool, kMaxCustomColorChannel + 1>& used,
    const std::unordered_set<GameObject*>& ignoredObjects
) {
    if (!obj || ignoredObjects.contains(obj)) {
        return;
    }
    for (const int id : {activeColorID(obj->m_baseColor), activeColorID(obj->m_detailColor)}) {
        if (isCustomChannel(id)) {
            used[id] = true;
        }
    }

    auto markTrigger = [&](int targetID, int copyID) {
        if (isCustomChannel(targetID)) {
            used[targetID] = true;
        }
        if (isCustomChannel(copyID)) {
            used[copyID] = true;
        }
    };

    auto* eff = typeinfo_cast<EffectGameObject*>(obj);
    if (eff) {
        if (obj->m_objectID == 899) {
            markTrigger(obj->m_targetColor, eff->m_copyColorID);
        } else if (obj->m_objectID == 1006) {
            int targetID = 0;
            if (eff->m_pulseTargetType == 0) {
                targetID = eff->m_targetGroupID;
            }
            markTrigger(targetID, eff->m_copyColorID);
        }
    }

    auto* enter = typeinfo_cast<EnterEffectObject*>(obj);
    if (enter) {
        markTrigger(enter->m_tintChannelID, 0);
    }
}

void markUndoListColors(
    CCArray* undoList,
    std::array<bool, kMaxCustomColorChannel + 1>& used,
    const std::unordered_set<GameObject*>& ignoredObjects
) {
    if (!undoList) {
        return;
    }
    for (auto* node : CCArrayExt<CCObject*, false>(undoList)) {
        auto* undo = typeinfo_cast<UndoObject*>(node);
        if (!undo) {
            continue;
        }
        if (undo->m_objectCopy) {
            markGameObjectColors(undo->m_objectCopy->m_object, used, ignoredObjects);
        }
        for (auto* elem : CCArrayExt<CCObject*, false>(undo->m_objects)) {
            auto* obj = typeinfo_cast<GameObject*>(elem);
            if (obj) {
                markGameObjectColors(obj, used, ignoredObjects);
            } else {
                auto* copy = typeinfo_cast<GameObjectCopy*>(elem);
                if (copy) {
                    markGameObjectColors(copy->m_object, used, ignoredObjects);
                }
            }
        }
    }
}

void collectObjectColorChannels(
    LevelEditorLayer* editorLayer,
    std::array<bool, kMaxCustomColorChannel + 1>& used,
    const std::unordered_set<GameObject*>& ignoredObjects
) {
    for (auto* obj : CCArrayExt<GameObject*, false>(editorLayer->m_objects)) {
        markGameObjectColors(obj, used, ignoredObjects);
    }
    markUndoListColors(editorLayer->m_undoObjects, used, ignoredObjects);
}

void collectUsedColorChannels(
    LevelEditorLayer* editorLayer,
    std::array<bool, kMaxCustomColorChannel + 1>& used,
    const std::unordered_set<GameObject*>& ignoredObjects
) {
    collectObjectColorChannels(editorLayer, used, ignoredObjects);

    auto* em = editorLayer->m_levelSettings->m_effectManager;
    for (int ch = 1; ch <= 1014; ++ch) {
        auto* action = findColorAction(em, ch);
        if (!action) {
            continue;
        }
        if (ch <= kMaxCustomColorChannel) {
            if (isDefaultColorAction(action)) {
                continue;
            }
            used[ch] = true;
        }
        if (isCustomChannel(action->m_copyID)) {
            used[action->m_copyID] = true;
        }
    }
}

std::unordered_set<int> collectObjectChannels(CCArray* objects) {
    std::unordered_set<int> channels;
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        if (obj->m_baseColor && isCustomChannel(obj->m_baseColor->m_colorID)) {
            channels.insert(obj->m_baseColor->m_colorID);
        }
        if (obj->m_detailColor && isCustomChannel(obj->m_detailColor->m_colorID)) {
            channels.insert(obj->m_detailColor->m_colorID);
        }
    }
    return channels;
}

bool channelMatchesSavedDef(
    GJEffectManager* em,
    ColorAction* scratch,
    int liveID,
    int oldID,
    const ColorRemapPlan& plan,
    const std::unordered_map<int, int>* requiredMapping
) {
    std::unordered_set<int> visited;
    while (isCustomChannel(oldID)) {
        if (visited.contains(oldID)) {
            return false;
        }
        visited.insert(oldID);
        const auto defIt = plan.colorDefs.find(oldID);
        if (defIt == plan.colorDefs.end()) {
            return false;
        }

        scratch->setupFromString(defIt->second);
        const int oldCopyID = scratch->m_copyID;
        auto* liveCA = findColorAction(em, liveID);
        if (isCustomChannel(oldCopyID)) {
            if (!liveCA || !isCustomChannel(liveCA->m_copyID)) {
                return false;
            }
            if (requiredMapping) {
                const auto copyIt = requiredMapping->find(oldCopyID);
                if (copyIt == requiredMapping->end() || copyIt->second != liveCA->m_copyID) {
                    return false;
                }
            }
            scratch->m_copyID = liveCA->m_copyID;
        }
        if (serializeColorAction(liveCA) != serializeColorAction(scratch)) {
            return false;
        }
        if (!isCustomChannel(oldCopyID)) {
            return true;
        }
        oldID = oldCopyID;
        liveID = liveCA->m_copyID;
    }
    return true;
}

void remapObjectColorIDs(CCArray* objects, const std::unordered_map<int, int>& idMap) {
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        for (auto* spriteColor : {obj->m_baseColor, obj->m_detailColor}) {
            if (spriteColor) {
                const auto it = idMap.find(spriteColor->m_colorID);
                if (it != idMap.end()) {
                    spriteColor->m_colorID = it->second;
                }
            }
        }
    }
}

} // namespace

std::unordered_set<int> extractCustomColorChannels(std::string_view saveStrings) {
    std::unordered_set<int> channels;
    for (auto objStr : string::splitView(saveStrings, ';')) {
        if (objStr.empty()) {
            continue;
        }
        const auto parts = string::splitView(objStr, ',');
        for (std::size_t i = 0; i + 1 < parts.size(); i += 2) {
            if (parts[i] != "21" && parts[i] != "22") {
                continue;
            }
            const auto id = numFromString<int>(parts[i + 1]);
            if (id && isCustomChannel(*id)) {
                channels.insert(*id);
            }
        }
    }
    return channels;
}

void captureTemplateColors(
    int templateID,
    const std::unordered_set<int>& channels,
    LevelEditorLayer* editorLayer
) {
    if (channels.empty()) {
        return;
    }
    auto* em = editorLayer->m_levelSettings->m_effectManager;
    const auto allChannels = collectCopyOrder(channels, [em](int ch) {
        auto* ca = findColorAction(em, ch);
        if (!ca) {
            return 0;
        }
        return ca->m_copyID;
    });

    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedColorsKey);
    if (!saved.isObject()) {
        saved = matjson::Value::object();
    }
    const auto tplKey = std::to_string(templateID);
    if (!saved[tplKey].isObject()) {
        saved[tplKey] = matjson::Value::object();
    }

    bool overwroteExisting = false;
    for (const int ch : allChannels) {
        const auto chKey = std::to_string(ch);
        const auto newDef = serializeColorAction(findColorAction(em, ch));
        const auto prev = saved[tplKey][chKey].asString();
        if (prev && *prev != newDef) {
            overwroteExisting = true;
        }
        saved[tplKey].set(chKey, newDef);
    }

    Mod::get()->setSavedValue(kSavedColorsKey, saved);
    (void)Mod::get()->saveData();
    g_sessionCache.erase(templateID);
    g_sessionObjects.erase(templateID);

    if (overwroteExisting) {
        Notification::create(tr("updated-template-colors"), NotificationIcon::Warning)->show();
    }
}

void captureNativeTemplateColors(
    GJSmartTemplate* smartTemplate,
    const std::unordered_set<GJSmartPrefab*>& priorPrefabs,
    LevelEditorLayer* editorLayer
) {
    std::unordered_set<int> channels;
    for (auto [_, arr] : CCDictionaryExt<std::string, CCArray*>(smartTemplate->m_prefabArrays)) {
        for (auto* prefab : CCArrayExt<GJSmartPrefab*, false>(arr)) {
            if (!prefab || priorPrefabs.contains(prefab)) {
                continue;
            }
            const auto prefabChannels = extractCustomColorChannels(prefab->m_prefabData);
            channels.insert(prefabChannels.begin(), prefabChannels.end());
        }
    }

    captureTemplateColors(smartTemplate->m_nameIndex, channels, editorLayer);
}

void clearTemplateColors(int templateID) {
    g_sessionCache.erase(templateID);
    g_sessionObjects.erase(templateID);
    const auto key = std::to_string(templateID);
    if (!Mod::get()->getSaveContainerConst()[kSavedColorsKey].contains(key)) {
        return;
    }
    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedColorsKey);
    saved.erase(key);
    Mod::get()->setSavedValue(kSavedColorsKey, saved);
    (void)Mod::get()->saveData();
}

void pruneTemplateColors(CCArray* smartTemplates) {
    if (!smartTemplates) {
        return;
    }
    const auto& current = Mod::get()->getSaveContainerConst()[kSavedColorsKey];
    if (!current.isObject()) {
        return;
    }

    std::unordered_set<std::string> validKeys;
    for (auto* tpl : CCArrayExt<GJSmartTemplate*, false>(smartTemplates)) {
        if (tpl) {
            validKeys.insert(std::to_string(tpl->m_nameIndex));
        }
    }

    std::vector<std::string> staleKeys;
    for (const auto& entry : current) {
        const auto key = entry.getKey();
        if (key && !validKeys.contains(*key)) {
            staleKeys.push_back(*key);
        }
    }
    if (staleKeys.empty()) {
        return;
    }

    auto saved = Mod::get()->getSavedValue<matjson::Value>(kSavedColorsKey);
    for (const auto& key : staleKeys) {
        saved.erase(key);
    }
    Mod::get()->setSavedValue(kSavedColorsKey, saved);
    (void)Mod::get()->saveData();
}

void clearSessionColorCache() {
    g_sessionCache.clear();
    g_sessionObjects.clear();
}

RemapPrepareResult prepareGeneratedColorRemap(
    GJSmartTemplate* smartTemplate,
    CCArray* generatedObjects
) {
    const auto required = collectObjectChannels(generatedObjects);
    if (required.empty()) {
        return {.ok = true};
    }

    ColorRemapPlan plan;
    plan.templateID = smartTemplate->m_nameIndex;

    const auto& savedPalette = Mod::get()->getSaveContainerConst()[kSavedColorsKey][std::to_string(plan.templateID)];
    if (!savedPalette.isObject()) {
        return {
            .ok = false,
            .error = tr("missing-palette-error")
        };
    }

    auto scratch = Ref(ColorAction::create());
    bool missingDef = false;
    collectCopyOrder(required, [&](int ch) {
        const auto defRes = savedPalette[std::to_string(ch)].asString();
        if (!defRes) {
            missingDef = true;
            return 0;
        }
        const auto& def = defRes.unwrap();
        plan.colorDefs[ch] = def;
        scratch->setupFromString(def);
        return scratch->m_copyID;
    });
    if (missingDef) {
        return {
            .ok = false,
            .error = tr("missing-palette-error")
        };
    }

    const auto cacheIt = g_sessionCache.find(plan.templateID);
    if (cacheIt != g_sessionCache.end()) {
        auto* editorLayer = LevelEditorLayer::get();
        auto* em = editorLayer->m_levelSettings->m_effectManager;
        std::unordered_set<GameObject*> ignoredObjects;
        const auto objectsIt = g_sessionObjects.find(plan.templateID);
        if (objectsIt != g_sessionObjects.end()) {
            for (const auto& object : objectsIt->second) {
                ignoredObjects.insert(object.data());
            }
        }
        for (auto* object : CCArrayExt<GameObject*, false>(generatedObjects)) {
            ignoredObjects.insert(object);
        }
        std::array<bool, kMaxCustomColorChannel + 1> used{};
        collectObjectColorChannels(editorLayer, used, ignoredObjects);
        std::unordered_set<int> claimed;
        std::unordered_map<int, int> candidates;
        for (const auto& [oldID, _] : plan.colorDefs) {
            const auto entryIt = cacheIt->second.find(oldID);
            if (entryIt == cacheIt->second.end() || !isCustomChannel(entryIt->second) || used[entryIt->second]) {
                continue;
            }
            if (claimed.contains(entryIt->second)) {
                continue;
            }
            claimed.insert(entryIt->second);
            candidates[oldID] = entryIt->second;
        }
        for (const auto& [oldID, newID] : candidates) {
            if (channelMatchesSavedDef(em, scratch, newID, oldID, plan, &candidates)) {
                plan.cachedMap[oldID] = newID;
            }
        }
    }

    return {.ok = true, .plan = std::move(plan)};
}

bool objectMatchesTemplateColors(
    LevelEditorLayer* editorLayer,
    const GameObject* existingObj,
    const GameObject* generatedObj,
    const ColorRemapPlan& plan
) {
    auto* em = editorLayer->m_levelSettings->m_effectManager;
    Ref<ColorAction> scratch;

    auto matchSlot = [&](const GJSpriteColor* existingColor, const GJSpriteColor* generatedColor) {
        const int eID = activeColorID(existingColor);
        const int gID = activeColorID(generatedColor);
        if (!isCustomChannel(gID)) {
            return eID == gID;
        }
        const auto it = plan.cachedMap.find(gID);
        if (it != plan.cachedMap.end() && eID == it->second) {
            return true;
        }
        if (!isCustomChannel(eID)) {
            return false;
        }
        if (!scratch) {
            scratch = ColorAction::create();
        }
        return channelMatchesSavedDef(em, scratch, eID, gID, plan, nullptr);
    };

    return matchSlot(existingObj->m_baseColor, generatedObj->m_baseColor) &&
        matchSlot(existingObj->m_detailColor, generatedObj->m_detailColor);
}

RemapPrepareResult allocateAndCommitColorRemap(
    LevelEditorLayer* editorLayer,
    CCArray* survivingObjects,
    const ColorRemapPlan& plan
) {
    if (plan.colorDefs.empty()) {
        return {.ok = true};
    }

    const auto directChannels = collectObjectChannels(survivingObjects);
    if (directChannels.empty()) {
        return {.ok = true};
    }

    auto scratch = Ref(ColorAction::create());
    const auto ordered = collectCopyOrder(directChannels, [&](int ch) {
        const auto it = plan.colorDefs.find(ch);
        if (it == plan.colorDefs.end()) {
            return 0;
        }
        scratch->setupFromString(it->second);
        return scratch->m_copyID;
    });

    std::unordered_set<GameObject*> ignoredObjects;
    for (auto* obj : CCArrayExt<GameObject*, false>(survivingObjects)) {
        ignoredObjects.insert(obj);
    }

    std::array<bool, kMaxCustomColorChannel + 1> used{};
    collectUsedColorChannels(editorLayer, used, ignoredObjects);

    std::unordered_map<int, int> finalMap;
    std::vector<int> uncachedOrder;
    for (const int oldID : ordered) {
        const auto it = plan.cachedMap.find(oldID);
        if (it != plan.cachedMap.end()) {
            finalMap[oldID] = it->second;
            used[it->second] = true;
        } else {
            uncachedOrder.push_back(oldID);
        }
    }

    int nextFree = 1;
    for (const int oldID : uncachedOrder) {
        while (nextFree <= kMaxCustomColorChannel && used[nextFree]) {
            ++nextFree;
        }
        if (nextFree > kMaxCustomColorChannel) {
            return {
                .ok = false,
                .error = tr("no-free-channels-error")
            };
        }
        finalMap[oldID] = nextFree;
        ++nextFree;
    }

    remapObjectColorIDs(survivingObjects, finalMap);

    auto& tplCache = g_sessionCache[plan.templateID];
    auto* settingsEM = editorLayer->m_levelSettings->m_effectManager;
    auto* gm = GameManager::get();

    for (const int oldID : ordered) {
        if (plan.cachedMap.contains(oldID)) {
            continue;
        }
        const int newID = finalMap.at(oldID);
        auto* ca = settingsEM->getColorAction(newID);
        ca->setupFromString(plan.colorDefs.at(oldID));
        const auto copyIt = finalMap.find(ca->m_copyID);
        if (copyIt != finalMap.end()) {
            ca->m_copyID = copyIt->second;
        }

        ccColor3B liveColor = ca->m_fromColor;
        if (ca->m_playerColor == 1) {
            liveColor = gm->colorForIdx(gm->getPlayerColor());
        } else if (ca->m_playerColor == 2) {
            liveColor = gm->colorForIdx(gm->getPlayerColor2());
        }

        auto hsv = ca->m_copyHSV;
        editorLayer->updateColor(
            liveColor,
            0.f,
            newID,
            ca->m_blending,
            ca->m_fromOpacity,
            hsv,
            ca->m_copyID,
            ca->m_copyOpacity,
            nullptr,
            0,
            0
        );
        editorLayer->m_blendingColors[newID] = ca->m_blending;
        tplCache[oldID] = newID;
    }

    editorLayer->m_effectManager->processColors();

    for (auto* obj : CCArrayExt<GameObject*, false>(survivingObjects)) {
        if (obj->m_isActivated) {
            obj->addMainSpriteToParent(false);
            obj->addColorSpriteToParent(false);
        } else {
            obj->updateBlendMode();
        }
    }

    editorLayer->updateObjectColors(survivingObjects);
    auto& knownObjects = g_sessionObjects[plan.templateID];
    for (auto* obj : CCArrayExt<GameObject*, false>(survivingObjects)) {
        knownObjects.emplace_back(obj);
    }
    return {.ok = true};
}

std::unordered_map<int, ResolvedTemplateColor> resolveSavedTemplateColors(int templateID) {
    std::unordered_map<int, ResolvedTemplateColor> resolved;
    const auto& allColors = Mod::get()->getSavedValue<matjson::Value>(kSavedColorsKey);
    const std::string key = std::to_string(templateID);
    if (!allColors.contains(key) || !allColors[key].isObject()) {
        return resolved;
    }

    auto* gm = GameManager::get();
    std::unordered_map<int, Ref<ColorAction>> actions;
    std::unordered_set<int> roots;

    for (const auto& [chKey, defVal] : allColors[key]) {
        const int ch = numFromString<int>(chKey).unwrapOr(0);
        if (!isCustomChannel(ch) || !defVal.isString()) {
            continue;
        }
        auto ca = Ref(ColorAction::create());
        ca->setupFromString(defVal.asString().unwrapOr(""));
        if (ca->m_playerColor == 1) {
            ca->m_fromColor = gm->colorForIdx(gm->getPlayerColor());
        } else if (ca->m_playerColor == 2) {
            ca->m_fromColor = gm->colorForIdx(gm->getPlayerColor2());
        }
        actions[ch] = ca;
        roots.insert(ch);
    }

    const auto ordered = collectCopyOrder(roots, [&](int ch) {
        const auto it = actions.find(ch);
        return (it != actions.end()) ? it->second->m_copyID : 0;
    });

    for (const int ch : ordered) {
        const auto actionIt = actions.find(ch);
        if (actionIt == actions.end()) {
            continue;
        }
        auto* ca = actionIt->second.data();
        ccColor3B rgb = ca->m_fromColor;
        float opacity = ca->m_fromOpacity;

        const auto parentIt = resolved.find(ca->m_copyID);
        if (parentIt != resolved.end()) {
            rgb = GameToolbox::transformColor(parentIt->second.rgb, ca->m_copyHSV);
            if (ca->m_copyOpacity) {
                opacity = parentIt->second.opacity;
            }
        } else if (ca->m_copyID >= 1000) {
            if (auto* editor = LevelEditorLayer::get()) {
                auto* em = editor->m_levelSettings->m_effectManager;
                if (ca->m_copyID < static_cast<int>(em->m_colorActionVector.size())) {
                    if (auto* specialCA = findColorAction(em, ca->m_copyID)) {
                        rgb = GameToolbox::transformColor(specialCA->m_color, ca->m_copyHSV);
                        if (ca->m_copyOpacity) {
                            opacity = specialCA->m_currentOpacity;
                        }
                    }
                }
            }
        }

        resolved[ch] = {rgb, ca->m_blending, std::clamp(opacity, 0.f, 1.f)};
    }
    return resolved;
}

}
