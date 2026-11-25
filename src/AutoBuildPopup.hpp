#pragma once

#include <Geode/Geode.hpp>

class AutoBuildPopup final : public geode::Popup {
protected:
    geode::Ref<LevelEditorLayer> m_editorLayer;

    bool init(LevelEditorLayer* editorLayer);

    CCMenuItemSpriteExtra* createActionButton(
        char const* text,
        cocos2d::SEL_MenuHandler callback
    );
    void previewLayout(char const* actionName);

    void onDecorateLayout(cocos2d::CCObject*);
    void onPlaceSmartBlocks(cocos2d::CCObject*);
    void onPasteTemplateBase(cocos2d::CCObject*);
    void onOpenNativeAutoBuild(cocos2d::CCObject*);

public:
    static AutoBuildPopup* create(LevelEditorLayer* editorLayer);
};
