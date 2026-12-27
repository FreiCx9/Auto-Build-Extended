#include "ui/AutoBuildPopup.hpp"
#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"
#include "editor/TemplateColors.hpp"
#include "utils/Lang.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GameToolbox.hpp>
#include <Geode/binding/GJSmartPrefab.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/GJSpriteColor.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SetupSmartBlockLayer.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/cocos.hpp>

#include <algorithm>
#include <functional>

using namespace geode::prelude;
using namespace autobuild;

namespace {

class TemplateNamePopup final : public geode::Popup {
protected:
    TextInput* m_input = nullptr;
    std::function<void(const std::string&)> m_onConfirm;

    bool init(const char* title, const std::string& initialName, std::function<void(const std::string&)> onConfirm) {
        if (!Popup::init(260.f, 140.f)) {
            return false;
        }
        m_onConfirm = std::move(onConfirm);
        this->setTitle(title);

        m_input = TextInput::create(210.f, tr("template-name-placeholder"));
        m_input->setMaxCharCount(24);
        m_input->setCommonFilter(CommonFilter::Text);
        m_input->setString(initialName);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, 8.f});

        auto* menu = CCMenu::create();
        menu->setContentSize({210.f, 32.f});
        menu->setLayout(SimpleRowLayout::create()->setGap(12.f));

        auto* cancelSprite = ButtonSprite::create(tr("cancel").c_str(), 80, true, "goldFont.fnt", "GJ_button_06.png", 0.f, 1.f);
        cancelSprite->setScale(0.7f);
        auto* cancelBtn = CCMenuItemSpriteExtra::create(cancelSprite, this, menu_selector(TemplateNamePopup::onClose));
        menu->addChild(cancelBtn);

        auto* saveSprite = ButtonSprite::create(tr("save").c_str(), 80, true, "goldFont.fnt", "GJ_button_01.png", 0.f, 1.f);
        saveSprite->setScale(0.7f);
        auto* saveBtn = CCMenuItemSpriteExtra::create(saveSprite, this, menu_selector(TemplateNamePopup::onConfirmClick));
        menu->addChild(saveBtn);

        menu->updateLayout();
        m_mainLayer->addChildAtPosition(menu, Anchor::Bottom, {0.f, 24.f});
        return true;
    }

    void onConfirmClick(CCObject*) {
        const std::string name = m_input->getString();
        if (name.empty()) {
            Notification::create(tr("enter-template-name"), NotificationIcon::Warning)->show();
            return;
        }
        auto cb = std::move(m_onConfirm);
        this->onClose(nullptr);
        if (cb) {
            cb(name);
        }
    }

public:
    static TemplateNamePopup* create(
        const char* title,
        const std::string& initialName,
        std::function<void(const std::string&)> onConfirm
    ) {
        auto* ret = new TemplateNamePopup();
        if (ret->init(title, initialName, std::move(onConfirm))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

std::string templateDisplayName(GJSmartTemplate* tpl) {
    if (!tpl->m_templateName.empty()) {
        return tpl->m_templateName;
    }
    return fmt::format(fmt::runtime(tr("template-numbered")), tpl->m_nameIndex);
}

void applyRowStyle(NineSlice* bg, CCLabelBMFont* label, bool active) {
    bg->setColor(active ? ccColor3B{40, 125, 65} : ccColor3B{65, 36, 16});
    bg->setOpacity(active ? 200 : 155);
    label->setColor(active ? ccColor3B{185, 255, 200} : ccColor3B{255, 255, 255});
}

class AdvancedTemplatesPopup final : public geode::Popup {
protected:
    struct Row {
        NineSlice* bg = nullptr;
        CCLabelBMFont* label = nullptr;
        int id = -1;
    };
    std::vector<Row> m_rows;
    std::function<void()> m_onChange;

    bool init(std::function<void()> onChange) {
        if (!Popup::init(290.f, 210.f)) {
            return false;
        }
        m_onChange = std::move(onChange);
        this->setID("advanced-templates-popup"_spr);
        this->setTitle(tr("advanced-templates-title"));

        auto* bg = NineSlice::create("square02b_001.png");
        bg->setID("interior-template-bg"_spr);
        bg->setContentSize({254.f, 148.f});
        bg->setColor({0, 0, 0});
        bg->setOpacity(75);
        m_mainLayer->addChildAtPosition(bg, Anchor::Center, {0.f, -12.f});

        auto* label = CCLabelBMFont::create(tr("interior-template").c_str(), "goldFont.fnt");
        label->setID("interior-template-label"_spr);
        label->limitLabelWidth(236.f, 0.45f, 0.22f);
        bg->addChildAtPosition(label, Anchor::Top, {0.f, -14.f});

        const CCSize viewSize{226.f, 110.f};
        auto* scroll = ScrollLayer::create(viewSize);
        scroll->setID("interior-templates-scroll"_spr);
        scroll->ignoreAnchorPointForPosition(false);
        scroll->setAnchorPoint({0.5f, 0.5f});
        bg->addChildAtPosition(scroll, Anchor::BottomLeft, {viewSize.width * 0.5f + 8.f, viewSize.height * 0.5f + 8.f});

        auto* scrollbar = Scrollbar::create(scroll);
        scrollbar->setID("interior-templates-scrollbar"_spr);
        scrollbar->setAnchorPoint({0.5f, 0.5f});
        bg->addChildAtPosition(scrollbar, Anchor::Right, {-10.f, -12.f});

        std::vector<std::pair<int, std::string>> rows;
        rows.emplace_back(-1, tr("none"));
        if (auto* templates = GameLevelManager::get()->m_smartTemplates) {
            for (auto* tpl : CCArrayExt<GJSmartTemplate*, false>(templates)) {
                if (tpl) {
                    rows.emplace_back(tpl->m_nameIndex, templateDisplayName(tpl));
                }
            }
        }

        const float rowHeight = 28.f;
        const float totalHeight = std::max(viewSize.height, static_cast<float>(rows.size()) * rowHeight);
        scroll->m_contentLayer->setContentSize({viewSize.width, totalHeight});

        auto* rowMenu = CCMenu::create();
        rowMenu->setPosition({0.f, 0.f});
        rowMenu->setContentSize({viewSize.width, totalHeight});
        scroll->m_contentLayer->addChild(rowMenu);

        float y = totalHeight - rowHeight * 0.5f;
        for (const auto& [id, name] : rows) {
            auto* rowBg = NineSlice::create("square02b_001.png");
            rowBg->setContentSize({viewSize.width - 4.f, 24.f});

            auto* rowLabel = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            rowLabel->limitLabelWidth(viewSize.width - 16.f, 0.38f, 0.2f);
            rowBg->addChildAtPosition(rowLabel, Anchor::Center, {0.f, 0.f});

            m_rows.push_back({rowBg, rowLabel, id});

            auto* rowBtn = CCMenuItemSpriteExtra::create(rowBg, this, menu_selector(AdvancedTemplatesPopup::onSelectRow));
            rowBtn->setTag(id);
            rowBtn->setPosition({viewSize.width * 0.5f, y});
            rowMenu->addChild(rowBtn);
            y -= rowHeight;
        }

        this->updateRowStyles();
        scroll->moveToTop();
        return true;
    }

    void updateRowStyles() {
        auto* selected = getInteriorSmartTemplate();
        const int activeID = selected ? selected->m_nameIndex : -1;
        for (const auto& row : m_rows) {
            applyRowStyle(row.bg, row.label, row.id == activeID);
        }
    }

    void onSelectRow(CCObject* sender) {
        setInteriorSmartTemplate(sender->getTag());
        this->updateRowStyles();
        if (m_onChange) {
            m_onChange();
        }
    }

public:
    static AdvancedTemplatesPopup* create(std::function<void()> onChange = nullptr) {
        auto* ret = new AdvancedTemplatesPopup();
        if (ret->init(std::move(onChange))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

std::vector<PreviewDesign> collectTemplateDesigns(GJSmartTemplate* active) {
    std::vector<PreviewDesign> designs;
    if (!active) {
        return designs;
    }

    if (active->m_prefabArrays) {
        int nativeIndex = 1;
        for (auto [_, arr] : CCDictionaryExt<std::string, CCArray*>(active->m_prefabArrays)) {
            if (!arr) {
                continue;
            }
            for (auto* prefab : CCArrayExt<GJSmartPrefab*, false>(arr)) {
                if (prefab && !prefab->m_prefabData.empty()) {
                    designs.push_back({
                        fmt::format(fmt::runtime(tr("native-design-numbered")), nativeIndex),
                        prefab->m_prefabData
                    });
                    nativeIndex += 1;
                }
            }
        }
    }

    for (const auto& [catKey, combined] : activeExtendedDesigns()) {
        designs.push_back({tr("cat-" + catKey), combined});
    }
    return designs;
}

}

void AutoBuildPopup::buildTemplatesTab(const CCSize& panelSize) {
    const CCSize leftSize{174.f, panelSize.height - 18.f};
    auto* listBg = NineSlice::create("square02b_001.png");
    listBg->setID("templates-list-bg"_spr);
    listBg->setContentSize(leftSize);
    listBg->setColor({0, 0, 0});
    listBg->setOpacity(75);
    m_templatesTab->addChildAtPosition(listBg, Anchor::Left, {leftSize.width * 0.5f + 10.f, 0.f});

    auto* listHeader = CCMenu::create();
    listHeader->setContentSize({leftSize.width - 14.f, 22.f});
    listHeader->setLayout(SimpleRowLayout::create()->setGap(8.f));

    auto* listTitle = CCLabelBMFont::create(tr("saved-templates").c_str(), "goldFont.fnt");
    listTitle->limitLabelWidth(leftSize.width - 42.f, 0.4f, 0.2f);
    listHeader->addChild(listTitle);

    if (auto* plusSprite = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png")) {
        plusSprite->setScale(0.42f);
        auto* newBtn = CCMenuItemSpriteExtra::create(plusSprite, this, menu_selector(AutoBuildPopup::onNewTemplate));
        newBtn->setID("new-template-button"_spr);
        listHeader->addChild(newBtn);
    }
    listHeader->updateLayout();
    listBg->addChildAtPosition(listHeader, Anchor::Top, {0.f, -14.f});

    const CCSize scrollSize{leftSize.width - 22.f, leftSize.height - 34.f};
    m_templatesScroll = ScrollLayer::create(scrollSize);
    m_templatesScroll->setID("templates-scroll"_spr);
    m_templatesScroll->ignoreAnchorPointForPosition(false);
    m_templatesScroll->setAnchorPoint({0.5f, 0.5f});
    listBg->addChildAtPosition(m_templatesScroll, Anchor::BottomLeft, {scrollSize.width * 0.5f + 6.f, scrollSize.height * 0.5f + 5.f});

    m_templatesScrollbar = Scrollbar::create(m_templatesScroll);
    m_templatesScrollbar->setID("templates-scrollbar"_spr);
    m_templatesScrollbar->setAnchorPoint({0.5f, 0.5f});
    listBg->addChildAtPosition(m_templatesScrollbar, Anchor::Right, {-8.f, -12.f});

    const CCSize rightSize{panelSize.width - leftSize.width - 28.f, panelSize.height - 18.f};
    auto* infoBg = NineSlice::create("square02b_001.png");
    infoBg->setID("template-info-bg"_spr);
    infoBg->setContentSize(rightSize);
    infoBg->setColor({0, 0, 0});
    infoBg->setOpacity(75);
    m_templatesTab->addChildAtPosition(infoBg, Anchor::Right, {-rightSize.width * 0.5f - 10.f, 0.f});

    m_templateTitleLabel = CCLabelBMFont::create(tr("none").c_str(), "goldFont.fnt");
    m_templateTitleLabel->setID("template-info-label"_spr);
    m_templateTitleLabel->setScale(0.45f);
    infoBg->addChildAtPosition(m_templateTitleLabel, Anchor::Top, {0.f, -14.f});

    auto* mgmtMenu = CCMenu::create();
    mgmtMenu->setID("template-mgmt-menu"_spr);
    mgmtMenu->setContentSize({rightSize.width - 12.f, 24.f});
    mgmtMenu->setLayout(SimpleRowLayout::create()->setGap(6.f));

    auto* renameBg = NineSlice::create("GJ_button_04.png");
    renameBg->setContentSize({28.f, 24.f});
    if (auto* editIcon = CCSprite::createWithSpriteFrameName("icon-rename.png"_spr)) {
        editIcon->setScale(18.f / std::max(1.f, editIcon->getContentSize().height));
        renameBg->addChildAtPosition(editIcon, Anchor::Center, {0.f, 0.f});
    }
    auto* renameBtn = CCMenuItemSpriteExtra::create(renameBg, this, menu_selector(AutoBuildPopup::onRenameTemplate));
    renameBtn->setID("rename-template-button"_spr);
    mgmtMenu->addChild(renameBtn);

    auto* deleteBg = NineSlice::create("GJ_button_06.png");
    deleteBg->setContentSize({28.f, 24.f});
    if (auto* trashIcon = CCSprite::createWithSpriteFrameName("icon-delete.png"_spr)) {
        trashIcon->setScale(18.f / std::max(1.f, trashIcon->getContentSize().height));
        deleteBg->addChildAtPosition(trashIcon, Anchor::Center, {0.f, 0.f});
    }
    auto* deleteBtn = CCMenuItemSpriteExtra::create(deleteBg, this, menu_selector(AutoBuildPopup::onDeleteTemplate));
    deleteBtn->setID("delete-template-button"_spr);
    mgmtMenu->addChild(deleteBtn);

    auto* advancedBg = NineSlice::create("GJ_button_05.png");
    advancedBg->setContentSize({68.f, 24.f});
    auto* advancedLabel = CCLabelBMFont::create(tr("advanced").c_str(), "goldFont.fnt");
    advancedLabel->limitLabelWidth(58.f, 0.36f, 0.2f);
    advancedBg->addChildAtPosition(advancedLabel, Anchor::Center, {0.f, 1.f});
    auto* advancedBtn = CCMenuItemSpriteExtra::create(advancedBg, this, menu_selector(AutoBuildPopup::onOpenAdvancedTemplates));
    advancedBtn->setID("advanced-templates-button"_spr);
    mgmtMenu->addChild(advancedBtn);

    mgmtMenu->updateLayout();
    infoBg->addChildAtPosition(mgmtMenu, Anchor::Top, {0.f, -39.f});

    m_templateStatsLabel = CCLabelBMFont::create("", "bigFont.fnt");
    m_templateStatsLabel->setID("template-stats-label"_spr);
    m_templateStatsLabel->setScale(0.32f);
    m_templateStatsLabel->setColor({210, 225, 255});
    infoBg->addChildAtPosition(m_templateStatsLabel, Anchor::Top, {0.f, -62.f});

    const CCSize previewSize{rightSize.width - 14.f, 84.f};
    m_previewBox = NineSlice::create("square02b_001.png");
    m_previewBox->setID("preview-area-bg"_spr);
    m_previewBox->setContentSize(previewSize);
    m_previewBox->setColor({0, 0, 0});
    m_previewBox->setOpacity(95);
    infoBg->addChildAtPosition(m_previewBox, Anchor::Bottom, {0.f, previewSize.height * 0.5f + 7.f});

    m_previewContent = CCNode::create();
    m_previewContent->setID("preview-content"_spr);
    m_previewContent->ignoreAnchorPointForPosition(false);
    m_previewContent->setAnchorPoint({0.5f, 0.5f});
    m_previewContent->setContentSize({previewSize.width - 42.f, previewSize.height - 20.f});
    m_previewBox->addChildAtPosition(m_previewContent, Anchor::Center, {0.f, 6.f});

    m_previewTypeLabel = CCLabelBMFont::create("", "bigFont.fnt");
    m_previewTypeLabel->setID("preview-type-label"_spr);
    m_previewTypeLabel->setScale(0.3f);
    m_previewTypeLabel->setColor({210, 230, 255});
    m_previewBox->addChildAtPosition(m_previewTypeLabel, Anchor::Bottom, {0.f, 9.f});

    auto* navMenu = CCMenu::create();
    navMenu->ignoreAnchorPointForPosition(false);
    navMenu->setAnchorPoint({0.5f, 0.5f});
    navMenu->setContentSize(m_previewBox->getContentSize());
    m_previewBox->addChildAtPosition(navMenu, Anchor::Center, {0.f, 0.f});

    if (auto* prevArrow = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png")) {
        prevArrow->setScale(0.45f);
        m_prevDesignBtn = CCMenuItemSpriteExtra::create(prevArrow, this, menu_selector(AutoBuildPopup::onPrevDesign));
        m_prevDesignBtn->setID("prev-design-button"_spr);
        navMenu->addChildAtPosition(m_prevDesignBtn, Anchor::Left, {12.f, 4.f});
    }
    if (auto* nextArrow = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png")) {
        nextArrow->setFlipX(true);
        nextArrow->setScale(0.45f);
        m_nextDesignBtn = CCMenuItemSpriteExtra::create(nextArrow, this, menu_selector(AutoBuildPopup::onNextDesign));
        m_nextDesignBtn->setID("next-design-button"_spr);
        navMenu->addChildAtPosition(m_nextDesignBtn, Anchor::Right, {-12.f, 4.f});
    }
}

void AutoBuildPopup::refreshTemplatesList() {
    m_templatesScroll->m_contentLayer->removeAllChildren();
    m_templateRowBgs.clear();
    m_templateRowLabels.clear();

    auto* glm = GameLevelManager::get();
    auto* active = glm->m_smartTemplate;
    const CCSize viewSize = m_templatesScroll->getContentSize();
    if (!glm->m_smartTemplates || glm->m_smartTemplates->count() == 0) {
        m_templatesScroll->m_contentLayer->setContentSize(viewSize);
        auto* emptyLabel = CCLabelBMFont::create(tr("no-templates").c_str(), "goldFont.fnt");
        emptyLabel->setScale(0.45f);
        emptyLabel->setPosition(viewSize * 0.5f);
        m_templatesScroll->m_contentLayer->addChild(emptyLabel);
        m_templatesScroll->moveToTop();
        return;
    }

    const float rowHeight = 28.f;
    const float totalHeight = std::max(viewSize.height, glm->m_smartTemplates->count() * rowHeight);
    m_templatesScroll->m_contentLayer->setContentSize({viewSize.width, totalHeight});

    auto* rowMenu = CCMenu::create();
    rowMenu->setPosition({0.f, 0.f});
    rowMenu->setContentSize({viewSize.width, totalHeight});
    m_templatesScroll->m_contentLayer->addChild(rowMenu);

    float y = totalHeight - rowHeight * 0.5f;
    int index = 0;
    for (auto* tpl : CCArrayExt<GJSmartTemplate*, false>(glm->m_smartTemplates)) {
        const bool isActive = (tpl == active);

        auto* rowBg = NineSlice::create("square02b_001.png");
        rowBg->setContentSize({viewSize.width - 4.f, 24.f});

        auto* label = CCLabelBMFont::create(templateDisplayName(tpl).c_str(), "bigFont.fnt");
        label->limitLabelWidth(viewSize.width - 16.f, 0.38f, 0.2f);
        applyRowStyle(rowBg, label, isActive);
        rowBg->addChildAtPosition(label, Anchor::Center, {0.f, 0.f});

        m_templateRowBgs.push_back(rowBg);
        m_templateRowLabels.push_back(label);

        auto* rowBtn = CCMenuItemSpriteExtra::create(rowBg, this, menu_selector(AutoBuildPopup::onSelectTemplateRow));
        rowBtn->setTag(index);
        rowBtn->setPosition({viewSize.width * 0.5f, y});
        rowMenu->addChild(rowBtn);
        y -= rowHeight;
        index += 1;
    }
    m_templatesScroll->moveToTop();
}

void AutoBuildPopup::updateTemplateRowStyles() {
    auto* glm = GameLevelManager::get();
    if (!glm->m_smartTemplates) {
        return;
    }
    auto* active = glm->m_smartTemplate;
    const std::size_t count = std::min(m_templateRowBgs.size(), static_cast<std::size_t>(glm->m_smartTemplates->count()));
    const float maxLabelW = m_templatesScroll->getContentSize().width - 16.f;

    for (std::size_t i = 0; i < count; ++i) {
        auto* tpl = static_cast<GJSmartTemplate*>(glm->m_smartTemplates->objectAtIndex(i));
        const bool isActive = (tpl == active);
        m_templateRowLabels[i]->setString(templateDisplayName(tpl).c_str());
        m_templateRowLabels[i]->limitLabelWidth(maxLabelW, 0.38f, 0.2f);
        applyRowStyle(m_templateRowBgs[i], m_templateRowLabels[i], isActive);
    }
}

void AutoBuildPopup::refreshInteriorIndicator() {
    if (!m_interiorIndicatorLabel) {
        return;
    }
    if (auto* interior = getInteriorSmartTemplate()) {
        m_interiorIndicatorLabel->setString(
            fmt::format(fmt::runtime(tr("interior-badge")), templateDisplayName(interior)).c_str()
        );
        m_interiorIndicatorLabel->limitLabelWidth(320.f, 0.27f, 0.18f);
        m_interiorIndicatorLabel->setVisible(true);
    } else {
        m_interiorIndicatorLabel->setVisible(false);
    }
}

void AutoBuildPopup::refreshActiveTemplate() {
    this->refreshInteriorIndicator();

    auto* active = GameLevelManager::get()->m_smartTemplate;
    if (!active) {
        m_activeTemplateLabel->setString(tr("none").c_str());
        m_activeTemplateLabel->setScale(0.4f);
        m_activeTemplateLabel->setColor({255, 160, 120});
        m_templateTitleLabel->setString(tr("no-template").c_str());
        m_templateTitleLabel->setScale(0.45f);
        m_templateStatsLabel->setString(tr("select-or-create").c_str());
        m_previewDesigns.clear();
        m_previewIndex = 0;
        m_previewDirty = true;
        if (!m_showingBuild) {
            this->refreshPreview();
        }
        return;
    }

    const std::string name = templateDisplayName(active);
    m_activeTemplateLabel->setString(name.c_str());
    m_activeTemplateLabel->limitLabelWidth(142.f, 0.4f, 0.2f);
    m_activeTemplateLabel->setColor({120, 255, 160});

    m_templateTitleLabel->setString(name.c_str());
    m_templateTitleLabel->limitLabelWidth(138.f, 0.45f, 0.22f);

    std::size_t prefabs = 0;
    if (active->m_prefabArrays) {
        for (auto [_, arr] : CCDictionaryExt<std::string, CCArray*>(active->m_prefabArrays)) {
            if (arr) {
                prefabs += arr->count();
            }
        }
    }

    const auto extCounts = extendedTemplateObjectCounts();
    std::size_t extTotal = 0;
    for (const auto c : extCounts) {
        if (c > 0) {
            extTotal += 1;
        }
    }

    m_templateStatsLabel->setString(
        fmt::format(fmt::runtime(tr("template-stats")), prefabs, extTotal).c_str()
    );

    m_previewDesigns = collectTemplateDesigns(active);
    m_previewIndex = 0;
    m_previewDirty = true;
    if (!m_showingBuild) {
        this->refreshPreview();
    }
}

void AutoBuildPopup::refreshPreview() {
    m_previewDirty = false;
    m_previewContent->removeAllChildren();
    const bool showArrows = m_previewDesigns.size() > 1;
    if (m_prevDesignBtn) {
        m_prevDesignBtn->setVisible(showArrows);
    }
    if (m_nextDesignBtn) {
        m_nextDesignBtn->setVisible(showArrows);
    }

    if (m_previewDesigns.empty()) {
        auto* emptyLabel = CCLabelBMFont::create(tr("no-designs-saved").c_str(), "bigFont.fnt");
        emptyLabel->setScale(0.32f);
        emptyLabel->setOpacity(150);
        m_previewContent->addChildAtPosition(emptyLabel, Anchor::Center, {0.f, 0.f});
        m_previewTypeLabel->setString("");
        return;
    }

    if (m_previewIndex >= m_previewDesigns.size()) {
        m_previewIndex = 0;
    }
    const auto& design = m_previewDesigns[m_previewIndex];
    m_previewTypeLabel->setString(
        fmt::format("{} ({}/{})", design.label, m_previewIndex + 1, m_previewDesigns.size()).c_str()
    );
    m_previewTypeLabel->limitLabelWidth(m_previewBox->getContentSize().width - 14.f, 0.3f, 0.18f);

    auto* editorUI = EditorUI::get();
    if (!editorUI) {
        return;
    }

    auto objects = Ref(CCArray::create());
    auto* previewSprite = editorUI->spriteFromObjectString(
        design.saveString,
        true,
        false,
        150,
        objects,
        nullptr,
        nullptr
    );
    if (!previewSprite) {
        return;
    }

    if (Mod::get()->getSavedValue<bool>("remap-colors", false)) {
        if (auto* active = GameLevelManager::get()->m_smartTemplate) {
            const auto palette = resolveSavedTemplateColors(active->m_nameIndex);
            if (!palette.empty()) {
                for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
                    if (obj->m_baseColor) {
                        const int baseID = obj->m_baseColor->m_colorID != 0
                            ? obj->m_baseColor->m_colorID
                            : obj->m_baseColor->m_defaultColorID;
                        const auto it = palette.find(baseID);
                        if (it != palette.end()) {
                            ccColor3B c = it->second.rgb;
                            if (obj->m_baseColor->m_usesHSV) {
                                c = GameToolbox::transformColor(c, obj->m_baseColor->m_hsv);
                            }
                            obj->updateMainColor(c);
                            obj->setOpacity(static_cast<GLubyte>(it->second.opacity * 255.f));
                            obj->setBlendFunc(it->second.blending
                                ? ccBlendFunc{GL_SRC_ALPHA, GL_ONE}
                                : ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                        }
                    }
                    if (obj->m_detailColor) {
                        const int detailID = obj->m_detailColor->m_colorID != 0
                            ? obj->m_detailColor->m_colorID
                            : obj->m_detailColor->m_defaultColorID;
                        const auto it = palette.find(detailID);
                        if (it != palette.end()) {
                            ccColor3B c = it->second.rgb;
                            if (obj->m_detailColor->m_usesHSV) {
                                c = GameToolbox::transformColor(c, obj->m_detailColor->m_hsv);
                            }
                            obj->updateSecondaryColor(c);
                            if (obj->m_colorSprite) {
                                obj->m_colorSprite->setOpacity(static_cast<GLubyte>(it->second.opacity * 255.f));
                                obj->m_colorSprite->setBlendFunc(it->second.blending
                                    ? ccBlendFunc{GL_SRC_ALPHA, GL_ONE}
                                    : ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                            }
                        }
                    }
                }
            }
        }
    }

    const CCSize boxSize = m_previewContent->getContentSize();
    const CCSize sprSize = previewSprite->getContentSize();
    if (sprSize.width > 1.f && sprSize.height > 1.f) {
        const float fitScale = std::min(boxSize.width / sprSize.width, boxSize.height / sprSize.height);
        previewSprite->setScale(std::min(1.1f, fitScale * 0.9f));
    }
    m_previewContent->addChildAtPosition(previewSprite, Anchor::Center, {0.f, 0.f});
}

void AutoBuildPopup::onSelectTemplateRow(CCObject* sender) {
    auto* glm = GameLevelManager::get();
    if (!glm->m_smartTemplates) {
        return;
    }
    const int index = sender->getTag();
    if (index < 0 || index >= static_cast<int>(glm->m_smartTemplates->count())) {
        return;
    }
    auto* tpl = static_cast<GJSmartTemplate*>(glm->m_smartTemplates->objectAtIndex(index));
    if (tpl == glm->m_smartTemplate) {
        return;
    }
    glm->setActiveSmartTemplate(tpl);
    this->updateTemplateRowStyles();
    this->refreshActiveTemplate();
}

void AutoBuildPopup::onPrevDesign(CCObject*) {
    if (m_previewDesigns.size() <= 1) {
        return;
    }
    m_previewIndex = (m_previewIndex == 0) ? (m_previewDesigns.size() - 1) : (m_previewIndex - 1);
    this->refreshPreview();
}

void AutoBuildPopup::onNextDesign(CCObject*) {
    if (m_previewDesigns.size() <= 1) {
        return;
    }
    m_previewIndex = (m_previewIndex + 1) % m_previewDesigns.size();
    this->refreshPreview();
}

void AutoBuildPopup::onNewTemplate(CCObject*) {
    Ref<AutoBuildPopup> self = this;
    if (auto* popup = TemplateNamePopup::create(tr("new-template").c_str(), "", [self](const std::string& name) {
        auto* glm = GameLevelManager::get();
        auto* tpl = glm->createSmartTemplate();
        if (!tpl) {
            return;
        }
        tpl->m_templateName = name;
        glm->setActiveSmartTemplate(tpl);
        if (self->getParent()) {
            self->refreshTemplatesList();
            self->refreshActiveTemplate();
        }
        Notification::create(fmt::format(fmt::runtime(tr("created-template")), name), NotificationIcon::Success)->show();
    })) {
        popup->show();
    }
}

void AutoBuildPopup::onRenameTemplate(CCObject*) {
    auto* active = GameLevelManager::get()->m_smartTemplate;
    if (!active) {
        Notification::create(tr("select-template-first"), NotificationIcon::Warning)->show();
        return;
    }

    Ref<AutoBuildPopup> self = this;
    Ref<GJSmartTemplate> target = active;
    if (auto* popup = TemplateNamePopup::create(tr("rename-template").c_str(), active->m_templateName, [self, target](const std::string& name) {
        target->m_templateName = name;
        if (self->getParent()) {
            self->updateTemplateRowStyles();
            self->refreshActiveTemplate();
        }
        Notification::create(fmt::format(fmt::runtime(tr("renamed-template")), name), NotificationIcon::Success)->show();
    })) {
        popup->show();
    }
}

void AutoBuildPopup::onDeleteTemplate(CCObject*) {
    auto* glm = GameLevelManager::get();
    auto* active = glm->m_smartTemplate;
    if (!active) {
        Notification::create(tr("select-template-first"), NotificationIcon::Warning)->show();
        return;
    }

    Ref<AutoBuildPopup> self = this;
    Ref<GJSmartTemplate> target = active;
    createQuickPopup(
        tr("delete-template").c_str(),
        fmt::format(fmt::runtime(tr("delete-confirm")), templateDisplayName(active)),
        tr("cancel").c_str(),
        tr("delete").c_str(),
        300.f,
        [self, target](FLAlertLayer*, bool btn2) {
            if (!btn2) {
                return;
            }
            auto* gm = GameLevelManager::get();
            const int id = target->m_nameIndex;
            clearExtendedTemplates(id);
            clearTemplateColors(id);
            clearInteriorTemplateIfMatches(id);
            if (gm->m_smartTemplate == target.data()) {
                gm->setActiveSmartTemplate(nullptr);
            }
            gm->deleteSmartTemplate(target);
            if (self->getParent()) {
                self->refreshTemplatesList();
                self->refreshActiveTemplate();
            }
            Notification::create(tr("template-deleted"), NotificationIcon::Info)->show();
        },
        true,
        true
    );
}

void AutoBuildPopup::onOpenAdvancedTemplates(CCObject*) {
    Ref<AutoBuildPopup> self = this;
    if (auto* popup = AdvancedTemplatesPopup::create([self]() {
        if (self->getParent()) {
            self->refreshInteriorIndicator();
        }
    })) {
        popup->show();
    }
}

void AutoBuildPopup::onSaveSelectedDesigns(CCObject*) {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create(tr("stop-playtest-first"), NotificationIcon::Warning)->show();
        return;
    }
    auto* active = GameLevelManager::get()->m_smartTemplate;
    if (!active) {
        Notification::create(tr("select-or-create-first"), NotificationIcon::Warning)->show();
        return;
    }

    auto selected = Ref(editorUI->getSelectedObjects());
    if (selected->count() == 0) {
        Notification::create(tr("select-objects-first"), NotificationIcon::Warning)->show();
        return;
    }

    if (auto* layer = this->createSmartBlockLayerFromSelection(selected, true)) {
        layer->onCreateTemplate(nullptr);
    } else if (!recognizeExtendedTargets(selected).empty()) {
        captureExtendedDecoration(selected);
    } else {
        Notification::create(tr("no-compatible-designs"), NotificationIcon::Warning)->show();
        return;
    }

    this->refreshActiveTemplate();
}
