#include "ui/AutoBuildPopup.hpp"
#include "gd/LayoutDecorator.hpp"
#include "gd/SmartBlocks.hpp"

using namespace geode::prelude;

namespace {

bool sameObjects(CCArray* a, CCArray* b) {
    if (!a || !b || a->count() != b->count()) {
        return false;
    }
    for (unsigned int i = 0; i < a->count(); ++i) {
        if (a->objectAtIndex(i) != b->objectAtIndex(i)) {
            return false;
        }
    }
    return true;
}

}

bool AutoBuildPopup::init(LevelEditorLayer* editorLayer) {
    if (!Popup::init(255.f, 210.f)) {
        return false;
    }

    m_editorLayer = editorLayer;

    this->setID("main-popup"_spr);
    this->setTitle("Auto Build Extended");

    const CCSize panelSize{215.f, 152.f};
    const CCPoint panelOffset{0.f, -15.f};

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
    const char* text,
    SEL_MenuHandler callback
) {
    auto* sprite = ButtonSprite::create(text, 195, true, "goldFont.fnt", "GJ_button_01.png", 0.f, 1.f);
    sprite->setScale(0.8f);
    return CCMenuItemSpriteExtra::create(sprite, this, callback);
}

void AutoBuildPopup::handleDecorateResult(const autobuild::gd::DecorateLayoutResult& result) {
    using autobuild::gd::DecorateStatus;

    switch (result.status) {
    case DecorateStatus::PlaytestActive:
        Notification::create("Stop playtest first", NotificationIcon::Warning)->show();
        return;
    case DecorateStatus::NoLayoutObjects:
        Notification::create("No compatible layout objects found", NotificationIcon::Warning)->show();
        return;
    case DecorateStatus::NoActiveTemplate:
        Notification::create("Select a smart template first", NotificationIcon::Warning)->show();
        return;
    case DecorateStatus::NoObjectsPlaced:
        Notification::create("Could not place temporary smart blocks", NotificationIcon::Warning)->show();
        return;
    case DecorateStatus::NoDecorationGenerated:
        Notification::create("No decoration generated", NotificationIcon::Warning)->show();
        return;
    case DecorateStatus::AlreadyDecorated:
        Notification::create("No new decoration added", NotificationIcon::Info)->show();
        return;
    case DecorateStatus::Decorated:
        if (result.duplicateObjectsSkipped > 0) {
            Notification::create(
                fmt::format(
                    "Added {} decoration objects ({} duplicates skipped)",
                    result.createdObjects,
                    result.duplicateObjectsSkipped
                ),
                NotificationIcon::Info
            )->show();
        } else {
            Notification::create(
                fmt::format("Added {} decoration objects", result.createdObjects),
                NotificationIcon::Info
            )->show();
        }
        this->onClose(nullptr);
        return;
    case DecorateStatus::ConfirmationRequired:
    case DecorateStatus::PasteBlocked:
    case DecorateStatus::Unavailable:
        return;
    }
}

void AutoBuildPopup::onDecorateLayout(CCObject*) {
    const auto result = autobuild::gd::decorateEditorLayout(m_editorLayer);
    if (result.status != autobuild::gd::DecorateStatus::ConfirmationRequired) {
        this->handleDecorateResult(result);
        return;
    }

    Ref<AutoBuildPopup> self = this;
    Ref<LevelEditorLayer> expectedEditor = m_editorLayer;
    Ref<GJSmartTemplate> expectedTemplate = GameLevelManager::get()->m_smartTemplate;
    Ref<CCArray> expectedSelection =
        expectedEditor && expectedEditor->m_editorUI
            ? expectedEditor->m_editorUI->getSelectedObjects()
            : nullptr;

    createQuickPopup(
        "Warning!",
        fmt::format(
            "You're about to decorate {} blocks.\n\n"
            "Decorating too many blocks or using complex templates may freeze or crash the game.\n\n"
            "Save your level before continuing.\n\n"
            "Proceed at your own risk.",
            result.recognizedObjects
        ),
        "Cancel",
        "Continue",
        400.f,
        [self, expectedEditor, expectedTemplate, expectedSelection](FLAlertLayer*, bool btn2) {
            if (!btn2 ||
                !self->getParent() ||
                !expectedEditor ||
                LevelEditorLayer::get() != expectedEditor.data() ||
                !expectedEditor->m_editorUI ||
                GameLevelManager::get()->m_smartTemplate != expectedTemplate.data() ||
                !sameObjects(expectedEditor->m_editorUI->getSelectedObjects(), expectedSelection)) {
                return;
            }
            const auto confirmed = autobuild::gd::decorateEditorLayout(expectedEditor, true);
            if (self->getParent()) {
                self->handleDecorateResult(confirmed);
            }
        },
        true,
        true
    );
}

void AutoBuildPopup::onPlaceSmartBlocks(CCObject*) {
    const auto result = autobuild::gd::placeSmartBlocks(m_editorLayer);
    using autobuild::gd::PlaceSmartStatus;

    switch (result.status) {
    case PlaceSmartStatus::PlaytestActive:
        Notification::create("Stop playtest first", NotificationIcon::Warning)->show();
        return;
    case PlaceSmartStatus::NoLayoutObjects:
        Notification::create("No compatible layout objects found", NotificationIcon::Warning)->show();
        return;
    case PlaceSmartStatus::AllAlreadyExist:
        Notification::create("All smart blocks already exist", NotificationIcon::Info)->show();
        return;
    case PlaceSmartStatus::NoObjectsPlaced:
        Notification::create("Could not place smart blocks", NotificationIcon::Warning)->show();
        return;
    case PlaceSmartStatus::Partial:
        Notification::create(
            fmt::format("Placed only {} of {} smart blocks", result.createdObjects, result.expectedObjects),
            NotificationIcon::Warning
        )->show();
        return;
    case PlaceSmartStatus::Placed:
        if (result.alreadyExisting > 0) {
            Notification::create(
                fmt::format(
                    "Placed {} smart blocks ({} already existed)",
                    result.createdObjects,
                    result.alreadyExisting
                ),
                NotificationIcon::Info
            )->show();
        } else {
            const auto& stats = result.stats;
            Notification::create(
                fmt::format(
                    "Placed {} smart blocks ({} blocks, {} 1x1, {} 2x1, {} skipped)",
                    result.createdObjects,
                    stats.block1x1Count,
                    stats.slope1x1Count,
                    stats.slope2x1Count,
                    stats.skippedObjects
                ),
                NotificationIcon::Info
            )->show();
        }
        this->onClose(nullptr);
        return;
    case PlaceSmartStatus::PasteBlocked:
    case PlaceSmartStatus::Unavailable:
        return;
    }
}

void AutoBuildPopup::onPasteTemplateBase(CCObject*) {
    const auto result = autobuild::gd::pasteTemplateBase(m_editorLayer);
    using autobuild::gd::PasteTemplateStatus;

    switch (result.status) {
    case PasteTemplateStatus::PlaytestActive:
        Notification::create("Stop playtest first", NotificationIcon::Warning)->show();
        return;
    case PasteTemplateStatus::ResourceLoadFailed:
        Notification::create("Could not load template base", NotificationIcon::Error)->show();
        return;
    case PasteTemplateStatus::NoObjectsPlaced:
        Notification::create("Could not paste template base", NotificationIcon::Warning)->show();
        return;
    case PasteTemplateStatus::Partial:
        Notification::create(
            fmt::format("Pasted only {} of {} smart blocks", result.createdObjects, result.expectedObjects),
            NotificationIcon::Warning
        )->show();
        return;
    case PasteTemplateStatus::Pasted:
        Notification::create(
            fmt::format("Pasted template base ({} smart blocks)", result.createdObjects),
            NotificationIcon::Info
        )->show();
        this->onClose(nullptr);
        return;
    case PasteTemplateStatus::PasteBlocked:
    case PasteTemplateStatus::Unavailable:
        return;
    }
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
