#pragma once

#include <Geode/Geode.hpp>

class AutoBuildPopup final : public geode::Popup {
protected:
    bool init() override;

    void addActionButton(
        cocos2d::CCMenu* menu,
        const char* text,
        const char* id,
        cocos2d::SEL_MenuHandler callback
    );

    void onDecorateLayout(cocos2d::CCObject*);
    void onToggleRemapColors(cocos2d::CCObject* sender);
    void onPlaceSmartBlocks(cocos2d::CCObject*);
    void onPasteTemplateBase(cocos2d::CCObject*);
    void onOpenNativeAutoBuild(cocos2d::CCObject*);
    void onOpenSettings(cocos2d::CCObject*);

public:
    static AutoBuildPopup* create();
};
