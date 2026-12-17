#include "editor/TemplateColors.hpp"
#include "ui/AutoBuildPopup.hpp"
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(AutoBuildEditorUI, EditorUI) {
    struct Fields {
        ~Fields() {
            autobuild::clearSessionColorCache();
        }
    };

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

    void onAutoBuildExtended(CCObject*) {
        if (auto* popup = AutoBuildPopup::create()) {
            popup->show();
        }
    }
};
