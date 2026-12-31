#include "ui/AutoBuildPopup.hpp"
#include "editor/LayoutDecorator.hpp"
#include "editor/SmartBlocks.hpp"
#include "utils/Lang.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SetupSmartBlockLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/general.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <functional>

using namespace geode::prelude;
using namespace autobuild;

namespace {
constexpr CCSize kPanelSize{356.f, 182.f};
constexpr CCPoint kPanelOffset{0.f, -14.f};

class FlipGroupPopup final : public geode::Popup {
protected:
    TextInput* m_input = nullptr;
    std::function<void(int)> m_onConfirm;

    bool init(int currentGroup, std::function<void(int)> onConfirm) {
        if (!Popup::init(240.f, 145.f)) {
            return false;
        }
        m_onConfirm = std::move(onConfirm);
        this->setTitle(tr("flip-group-title"));

        auto* hint = CCLabelBMFont::create(tr("flip-group-hint").c_str(), "chatFont.fnt");
        hint->setScale(0.62f);
        m_mainLayer->addChildAtPosition(hint, Anchor::Center, {0.f, 24.f});

        m_input = TextInput::create(140.f, "0");
        m_input->setMaxCharCount(4);
        m_input->setCommonFilter(CommonFilter::Uint);
        if (currentGroup > 0) {
            m_input->setString(std::to_string(currentGroup));
        }
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, -2.f});

        auto* menu = CCMenu::create();
        menu->setContentSize({190.f, 32.f});
        menu->setLayout(SimpleRowLayout::create()->setGap(12.f));

        auto* clearSprite = ButtonSprite::create(tr("clear").c_str(), 76, true, "goldFont.fnt", "GJ_button_06.png", 0.f, 1.f);
        clearSprite->setScale(0.7f);
        menu->addChild(CCMenuItemSpriteExtra::create(clearSprite, this, menu_selector(FlipGroupPopup::onClear)));

        auto* saveSprite = ButtonSprite::create(tr("save").c_str(), 76, true, "goldFont.fnt", "GJ_button_01.png", 0.f, 1.f);
        saveSprite->setScale(0.7f);
        menu->addChild(CCMenuItemSpriteExtra::create(saveSprite, this, menu_selector(FlipGroupPopup::onSave)));

        menu->updateLayout();
        m_mainLayer->addChildAtPosition(menu, Anchor::Bottom, {0.f, 22.f});
        return true;
    }

    void finish(int group) {
        auto cb = std::move(m_onConfirm);
        this->onClose(nullptr);
        if (cb) {
            cb(group);
        }
    }

    void onClear(CCObject*) {
        this->finish(0);
    }

    void onSave(CCObject*) {
        const std::string text = m_input->getString();
        int group = 0;
        if (!text.empty()) {
            group = std::clamp(geode::utils::numFromString<int>(text).unwrapOr(0), 0, 9999);
        }
        this->finish(group);
    }

public:
    static FlipGroupPopup* create(int currentGroup, std::function<void(int)> onConfirm) {
        auto* ret = new FlipGroupPopup();
        if (ret->init(currentGroup, std::move(onConfirm))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};
}

bool AutoBuildPopup::init() {
    if (!Popup::init(396.f, 272.f)) {
        return false;
    }

    this->setID("main-popup"_spr);
    this->setTitle(tr("popup-title"));

    auto* panel = NineSlice::create("square02b_001.png");
    panel->setID("actions-bg"_spr);
    panel->setContentSize(kPanelSize);
    panel->setColor({0, 0, 0});
    panel->setOpacity(75);
    m_mainLayer->addChildAtPosition(panel, Anchor::Center, kPanelOffset);

    this->rebuildPopupContent();

    if (auto* infoSprite = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png")) {
        infoSprite->setScale(0.7f);
        auto* infoButton = CCMenuItemSpriteExtra::create(infoSprite, this, menu_selector(AutoBuildPopup::onOpenInfo));
        infoButton->setID("info-button"_spr);
        m_buttonMenu->addChildAtPosition(infoButton, Anchor::TopRight, {-6.f, -6.f});
    }

    if (auto* settingsSprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png")) {
        settingsSprite->setScale(0.55f);
        auto* settingsButton = CCMenuItemSpriteExtra::create(settingsSprite, this, menu_selector(AutoBuildPopup::onOpenSettings));
        settingsButton->setID("settings-button"_spr);
        m_buttonMenu->addChildAtPosition(settingsButton, Anchor::BottomRight, {-4.f, 4.f});
    }

    WeakRef<AutoBuildPopup> self = this;
    m_langListener = SettingChangedEventV3(Mod::get(), "language").listen([self](std::shared_ptr<SettingV3>) {
        if (auto popup = self.lock(); popup && popup->getParent()) {
            popup->rebuildPopupContent();
        }
    });

    return true;
}

void AutoBuildPopup::rebuildPopupContent() {
    const bool showBuild = m_showingBuild;

    if (m_title) {
        m_title->setString(tr("popup-title").c_str());
    }

    if (auto* oldTabs = m_mainLayer->getChildByID("tabs-menu"_spr)) {
        oldTabs->removeFromParent();
    }
    if (m_buildTab) {
        m_buildTab->removeFromParent();
    }
    if (m_templatesTab) {
        m_templatesTab->removeFromParent();
    }

    m_prevDesignBtn = nullptr;
    m_nextDesignBtn = nullptr;
    m_flipGroupBg = nullptr;
    m_flipGroupLabel = nullptr;

    auto* tabMenu = CCMenu::create();
    tabMenu->setID("tabs-menu"_spr);
    tabMenu->setContentSize({240.f, 28.f});
    tabMenu->setLayout(
        SimpleRowLayout::create()
            ->setGap(12.f)
    );

    m_buildTabBg = NineSlice::create("GJ_button_01.png");
    m_buildTabBg->setContentSize({108.f, 24.f});
    auto* buildLabel = CCLabelBMFont::create(tr("tab-build").c_str(), "goldFont.fnt");
    buildLabel->setScale(0.5f);
    m_buildTabBg->addChildAtPosition(buildLabel, Anchor::Center, {0.f, 1.f});
    auto* buildBtn = CCMenuItemSpriteExtra::create(m_buildTabBg, this, menu_selector(AutoBuildPopup::onSelectBuildTab));
    buildBtn->setID("build-tab-button"_spr);

    m_templatesTabBg = NineSlice::create("GJ_button_01.png");
    m_templatesTabBg->setContentSize({108.f, 24.f});
    auto* templatesLabel = CCLabelBMFont::create(tr("tab-templates").c_str(), "goldFont.fnt");
    templatesLabel->setScale(0.5f);
    m_templatesTabBg->addChildAtPosition(templatesLabel, Anchor::Center, {0.f, 1.f});
    auto* templatesBtn = CCMenuItemSpriteExtra::create(m_templatesTabBg, this, menu_selector(AutoBuildPopup::onSelectTemplatesTab));
    templatesBtn->setID("templates-tab-button"_spr);

    tabMenu->addChild(buildBtn);
    tabMenu->addChild(templatesBtn);
    tabMenu->updateLayout();
    m_mainLayer->addChildAtPosition(tabMenu, Anchor::Top, {0.f, -45.f});

    m_buildTab = CCNode::create();
    m_buildTab->setID("build-tab"_spr);
    m_buildTab->setContentSize(kPanelSize);
    m_buildTab->setAnchorPoint({0.5f, 0.5f});
    m_mainLayer->addChildAtPosition(m_buildTab, Anchor::Center, kPanelOffset);

    m_templatesTab = CCNode::create();
    m_templatesTab->setID("templates-tab"_spr);
    m_templatesTab->setContentSize(kPanelSize);
    m_templatesTab->setAnchorPoint({0.5f, 0.5f});
    m_mainLayer->addChildAtPosition(m_templatesTab, Anchor::Center, kPanelOffset);

    this->buildMainTab(kPanelSize);
    this->buildTemplatesTab(kPanelSize);
    this->refreshTemplatesList();
    this->refreshActiveTemplate();
    this->switchTab(showBuild);
}

void AutoBuildPopup::buildMainTab(const CCSize& panelSize) {
    const float cardWidth = panelSize.width - 20.f;

    auto* tplCard = NineSlice::create("square02b_001.png");
    tplCard->setID("active-template-card"_spr);
    tplCard->setContentSize({cardWidth, 34.f});
    tplCard->setColor({95, 52, 22});
    tplCard->setOpacity(175);
    m_buildTab->addChildAtPosition(tplCard, Anchor::Top, {0.f, -22.f});

    m_interiorIndicatorLabel = CCLabelBMFont::create("", "bigFont.fnt");
    m_interiorIndicatorLabel->setID("interior-indicator-label"_spr);
    m_interiorIndicatorLabel->setColor({145, 225, 255});
    m_interiorIndicatorLabel->setVisible(false);
    m_buildTab->addChildAtPosition(m_interiorIndicatorLabel, Anchor::Top, {0.f, -44.f});

    auto* activeTemplateMenu = CCMenu::create();
    activeTemplateMenu->setID("active-template-menu"_spr);
    activeTemplateMenu->setContentSize({cardWidth - 16.f, 26.f});
    activeTemplateMenu->setLayout(
        SimpleRowLayout::create()
            ->setGap(10.f)
    );

    auto* prefixLabel = CCLabelBMFont::create(tr("active-template").c_str(), "goldFont.fnt");
    prefixLabel->setScale(0.45f);
    activeTemplateMenu->addChild(prefixLabel);

    auto* pillBg = NineSlice::create("square02b_001.png");
    pillBg->setContentSize({180.f, 24.f});
    pillBg->setColor({55, 28, 12});
    pillBg->setOpacity(200);

    m_activeTemplateLabel = CCLabelBMFont::create(tr("none").c_str(), "bigFont.fnt");
    m_activeTemplateLabel->setScale(0.4f);
    m_activeTemplateLabel->setColor({120, 255, 160});
    pillBg->addChildAtPosition(m_activeTemplateLabel, Anchor::Center, {-7.f, 0.f});

    if (auto* arrow = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png")) {
        arrow->setScaleX(-0.36f);
        arrow->setScaleY(0.36f);
        pillBg->addChildAtPosition(arrow, Anchor::Right, {-10.f, 0.f});
    }

    auto* activeTemplateBtn = CCMenuItemSpriteExtra::create(
        pillBg,
        this,
        menu_selector(AutoBuildPopup::onSelectTemplatesTab)
    );
    activeTemplateBtn->setID("active-template-button"_spr);
    activeTemplateMenu->addChild(activeTemplateBtn);
    activeTemplateMenu->updateLayout();
    tplCard->addChildAtPosition(activeTemplateMenu, Anchor::Center, {0.f, 0.f});

    auto* heroCard = NineSlice::create("square02b_001.png");
    heroCard->setID("hero-card"_spr);
    heroCard->setContentSize({cardWidth, 48.f});
    heroCard->setColor({18, 52, 34});
    heroCard->setOpacity(125);
    m_buildTab->addChildAtPosition(heroCard, Anchor::Center, {0.f, 17.f});

    auto* primaryRow = CCMenu::create();
    primaryRow->setID("primary-action-menu"_spr);
    primaryRow->setContentSize({cardWidth - 16.f, 40.f});
    primaryRow->setLayout(
        SimpleRowLayout::create()
            ->setGap(8.f)
    );

    primaryRow->addChild(this->makeIconButton(
        "icon-decorate.png"_spr,
        tr("decorate-layout").c_str(),
        {142.f, 33.f},
        "GJ_button_01.png",
        "decorate-layout-button"_spr,
        menu_selector(AutoBuildPopup::onDecorateLayout),
        0.46f
    ));

    auto* togglesCol = CCNode::create();
    togglesCol->setID("decorate-toggles-col"_spr);
    togglesCol->setContentSize({170.f, 38.f});
    togglesCol->setLayout(SimpleColumnLayout::create()->setGap(6.f));

    auto* remapRow = CCMenu::create();
    remapRow->setContentSize({170.f, 16.f});

    auto* remapToggle = CCMenuItemToggler::createWithStandardSprites(
        this,
        menu_selector(AutoBuildPopup::onToggleRemapColors),
        0.44f
    );
    remapToggle->setID("remap-colors-toggle"_spr);
    remapToggle->toggle(Mod::get()->getSavedValue<bool>("remap-colors", false));
    remapRow->addChildAtPosition(remapToggle, Anchor::Left, {8.f, 0.f});

    /*
    if (auto* paintIcon = CCSprite::createWithSpriteFrameName("icon-remap.png"_spr)) {
        paintIcon->setScale(15.f / std::max(1.f, paintIcon->getContentSize().height));
        remapRow->addChild(paintIcon);
    }
    */

    auto* remapLabel = CCLabelBMFont::create(tr("remap-colors").c_str(), "bigFont.fnt");
    remapLabel->setID("remap-colors-label"_spr);
    remapLabel->limitLabelWidth(145.f, 0.24f, 0.18f);
    remapLabel->setAnchorPoint({0.f, 0.5f});
    remapRow->addChildAtPosition(remapLabel, Anchor::Left, {20.f, 0.f});

    auto* extraRow = CCMenu::create();
    extraRow->setContentSize({170.f, 16.f});

    auto* flipToggle = CCMenuItemToggler::createWithStandardSprites(
        this,
        menu_selector(AutoBuildPopup::onToggleFlipY),
        0.44f
    );
    flipToggle->setID("flip-y-toggle"_spr);
    flipToggle->toggle(Mod::get()->getSavedValue<bool>("flip-y", false));
    extraRow->addChildAtPosition(flipToggle, Anchor::Left, {8.f, 0.f});

    auto* flipLabel = CCLabelBMFont::create(tr("flip-y").c_str(), "bigFont.fnt");
    flipLabel->setID("flip-y-label"_spr);
    flipLabel->limitLabelWidth(46.f, 0.24f, 0.18f);
    flipLabel->setAnchorPoint({0.f, 0.5f});
    extraRow->addChildAtPosition(flipLabel, Anchor::Left, {20.f, 0.f});

    m_flipGroupLabel = CCLabelBMFont::create("+", "bigFont.fnt");
    m_flipGroupBg = CircleButtonSprite::create(m_flipGroupLabel, CircleBaseColor::Green, CircleBaseSize::Tiny);
    m_flipGroupBg->setScale(15.f / std::max(1.f, m_flipGroupBg->getContentSize().height));
    auto* flipGroupBtn = CCMenuItemSpriteExtra::create(
        m_flipGroupBg,
        this,
        menu_selector(AutoBuildPopup::onEditFlipGroup)
    );
    flipGroupBtn->setID("flip-y-group-button"_spr);
    const float plusX = 20.f + flipLabel->getScaledContentSize().width + 11.f;
    extraRow->addChildAtPosition(flipGroupBtn, Anchor::Left, {plusX, 0.f});

    const float structX = std::max(86.f, plusX + 18.f);
    auto* structToggle = CCMenuItemToggler::createWithStandardSprites(
        this,
        menu_selector(AutoBuildPopup::onToggleSelectStructures),
        0.44f
    );
    structToggle->setID("select-structures-toggle"_spr);
    structToggle->toggle(Mod::get()->getSavedValue<bool>("select-structures", false));
    extraRow->addChildAtPosition(structToggle, Anchor::Left, {structX, 0.f});

    auto* structLabel = CCLabelBMFont::create(tr("select-structures").c_str(), "bigFont.fnt");
    structLabel->setID("select-structures-label"_spr);
    structLabel->limitLabelWidth(170.f - (structX + 12.f), 0.24f, 0.18f);
    structLabel->setAnchorPoint({0.f, 0.5f});
    extraRow->addChildAtPosition(structLabel, Anchor::Left, {structX + 12.f, 0.f});

    togglesCol->addChild(remapRow);
    togglesCol->addChild(extraRow);
    togglesCol->updateLayout();

    primaryRow->addChild(togglesCol);
    primaryRow->updateLayout();
    heroCard->addChildAtPosition(primaryRow, Anchor::Center, {0.f, 0.f});

    auto* row1 = CCMenu::create();
    row1->setID("tools-menu"_spr);
    row1->setContentSize({cardWidth, 32.f});
    row1->setLayout(SimpleRowLayout::create()->setGap(10.f));

    row1->addChild(this->makeIconButton(
        "icon-smart-blocks.png"_spr,
        tr("place-smart-blocks").c_str(),
        {163.f, 30.f},
        "GJ_button_01.png",
        "place-smart-blocks-button"_spr,
        menu_selector(AutoBuildPopup::onPlaceSmartBlocks),
        0.44f
    ));
    row1->addChild(this->makeIconButton(
        "icon-template-base.png"_spr,
        tr("paste-template-base").c_str(),
        {163.f, 30.f},
        "GJ_button_01.png",
        "paste-template-base-button"_spr,
        menu_selector(AutoBuildPopup::onPasteTemplateBase),
        0.44f
    ));
    row1->updateLayout();
    m_buildTab->addChildAtPosition(row1, Anchor::Bottom, {0.f, 52.f});

    auto* row2 = CCMenu::create();
    row2->setID("bottom-actions-menu"_spr);
    row2->setContentSize({cardWidth, 32.f});
    row2->setLayout(SimpleRowLayout::create()->setGap(10.f));

    row2->addChild(this->makeIconButton(
        "icon-save.png"_spr,
        tr("save-designs").c_str(),
        {163.f, 30.f},
        "GJ_button_01.png",
        "save-selected-designs-button"_spr,
        menu_selector(AutoBuildPopup::onSaveSelectedDesigns),
        0.44f
    ));
    row2->addChild(this->makeIconButton(
        "icon-native-autobuild.png"_spr,
        tr("native-auto-build").c_str(),
        {163.f, 30.f},
        "GJ_button_04.png",
        "open-native-auto-build-button"_spr,
        menu_selector(AutoBuildPopup::onOpenNativeAutoBuild),
        0.44f
    ));
    row2->updateLayout();
    m_buildTab->addChildAtPosition(row2, Anchor::Bottom, {0.f, 18.f});

    this->refreshFlipGroupButton();
}

void AutoBuildPopup::switchTab(bool showBuild) {
    m_showingBuild = showBuild;
    m_buildTab->setVisible(showBuild);
    m_templatesTab->setVisible(!showBuild);
    m_templatesScroll->setTouchEnabled(!showBuild);
    m_templatesScrollbar->setVisible(!showBuild);
    m_templatesScrollbar->setTouchEnabled(!showBuild);
    m_buildTabBg->setColor(showBuild ? ccColor3B{255, 255, 255} : ccColor3B{135, 145, 165});
    m_buildTabBg->setOpacity(showBuild ? 255 : 190);
    m_templatesTabBg->setColor(showBuild ? ccColor3B{135, 145, 165} : ccColor3B{255, 255, 255});
    m_templatesTabBg->setOpacity(showBuild ? 190 : 255);
    if (!showBuild && m_previewDirty) {
        this->refreshPreview();
    }
}

CCMenuItemSpriteExtra* AutoBuildPopup::makeIconButton(
    const char* iconFrame,
    const char* text,
    const CCSize& size,
    const char* bgSprite,
    const char* id,
    SEL_MenuHandler callback,
    float maxFontScale
) {
    auto* bg = NineSlice::create(bgSprite);
    bg->setContentSize(size);

    auto* row = CCNode::create();
    row->ignoreAnchorPointForPosition(false);
    row->setAnchorPoint({0.5f, 0.5f});
    row->setContentSize({size.width - 14.f, size.height});
    row->setLayout(SimpleRowLayout::create()->setGap(6.f));

    if (auto* icon = CCSprite::createWithSpriteFrameName(iconFrame)) {
        icon->setScale(21.f / std::max(1.f, icon->getContentSize().height));
        row->addChild(icon);
    }

    auto* label = CCLabelBMFont::create(text, "goldFont.fnt");
    label->limitLabelWidth(size.width - 44.f, maxFontScale, 0.24f);
    row->addChild(label);

    row->updateLayout();
    bg->addChildAtPosition(row, Anchor::Center, {0.f, 1.f});
    auto* button = CCMenuItemSpriteExtra::create(bg, this, callback);
    button->setID(id);
    return button;
}

void AutoBuildPopup::onSelectBuildTab(CCObject*) {
    if (m_showingBuild) {
        return;
    }
    this->switchTab(true);
}

void AutoBuildPopup::onSelectTemplatesTab(CCObject*) {
    if (!m_showingBuild) {
        return;
    }
    this->switchTab(false);
}

void AutoBuildPopup::onDecorateLayout(CCObject*) {
    const bool remapColors = Mod::get()->getSavedValue<bool>("remap-colors", false);
    const bool flipY = Mod::get()->getSavedValue<bool>("flip-y", false);
    const int flipYGroup = Mod::get()->getSavedValue<int>("flip-y-group", 0);
    const auto result = decorateEditorLayout(false, remapColors, flipY, flipYGroup);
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
        tr("warning-title").c_str(),
        fmt::format(fmt::runtime(tr("large-deco-warning")), result.confirmCount),
        tr("cancel").c_str(),
        tr("continue").c_str(),
        400.f,
        [self, expectedEditor, remapColors, flipY, flipYGroup](FLAlertLayer*, bool btn2) {
            if (!btn2 || !self->getParent() || LevelEditorLayer::get() != expectedEditor.data()) {
                return;
            }
            if (decorateEditorLayout(true, remapColors, flipY, flipYGroup).decorated) {
                self->onClose(nullptr);
            }
        },
        true,
        true
    );
}

void AutoBuildPopup::refreshFlipGroupButton() {
    if (!m_flipGroupBg || !m_flipGroupLabel) {
        return;
    }
    const int group = Mod::get()->getSavedValue<int>("flip-y-group", 0);
    const float maxLabelWidth = m_flipGroupBg->getContentSize().width * 0.72f;
    if (group > 0) {
        m_flipGroupLabel->setString(fmt::format("G{}", group).c_str());
        m_flipGroupLabel->limitLabelWidth(maxLabelWidth, 0.45f, 0.2f);
        m_flipGroupBg->setTopOffset({0.f, 0.5f});
    } else {
        m_flipGroupLabel->setString("+");
        m_flipGroupLabel->setScale(0.58f);
        m_flipGroupBg->setTopOffset({0.f, 2.f});
    }
}

void AutoBuildPopup::onEditFlipGroup(CCObject*) {
    WeakRef<AutoBuildPopup> self = this;
    const int currentGroup = Mod::get()->getSavedValue<int>("flip-y-group", 0);
    FlipGroupPopup::create(currentGroup, [self](int group) {
        Mod::get()->setSavedValue("flip-y-group", group);
        (void)Mod::get()->saveData();
        if (auto popup = self.lock(); popup && popup->getParent()) {
            popup->refreshFlipGroupButton();
        }
    })->show();
}

void AutoBuildPopup::onToggleRemapColors(CCObject* sender) {
    const bool enabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    Mod::get()->setSavedValue("remap-colors", enabled);
    (void)Mod::get()->saveData();
    m_previewDirty = true;
    if (!m_showingBuild) {
        this->refreshPreview();
    }
}

void AutoBuildPopup::onToggleFlipY(CCObject* sender) {
    const bool enabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    Mod::get()->setSavedValue("flip-y", enabled);
    (void)Mod::get()->saveData();
}

void AutoBuildPopup::onToggleSelectStructures(CCObject* sender) {
    const bool enabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    Mod::get()->setSavedValue("select-structures", enabled);
    (void)Mod::get()->saveData();
    if (!enabled) {
        return;
    }
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (!editorLayer || !editorUI || editorLayer->m_playbackMode != PlaybackMode::Not) {
        return;
    }
    auto selected = Ref(editorUI->getSelectedObjects());
    if (!selected || selected->count() == 0) {
        return;
    }
    auto expanded = expandConnectedStructures(selected, editorLayer->m_objects);
    if (expanded->count() > selected->count()) {
        setSuppressStructureExpand(true);
        editorUI->selectObjects(expanded, true);
        editorUI->updateSelectionUI();
        setSuppressStructureExpand(false);
    }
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

SetupSmartBlockLayer* AutoBuildPopup::createSmartBlockLayerFromSelection(CCArray* selected, bool requireSmartObjects) {
    auto* smartObjects = CCArray::create();
    for (auto* obj : CCArrayExt<GameObject*, false>(selected)) {
        if (obj->m_classType == GameObjectClassType::Smart) {
            smartObjects->addObject(obj);
        }
    }

    if (requireSmartObjects && smartObjects->count() == 0) {
        return nullptr;
    }
    if (smartObjects->count() == 1) {
        return SetupSmartBlockLayer::create(
            static_cast<SmartGameObject*>(smartObjects->objectAtIndex(0)),
            nullptr
        );
    }
    return SetupSmartBlockLayer::create(nullptr, smartObjects);
}

void AutoBuildPopup::onOpenNativeAutoBuild(CCObject*) {
    auto selected = Ref(EditorUI::get()->getSelectedObjects());
    if (auto* layer = this->createSmartBlockLayerFromSelection(selected, false)) {
        //this->onClose(nullptr);
        layer->show();
    }
}

void AutoBuildPopup::onOpenInfo(CCObject*) {
    FLAlertLayer::create(
        nullptr,
        tr("help-title").c_str(),
        tr("help-body"),
        tr("ok").c_str(),
        nullptr,
        450.f
    )->show();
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
