#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/SetupSmartBlockLayer.hpp>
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
            if (templates && !templates->containsObject(target)) {
                autobuild::clearExtendedTemplates(target->m_nameIndex);
            }
        }
    }
};

class $modify(AutoBuildSmartBlockLayer, SetupSmartBlockLayer) {
    void onCreateTemplate(CCObject* sender) {
        auto* editorUI = EditorUI::get();
        if (!LevelEditorLayer::get() || !editorUI) {
            SetupSmartBlockLayer::onCreateTemplate(sender);
            return;
        }

        auto selected = Ref(editorUI->getSelectedObjects());
        if (autobuild::recognizeExtendedTargets(selected).empty()) {
            SetupSmartBlockLayer::onCreateTemplate(sender);
            return;
        }

        bool hasNativeSmart = false;
        for (auto* obj : CCArrayExt<GameObject*, false>(selected)) {
            if (obj->m_classType == GameObjectClassType::Smart) {
                hasNativeSmart = true;
                break;
            }
        }

        if (!hasNativeSmart) {
            if (!GameLevelManager::get()->m_smartTemplate) {
                SetupSmartBlockLayer::onCreateTemplate(sender);
                return;
            }
            if (autobuild::captureExtendedDecoration(selected)) {
                this->onClose(nullptr);
            }
            return;
        }

        SetupSmartBlockLayer::onCreateTemplate(sender);
        if (GameLevelManager::get()->m_smartTemplate) {
            autobuild::captureExtendedDecoration(selected, true);
        }
    }

    void onPasteTemplate(CCObject* sender) {
        if (!LevelEditorLayer::get() || !EditorUI::get()) {
            SetupSmartBlockLayer::onPasteTemplate(sender);
            return;
        }
        if (autobuild::pasteActiveTemplate()) {
            this->onClose(nullptr);
        }
    }
};
