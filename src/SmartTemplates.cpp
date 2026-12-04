#include "editor/ExtendedDecoration.hpp"

#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/SetupSmartTemplateLayer.hpp>
#include <Geode/utils/cocos.hpp>

using namespace geode::prelude;

class $modify(AutoBuildMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }
        // glm loads before the mod
        static bool pruned = false;
        if (!pruned) {
            pruned = true;
            autobuild::pruneExtendedTemplates(GameLevelManager::get()->m_smartTemplates);
        }
        return true;
    }
};

class $modify(AutoBuildSmartTemplateLayer, SetupSmartTemplateLayer) {
    void FLAlert_Clicked(FLAlertLayer* layer, bool btn2) {
        // tag 5 = delete confirmation
        Ref<GJSmartTemplate> target = layer && layer->getTag() == 5 && btn2 ? m_smartTemplate : nullptr;
        SetupSmartTemplateLayer::FLAlert_Clicked(layer, btn2);

        if (target) {
            auto* templates = GameLevelManager::get()->m_smartTemplates;
            if (!templates || !templates->containsObject(target)) {
                autobuild::clearExtendedTemplates(target->m_nameIndex);
            }
        }
    }
};
