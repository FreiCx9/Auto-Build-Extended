#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <string>
#include <vector>

class SetupSmartBlockLayer;

struct PreviewDesign {
    std::string label;
    std::string saveString;
};

class AutoBuildPopup final : public geode::Popup {
protected:
    cocos2d::CCNode* m_buildTab = nullptr;
    cocos2d::CCNode* m_templatesTab = nullptr;
    geode::NineSlice* m_buildTabBg = nullptr;
    geode::NineSlice* m_templatesTabBg = nullptr;
    bool m_showingBuild = true;

    cocos2d::CCLabelBMFont* m_activeTemplateLabel = nullptr;
    cocos2d::CCLabelBMFont* m_interiorIndicatorLabel = nullptr;
    cocos2d::CCLabelBMFont* m_templateTitleLabel = nullptr;
    cocos2d::CCLabelBMFont* m_templateStatsLabel = nullptr;
    geode::ScrollLayer* m_templatesScroll = nullptr;
    geode::Scrollbar* m_templatesScrollbar = nullptr;
    std::vector<geode::NineSlice*> m_templateRowBgs;
    std::vector<cocos2d::CCLabelBMFont*> m_templateRowLabels;

    geode::NineSlice* m_previewBox = nullptr;
    cocos2d::CCNode* m_previewContent = nullptr;
    cocos2d::CCLabelBMFont* m_previewTypeLabel = nullptr;
    CCMenuItemSpriteExtra* m_prevDesignBtn = nullptr;
    CCMenuItemSpriteExtra* m_nextDesignBtn = nullptr;
    geode::CircleButtonSprite* m_flipGroupBg = nullptr;
    cocos2d::CCLabelBMFont* m_flipGroupLabel = nullptr;
    std::vector<PreviewDesign> m_previewDesigns;
    std::size_t m_previewIndex = 0;
    bool m_previewDirty = true;
    geode::ListenerHandle m_langListener;

    bool init() override;

    void rebuildPopupContent();
    void buildMainTab(const cocos2d::CCSize& panelSize);
    void buildTemplatesTab(const cocos2d::CCSize& panelSize);
    void switchTab(bool showBuild);
    void refreshTemplatesList();
    void updateTemplateRowStyles();
    void refreshActiveTemplate();
    void refreshInteriorIndicator();
    void refreshFlipGroupButton();
    void refreshPreview();

    SetupSmartBlockLayer* createSmartBlockLayerFromSelection(cocos2d::CCArray* selected, bool requireSmartObjects);
    CCMenuItemSpriteExtra* makeIconButton(
        const char* iconFrame,
        const char* text,
        const cocos2d::CCSize& size,
        const char* bgSprite,
        const char* id,
        cocos2d::SEL_MenuHandler callback,
        float maxFontScale = 0.45f
    );

    void onSelectBuildTab(cocos2d::CCObject*);
    void onSelectTemplatesTab(cocos2d::CCObject*);
    void onSelectTemplateRow(cocos2d::CCObject* sender);
    void onPrevDesign(cocos2d::CCObject*);
    void onNextDesign(cocos2d::CCObject*);
    void onNewTemplate(cocos2d::CCObject*);
    void onRenameTemplate(cocos2d::CCObject*);
    void onDeleteTemplate(cocos2d::CCObject*);
    void onOpenAdvancedTemplates(cocos2d::CCObject*);
    void onSaveSelectedDesigns(cocos2d::CCObject*);
    void onDecorateLayout(cocos2d::CCObject*);
    void onToggleRemapColors(cocos2d::CCObject* sender);
    void onToggleFlipY(cocos2d::CCObject* sender);
    void onEditFlipGroup(cocos2d::CCObject*);
    void onToggleSelectStructures(cocos2d::CCObject* sender);
    void onPlaceSmartBlocks(cocos2d::CCObject*);
    void onPasteTemplateBase(cocos2d::CCObject*);
    void onOpenNativeAutoBuild(cocos2d::CCObject*);
    void onOpenInfo(cocos2d::CCObject*);
    void onOpenSettings(cocos2d::CCObject*);

public:
    static AutoBuildPopup* create();
};
