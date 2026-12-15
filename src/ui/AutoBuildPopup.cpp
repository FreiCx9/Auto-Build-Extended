#include "ui/AutoBuildPopup.hpp"
#include "editor/LayoutDecorator.hpp"
#include "editor/SmartBlocks.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/SetupSmartBlockLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/cocos.hpp>

using namespace geode::prelude;
using namespace autobuild;

bool AutoBuildPopup::init() {
    if (!Popup::init(255.f, 232.f)) {
        return false;
    }

    this->setID("main-popup"_spr);
    this->setTitle("Auto Build Extended");

    const CCSize panelSize{215.f, 152.f};
    const CCPoint panelOffset{0.f, -3.f};

    auto* panel = NineSlice::create("square02b_001.png");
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
    );

    this->addActionButton(menu, "Decorate Layout", "decorate-layout-button"_spr, menu_selector(AutoBuildPopup::onDecorateLayout));
    this->addActionButton(menu, "Place Smart Blocks", "place-smart-blocks-button"_spr, menu_selector(AutoBuildPopup::onPlaceSmartBlocks));
    this->addActionButton(menu, "Paste Template Base", "paste-template-base-button"_spr, menu_selector(AutoBuildPopup::onPasteTemplateBase));
    this->addActionButton(menu, "Open Native Auto Build", "open-native-auto-build-button"_spr, menu_selector(AutoBuildPopup::onOpenNativeAutoBuild));

    menu->updateLayout();
    m_mainLayer->addChildAtPosition(menu, Anchor::Center, panelOffset);

    auto* toggleMenu = CCMenu::create();
    toggleMenu->setID("remap-colors-menu"_spr);
    toggleMenu->setContentSize({panelSize.width, 24.f});
    toggleMenu->setLayout(
        SimpleRowLayout::create()
            ->setGap(8.f)
    );

    auto* remapToggle = CCMenuItemToggler::createWithStandardSprites(
        this,
        menu_selector(AutoBuildPopup::onToggleRemapColors),
        0.65f
    );
    remapToggle->setID("remap-colors-toggle"_spr);
    remapToggle->toggle(Mod::get()->getSavedValue<bool>("remap-colors", false));

    auto* remapLabel = CCLabelBMFont::create("Remap Colors", "bigFont.fnt");
    remapLabel->setID("remap-colors-label"_spr);
    remapLabel->setScale(0.36f);

    toggleMenu->addChild(remapToggle);
    toggleMenu->addChild(remapLabel);
    toggleMenu->updateLayout();
    m_mainLayer->addChildAtPosition(toggleMenu, Anchor::Center, {0.f, -96.f});

    if (auto* settingsSprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png")) {
        settingsSprite->setScale(0.55f);
        auto* settingsButton = CCMenuItemSpriteExtra::create(settingsSprite, this, menu_selector(AutoBuildPopup::onOpenSettings));
        settingsButton->setID("settings-button"_spr);
        m_buttonMenu->addChildAtPosition(settingsButton, Anchor::BottomRight, {-4.f, 4.f});
    }
    return true;
}

void AutoBuildPopup::addActionButton(
    CCMenu* menu,
    const char* text,
    const char* id,
    SEL_MenuHandler callback
) {
    auto* sprite = ButtonSprite::create(text, 195, true, "goldFont.fnt", "GJ_button_01.png", 0.f, 1.f);
    sprite->setScale(0.8f);
    auto* button = CCMenuItemSpriteExtra::create(sprite, this, callback);
    button->setID(id);
    menu->addChild(button);
}

void AutoBuildPopup::onDecorateLayout(CCObject*) {
    const bool remapColors = Mod::get()->getSavedValue<bool>("remap-colors", false);
    const auto result = decorateEditorLayout(false, remapColors);
    if (result.decorated) {
        this->onClose(nullptr);
        return;
    }
    if (result.confirmCount == 0) {
        return;
    }

    Ref<AutoBuildPopup> self = this;
    Ref<LevelEditorLayer> expectedEditor = LevelEditorLayer::get();

    createQuickPopup(
        "Warning!",
        fmt::format(
            "Estimated decoration size: {} objects/targets.\n\n"
            "Decorating too many objects or using complex templates may freeze or crash the game.\n\n"
            "Save your level before continuing.\n\n"
            "Proceed at your own risk.",
            result.confirmCount
        ),
        "Cancel",
        "Continue",
        400.f,
        [self, expectedEditor, remapColors](FLAlertLayer*, bool btn2) {
            if (!btn2 || !self->getParent() || LevelEditorLayer::get() != expectedEditor.data()) {
                return;
            }
            if (decorateEditorLayout(true, remapColors).decorated) {
                self->onClose(nullptr);
            }
        },
        true,
        true
    );
}

void AutoBuildPopup::onToggleRemapColors(CCObject* sender) {
    const bool enabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    Mod::get()->setSavedValue("remap-colors", enabled);
    (void)Mod::get()->saveData();
}

void AutoBuildPopup::onPlaceSmartBlocks(CCObject*) {
    if (placeSmartBlocks()) {
        this->onClose(nullptr);
    }
}

void AutoBuildPopup::onPasteTemplateBase(CCObject*) {
    if (pasteTemplateBase()) {
        this->onClose(nullptr);
    }
}

void AutoBuildPopup::onOpenNativeAutoBuild(CCObject*) {
    auto selected = Ref(EditorUI::get()->getSelectedObjects());
    auto* smartObjects = CCArray::create();
    for (auto* obj : CCArrayExt<GameObject*, false>(selected)) {
        if (obj->m_classType == GameObjectClassType::Smart) {
            smartObjects->addObject(obj);
        }
    }

    // only pass smart objects
    SetupSmartBlockLayer* layer = nullptr;
    if (smartObjects->count() == 1) {
        layer = SetupSmartBlockLayer::create(
            static_cast<SmartGameObject*>(smartObjects->objectAtIndex(0)),
            nullptr
        );
    } else {
        layer = SetupSmartBlockLayer::create(nullptr, smartObjects);
    }

    if (layer) {
        layer->show();
    }
}

void AutoBuildPopup::onOpenSettings(CCObject*) {
    geode::openSettingsPopup(Mod::get());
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
