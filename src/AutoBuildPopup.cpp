#include "AutoBuildPopup.hpp"
#include "core/LayoutRecognizer.hpp"
#include "gd/LayoutReader.hpp"

using namespace geode::prelude;

bool AutoBuildPopup::init(LevelEditorLayer* editorLayer) {
    if (!Popup::init(255.f, 210.f)) {
        return false;
    }

    m_editorLayer = editorLayer;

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
        menu_selector(AutoBuildPopup::onDecorateLayout)
    );
    decorateBtn->setID("decorate-layout-button"_spr);

    auto* smartBlocksBtn = this->createActionButton(
        "Place Smart Blocks",
        menu_selector(AutoBuildPopup::onPlaceSmartBlocks)
    );
    smartBlocksBtn->setID("place-smart-blocks-button"_spr);

    auto* templateBaseBtn = this->createActionButton(
        "Paste Template Base",
        menu_selector(AutoBuildPopup::onPasteTemplateBase)
    );
    templateBaseBtn->setID("paste-template-base-button"_spr);

    auto* nativeBtn = this->createActionButton(
        "Open Native Auto Build",
        menu_selector(AutoBuildPopup::onOpenNativeAutoBuild)
    );
    nativeBtn->setID("open-native-auto-build-button"_spr);

    menu->addChild(decorateBtn);
    menu->addChild(smartBlocksBtn);
    menu->addChild(templateBaseBtn);
    menu->addChild(nativeBtn);
    menu->updateLayout();

    m_mainLayer->addChildAtPosition(menu, Anchor::Center, panelOffset);
    return true;
}

CCMenuItemSpriteExtra* AutoBuildPopup::createActionButton(
    char const* text,
    SEL_MenuHandler callback
) {
    auto* sprite = ButtonSprite::create(text, 195, true, "goldFont.fnt", "GJ_button_01.png", 0.f, 1.f);
    sprite->setScale(0.8f);
    return CCMenuItemSpriteExtra::create(sprite, this, callback);
}

void AutoBuildPopup::previewLayout(char const* actionName) {
    auto const read = autobuild::gd::readEditorLayout(m_editorLayer);
    if (read.isPlaytestActive) {
        Notification::create("Stop playtest first", NotificationIcon::Warning)->show();
        return;
    }

    auto const stats = autobuild::core::recognizeLayout(read.objects).stats;
    Notification::create(
        fmt::format(
            "{}: {} blocks, {} 1x1, {} 2x1 ({} skipped)",
            actionName, stats.block1x1Count, stats.slope1x1Count, stats.slope2x1Count, read.skippedObjects + stats.skippedObjects
        ),
        NotificationIcon::Info
    )->show();
}

void AutoBuildPopup::onDecorateLayout(CCObject*) {
    this->previewLayout("Decorate Layout");
}

void AutoBuildPopup::onPlaceSmartBlocks(CCObject*) {
    this->previewLayout("Place Smart Blocks");
}

void AutoBuildPopup::onPasteTemplateBase(CCObject*) {
    Notification::create("Paste Template Base", NotificationIcon::Info)->show();
}

void AutoBuildPopup::onOpenNativeAutoBuild(CCObject*) {
    if (auto* layer = SetupSmartBlockLayer::create(nullptr, CCArray::create())) {
        layer->show();
    }
}

AutoBuildPopup* AutoBuildPopup::create(LevelEditorLayer* editorLayer) {
    auto* ret = new AutoBuildPopup();
    if (ret->init(editorLayer)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}
