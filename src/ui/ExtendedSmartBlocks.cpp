#include "ui/ExtendedSmartBlocks.hpp"

#include <Geode/Enums.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CreateMenuItem.hpp>
#include <Geode/binding/EditButtonBar.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <array>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr std::array<int, 18> kExtendedSmartButtonIDs = {
    8, 39, 103, 392,          // spikes
    88, 89, 98,               // saws
    36,                       // orbs
    10, 12, 99,               // gravity, gamemode, size
    200, 201, 202, 203, 1334,  // speed
    286, 45,                  // dual, mirror
};

EditButtonBar* getBlocksBar(EditorUI* ui) {
    if (!ui || !ui->m_createButtonBars || ui->m_createButtonBars->count() == 0) {
        return nullptr;
    }

    auto* blocksBar = typeinfo_cast<EditButtonBar*>(ui->m_createButtonBars->objectAtIndex(0));
    return (blocksBar && blocksBar->m_buttonArray) ? blocksBar : nullptr;
}

}

void addExtendedSmartBlockButtons(EditorUI* ui) {
    auto* blocksBar = getBlocksBar(ui);
    if (!blocksBar) {
        return;
    }

    auto* mod = Mod::get();
    for (const int id : kExtendedSmartButtonIDs) {
        auto* btn = ui->getCreateBtn(id, 4);
        if (!btn) {
            continue;
        }
        if (auto* bs = typeinfo_cast<ButtonSprite*>(btn->getNormalImage())) {
            if (auto* frame = CCSprite::createWithSpriteFrameName("smartBlock01_001.png")) {
                frame->setID(mod->expandSpriteName(fmt::format("smart-block-{}-frame", id)));
                frame->setScale(0.85f);
                frame->setOpacity(160);
                frame->setPosition(bs->m_subSprite->getPosition());
                bs->addChild(frame, 0);
            }
        }
        blocksBar->m_buttonArray->addObject(btn);
    }

    auto* gm = GameManager::get();
    // cols first despite the binding param names
    blocksBar->reloadItems(
        gm->getIntGameVariable(GameVar::EditorButtonsPerRow),
        gm->getIntGameVariable(GameVar::EditorButtonRows)
    );
}

void syncExtendedSmartBlockSelection(EditorUI* ui) {
    if (!ui || ui->m_uiHidden || ui->m_selectedMode != 2) {
        return;
    }

    auto* blocksBar = getBlocksBar(ui);
    if (!blocksBar) {
        return;
    }

    auto* mod = Mod::get();
    for (auto* obj : CCArrayExt<CCObject*>(blocksBar->m_buttonArray)) {
        auto* btn = typeinfo_cast<CreateMenuItem*>(obj);
        if (!btn || !std::ranges::contains(kExtendedSmartButtonIDs, btn->m_objectID)) {
            continue;
        }
        auto* bs = typeinfo_cast<ButtonSprite*>(btn->getNormalImage());
        if (!bs) {
            continue;
        }
        auto* frame = typeinfo_cast<CCSprite*>(
            bs->getChildByID(mod->expandSpriteName(fmt::format("smart-block-{}-frame", btn->m_objectID)))
        );
        if (!frame) {
            continue;
        }

        const bool selected = btn->m_objectID == ui->m_selectedObjectIndex;
        if (selected) {
            ui->disableButton(btn);
        }
        frame->setColor(selected ? ccColor3B{127, 127, 127} : ccColor3B{255, 255, 255});
    }
}

}
