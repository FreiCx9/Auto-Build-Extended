#include "AutoBuildPopup.hpp"

using namespace geode::prelude;

bool AutoBuildPopup::init() {
    if (!Popup::init(255.f, 210.f)) {
        return false;
    }

    this->setID("main-popup"_spr);
    this->setTitle("Auto Build Extended");

    CCSize const panelSize{215.f, 152.f};
    CCPoint const panelOffset{0.f, -15.f};

    auto* panel = CCScale9Sprite::create("square02b_001.png");
    panel->setID("actions-bg"_spr);
    panel->setContentSize(panelSize);
    panel->setColor({0, 0, 0});
    panel->setOpacity(75);
    m_mainLayer->addChildAtPosition(panel, Anchor::Center, panelOffset);

    auto* menu = CCMenu::create();
    menu->setID("actions-menu"_spr);
    menu->setContentSize(panelSize);
    menu->setLayout(
        SimpleColumnLayout::create()
            ->setGap(7.f)
            ->setMainAxisAlignment(MainAxisAlignment::Center)
            ->setMainAxisDirection(AxisDirection::TopToBottom)
    );

    auto* decorateBtn = this->createActionButton(
        "Decorate Layout",
        "GJ_button_01.png",
        menu_selector(AutoBuildPopup::onDecorateLayout)
    );
    decorateBtn->setID("decorate-layout-button"_spr);

    auto* smartBlocksBtn = this->createActionButton(
        "Place Smart Blocks",
        "GJ_button_01.png",
        menu_selector(AutoBuildPopup::onPlaceSmartBlocks)
    );
    smartBlocksBtn->setID("place-smart-blocks-button"_spr);

    auto* templateBaseBtn = this->createActionButton(
        "Paste Template Base",
        "GJ_button_01.png",
        menu_selector(AutoBuildPopup::onPasteTemplateBase)
    );
    templateBaseBtn->setID("paste-template-base-button"_spr);

    auto* openNativeABtn = this->createActionButton(
        "Open Native Auto Build",
        "GJ_button_01.png",
        menu_selector(AutoBuildPopup::onOpenNativeAutoBuild)
    );
    openNativeABtn->setID("open-native-auto-build-button"_spr);

    menu->addChild(decorateBtn);
    menu->addChild(smartBlocksBtn);
    menu->addChild(templateBaseBtn);
    menu->addChild(openNativeABtn);
    menu->updateLayout();

    m_mainLayer->addChildAtPosition(menu, Anchor::Center, panelOffset);
    return true;
}

CCMenuItemSpriteExtra* AutoBuildPopup::createActionButton(
    char const* text,
    char const* background,
    SEL_MenuHandler callback
) {
    auto* sprite = ButtonSprite::create(text, 195, true, "goldFont.fnt", background, 0.f, 1.f);
    sprite->setScale(0.8f);
    return CCMenuItemSpriteExtra::create(sprite, this, callback);
}

void AutoBuildPopup::onDecorateLayout(CCObject*) {
    Notification::create("Decorate Layout", NotificationIcon::Info)->show();
}

void AutoBuildPopup::onPlaceSmartBlocks(CCObject*) {
    Notification::create("Place Smart Blocks", NotificationIcon::Info)->show();
}

void AutoBuildPopup::onPasteTemplateBase(CCObject*) {
    Notification::create("Paste Template Base", NotificationIcon::Info)->show();
}

void AutoBuildPopup::onOpenNativeAutoBuild(CCObject*) {
    Notification::create("Open Native Auto Build", NotificationIcon::Info)->show();
}

AutoBuildPopup* AutoBuildPopup::create() {
    auto* ret = new AutoBuildPopup();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}
