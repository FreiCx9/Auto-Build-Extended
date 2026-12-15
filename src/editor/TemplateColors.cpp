#include "editor/TemplateColors.hpp"

#include <Geode/binding/ColorAction.hpp>
#include <Geode/binding/GameToolbox.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GJSmartPrefab.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/general.hpp>
#include <Geode/utils/string.hpp>
#include <fmt/format.h>
#include <matjson.hpp>

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr int kMaxCustomColorChannel = 999;
constexpr std::string_view kSavedColorsKey = "template-colors";
constexpr std::string_view kDefaultColorDef = "1_255_2_255_3_255_7_1_15_1_8_1";

bool isCustomChannel(int id) {
    return id >= 1 && id <= kMaxCustomColorChannel;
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

    if (overwroteExisting) {
        Notification::create("Updated existing template color definition(s)", NotificationIcon::Warning)->show();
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

}
