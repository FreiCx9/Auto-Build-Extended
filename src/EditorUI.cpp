#include "editor/SmartBlocks.hpp"
#include "editor/TemplateColors.hpp"
#include "ui/AutoBuildPopup.hpp"
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(AutoBuildEditorUI, EditorUI) {
    struct Fields {
        ~Fields() {
            autobuild::clearSessionColorCache();
        }
    };

    void expandCurrentSelection(CCArray* seed, bool ignoreFilter) {
        if (!seed || seed->count() == 0 || !m_editorLayer) {
            return;
        }
        auto expanded = autobuild::expandConnectedStructures(seed, m_editorLayer->m_objects);
        if (expanded->count() <= seed->count()) {
            return;
        }
        autobuild::setSuppressStructureExpand(true);
        this->selectObjects(expanded, ignoreFilter);
        this->updateSelectionUI();
        autobuild::setSuppressStructureExpand(false);
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }
        autobuild::clearSessionColorCache();
        (void)m_fields.self();

        auto* menu = this->getChildByID("editor-buttons-menu");
        if (!menu) {
            return true;
        }

        auto* sprite = EditorButtonSprite::createWithSpriteFrameName(
            "GJ_hammerIcon_001.png",
            1.f,
            EditorBaseColor::Cyan
        );

        auto* button = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(AutoBuildEditorUI::onAutoBuildExtended)
        );
        button->setID("open-popup-button"_spr);

        menu->addChild(button);
        menu->updateLayout();
        this->m_uiItems->addObject(button);
        return true;
    }

    void selectObject(GameObject* object, bool ignoreFilter) {
        EditorUI::selectObject(object, ignoreFilter);
        if (autobuild::isStructureExpandSuppressed() ||
            !Mod::get()->getSavedValue<bool>("select-structures", false) ||
            !m_editorLayer || m_editorLayer->m_playbackMode != PlaybackMode::Not ||
            !object || !object->m_isSelected) {
            return;
        }
        auto seed = Ref(CCArray::createWithObject(object));
        this->expandCurrentSelection(seed, ignoreFilter);
    }

    void selectObjects(CCArray* objects, bool ignoreFilter) {
        EditorUI::selectObjects(objects, ignoreFilter);
        if (autobuild::isStructureExpandSuppressed() ||
            !Mod::get()->getSavedValue<bool>("select-structures", false) ||
            !m_editorLayer || m_editorLayer->m_playbackMode != PlaybackMode::Not ||
            !objects || objects->count() == 0) {
            return;
        }
        this->expandCurrentSelection(objects, ignoreFilter);
    }

    void onAutoBuildExtended(CCObject*) {
        if (auto* popup = AutoBuildPopup::create()) {
            popup->show();
        }
    }
};
