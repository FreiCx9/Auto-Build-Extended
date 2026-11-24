#pragma once

#include <Geode/Geode.hpp>

class AutoBuildPopup final : public geode::Popup {
protected:
    bool init() override;

    CCMenuItemSpriteExtra* createActionButton(
        char const* text,
        char const* background,
        cocos2d::SEL_MenuHandler callback
    );

    void onDecorateLayout(cocos2d::CCObject*);
    void onPlaceSmartBlocks(cocos2d::CCObject*);
    void onPasteTemplateBase(cocos2d::CCObject*);
    void onOpenNativeAutoBuild(cocos2d::CCObject*);

public:
    static AutoBuildPopup* create();
};
