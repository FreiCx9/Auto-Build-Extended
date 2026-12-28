#include "editor/ExtendedDecoration.hpp"
#include "editor/SmartBlocks.hpp"
#include "editor/TemplateColors.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartPrefab.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/SetupSmartBlockLayer.hpp>
#include <Geode/modify/SetupSmartTemplateLayer.hpp>
#include <Geode/utils/cocos.hpp>

#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace {

std::unordered_set<GJSmartPrefab*> snapshotPrefabs(GJSmartTemplate* tpl) {
    std::unordered_set<GJSmartPrefab*> prefabs;
    if (!tpl || !tpl->m_prefabArrays) {
        return prefabs;
    }
    for (auto [_, arr] : CCDictionaryExt<std::string, CCArray*>(tpl->m_prefabArrays)) {
        if (!arr) {
            continue;
        }
        for (auto* prefab : CCArrayExt<GJSmartPrefab*, false>(arr)) {
            if (prefab) {
                prefabs.insert(prefab);
            }
        }
    }
    return prefabs;
}

bool isTemplateEmpty(GJSmartTemplate* tpl) {
    if (!tpl) {
        return false;
    }
    if (tpl->m_prefabArrays && tpl->m_prefabArrays->count() > 0) {
        return false;
    }
    for (const auto count : autobuild::extendedTemplateObjectCounts()) {
        if (count > 0) {
            return false;
        }
    }
    return true;
}

}

class $modify(AutoBuildMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }
        // glm loads before the mod
        static bool pruned = false;
        if (!pruned) {
            pruned = true;
            auto* templates = GameLevelManager::get()->m_smartTemplates;
            autobuild::pruneExtendedTemplates(templates);
            autobuild::pruneTemplateColors(templates);
        }
        return true;
    }
};

class $modify(AutoBuildSmartTemplateLayer, SetupSmartTemplateLayer) {
    void FLAlert_Clicked(FLAlertLayer* layer, bool btn2) {
        // tag 5 = delete confirmation
        Ref<GJSmartTemplate> target = layer && layer->getTag() == 5 && btn2 ? m_smartTemplate : nullptr;
        SetupSmartTemplateLayer::FLAlert_Clicked(layer, btn2);

        if (target) {
            autobuild::clearExtendedTemplates(target->m_nameIndex);
            autobuild::clearTemplateColors(target->m_nameIndex);
            autobuild::clearInteriorTemplateIfMatches(target->m_nameIndex);
        }
    }
};

class $modify(AutoBuildSmartBlockLayer, SetupSmartBlockLayer) {
    void onCreateTemplate(CCObject* sender) {
        auto* editorLayer = LevelEditorLayer::get();
        auto* editorUI = EditorUI::get();
        if (!editorLayer || !editorUI) {
            SetupSmartBlockLayer::onCreateTemplate(sender);
            return;
        }

        auto* activeBefore = GameLevelManager::get()->m_smartTemplate;
        const bool wasEmpty = isTemplateEmpty(activeBefore);
        const auto priorPrefabs = snapshotPrefabs(activeBefore);

        auto selected = Ref(editorUI->getSelectedObjects());
        const bool hasExtended = !autobuild::recognizeExtendedTargets(selected).empty();
        bool hasNativeSmart = false;
        for (auto* obj : CCArrayExt<GameObject*, false>(selected)) {
            if (obj->m_classType == GameObjectClassType::Smart) {
                hasNativeSmart = true;
                break;
            }
        }

        if (hasExtended && !hasNativeSmart) {
            if (!activeBefore) {
                SetupSmartBlockLayer::onCreateTemplate(sender);
                return;
            }
            if (wasEmpty) {
                autobuild::clearTemplateColors(activeBefore->m_nameIndex);
            }
            if (autobuild::captureExtendedDecoration(selected)) {
                this->onClose(nullptr);
            }
            return;
        }

        SetupSmartBlockLayer::onCreateTemplate(sender);
        if (auto* activeAfter = GameLevelManager::get()->m_smartTemplate) {
            if (wasEmpty) {
                autobuild::clearTemplateColors(activeAfter->m_nameIndex);
            }
            autobuild::captureNativeTemplateColors(activeAfter, priorPrefabs, editorLayer);
            if (hasExtended) {
                autobuild::captureExtendedDecoration(selected, true);
            }
        }
    }

    void onPasteTemplate(CCObject* sender) {
        if (!LevelEditorLayer::get() || !EditorUI::get()) {
            SetupSmartBlockLayer::onPasteTemplate(sender);
            return;
        }
        if (autobuild::pasteActiveTemplate()) {
            this->onClose(nullptr);
        }
    }
};

class $modify(AutoBuildMemoryEditorUI, EditorUI) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("EditorUI::addObjectsToSmartTemplate", Priority::Last);
    }

    void addObjectsToSmartTemplate(GJSmartTemplate* smartTemplate, CCArray* objects) {
        constexpr std::size_t kBatchSize = 12;
        if (!smartTemplate || !objects) {
            EditorUI::addObjectsToSmartTemplate(smartTemplate, objects);
            return;
        }

        std::vector<SmartGameObject*> allSmarts;
        std::vector<SmartGameObject*> activeSmarts;
        for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
            if (!obj || obj->m_classType != GameObjectClassType::Smart) {
                continue;
            }
            auto* smart = static_cast<SmartGameObject*>(obj);
            allSmarts.push_back(smart);
            if (!smart->m_referenceOnly) {
                activeSmarts.push_back(smart);
            }
        }

        if (activeSmarts.size() <= kBatchSize) {
            EditorUI::addObjectsToSmartTemplate(smartTemplate, objects);
            return;
        }

        Ref<GJSmartTemplate> keepTemplate = smartTemplate;
        Ref<CCArray> keepObjects = objects;
        auto* pool = CCPoolManager::sharedPoolManager();

        for (auto* smart : activeSmarts) {
            smart->m_referenceOnly = true;
        }

        for (std::size_t start = 0; start < activeSmarts.size(); start += kBatchSize) {
            const auto end = std::min(activeSmarts.size(), start + kBatchSize);
            for (std::size_t i = start; i < end; ++i) {
                activeSmarts[i]->m_referenceOnly = false;
            }

            pool->push();
            auto* batch = CCArray::createWithCapacity(static_cast<unsigned int>(allSmarts.size()));
            for (auto* smart : allSmarts) {
                batch->addObject(smart);
            }
            EditorUI::addObjectsToSmartTemplate(keepTemplate, batch);
            pool->pop();

            for (std::size_t i = start; i < end; ++i) {
                activeSmarts[i]->m_referenceOnly = true;
            }
        }

        for (auto* smart : activeSmarts) {
            smart->m_referenceOnly = false;
        }
    }
};
