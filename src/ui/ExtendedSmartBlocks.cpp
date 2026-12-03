#include "ui/ExtendedSmartBlocks.hpp"

#include <Geode/Enums.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CreateMenuItem.hpp>
#include <Geode/binding/EditButtonBar.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/utils/casts.hpp>
#include <fmt/format.h>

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

}

void addExtendedSmartBlockButtons(EditorUI* ui) {
    if (!ui || !ui->m_createButtonBars || ui->m_createButtonBars->count() == 0) {
        return;
    }

    auto* blocksBar = typeinfo_cast<EditButtonBar*>(ui->m_createButtonBars->objectAtIndex(0));
    if (!blocksBar || !blocksBar->m_buttonArray) {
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

}
