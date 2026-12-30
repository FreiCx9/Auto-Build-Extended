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

#include <cmath>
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
        if (!smartTemplate || !objects) {
            EditorUI::addObjectsToSmartTemplate(smartTemplate, objects);
            return;
        }

        std::vector<SmartGameObject*> smarts;
        for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
            if (obj && obj->m_classType == GameObjectClassType::Smart) {
                smarts.push_back(static_cast<SmartGameObject*>(obj));
            }
        }
        if (smarts.size() <= 1) {
            EditorUI::addObjectsToSmartTemplate(smartTemplate, objects);
            return;
        }

        auto extOf = [](SmartGameObject* obj) {
            return obj->m_objectID == 2897 ? 31.f : 16.f;
        };
        auto connected = [&](SmartGameObject* a, SmartGameObject* b) {
            if (a->m_linkedGroup > 0 && a->m_linkedGroup == b->m_linkedGroup) {
                return true;
            }
            const auto pa = a->getPosition();
            const auto pb = b->getPosition();
            const float lim = extOf(a) + extOf(b) + 15.f;
            return std::abs(pa.x - pb.x) <= lim && std::abs(pa.y - pb.y) <= lim;
        };

        std::vector<bool> visited(smarts.size(), false);
        std::vector<std::vector<SmartGameObject*>> islands;
        for (std::size_t i = 0; i < smarts.size(); ++i) {
            if (visited[i]) {
                continue;
            }
            visited[i] = true;
            std::vector<SmartGameObject*> island{smarts[i]};
            for (std::size_t q = 0; q < island.size(); ++q) {
                for (std::size_t j = 0; j < smarts.size(); ++j) {
                    if (!visited[j] && connected(island[q], smarts[j])) {
                        visited[j] = true;
                        island.push_back(smarts[j]);
                    }
                }
            }
            islands.push_back(std::move(island));
        }

        if (islands.size() <= 1) {
            EditorUI::addObjectsToSmartTemplate(smartTemplate, objects);
            return;
        }

        Ref<GJSmartTemplate> keepTemplate = smartTemplate;
        Ref<CCArray> keepObjects = objects;
        auto* pool = CCPoolManager::sharedPoolManager();
        for (const auto& island : islands) {
            pool->push();
            auto* batch = CCArray::createWithCapacity(static_cast<unsigned int>(island.size()));
            for (auto* smart : island) {
                batch->addObject(smart);
            }
            EditorUI::addObjectsToSmartTemplate(keepTemplate, batch);
            pool->pop();
        }
    }
};
