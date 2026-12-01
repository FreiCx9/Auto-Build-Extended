#include "gd/DecorationDedup.hpp"
#include "core/DecorationMatcher.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/utils/casts.hpp>
#include <Geode/utils/cocos.hpp>
#include <cocos2d.h>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace autobuild::gd {

namespace {

std::size_t collectDuplicateRemovals(
    LevelEditorLayer* editorLayer,
    CCArray* generatedObjects,
    std::vector<Ref<GameObject>>& outRemovals
) {
    outRemovals.clear();
    std::vector<GameObject*> generated;
    generated.reserve(generatedObjects->count());
    std::unordered_set<GameObject*> generatedSet;
    generatedSet.reserve(generatedObjects->count());
    std::unordered_set<int> generatedIDs;

    float minX = 0.f;
    float maxX = 0.f;
    float minY = 0.f;
    float maxY = 0.f;

    for (auto* objPtr : CCArrayExt<CCObject*, false>(generatedObjects)) {
        auto* obj = typeinfo_cast<GameObject*>(objPtr);
        if (!obj) {
            continue;
        }
        const auto pos = obj->getPosition();
        if (generated.empty()) {
            minX = maxX = pos.x;
            minY = maxY = pos.y;
        } else {
            minX = std::min(minX, pos.x);
            maxX = std::max(maxX, pos.x);
            minY = std::min(minY, pos.y);
            maxY = std::max(maxY, pos.y);
        }
        generated.push_back(obj);
        generatedSet.insert(obj);
        generatedIDs.insert(obj->m_objectID);
    }

    if (generated.empty()) {
        return 0;
    }

    minX -= 1.f;
    maxX += 1.f;
    minY -= 1.f;
    maxY += 1.f;

    std::unordered_map<std::string, std::size_t> existingCounts;
    for (auto* objPtr : CCArrayExt<CCObject*, false>(editorLayer->m_objects)) {
        auto* obj = typeinfo_cast<GameObject*>(objPtr);
        if (!obj ||
            generatedSet.contains(obj) ||
            obj->m_classType == GameObjectClassType::Smart ||
            !generatedIDs.contains(obj->m_objectID)) {
            continue;
        }
        const auto pos = obj->getPosition();
        if (pos.x < minX || pos.x > maxX || pos.y < minY || pos.y > maxY) {
            continue;
        }
        ++existingCounts[core::stripColorKeyIndices(obj->getSaveString(editorLayer))];
    }

    if (existingCounts.empty()) {
        return 0;
    }

    std::vector<std::string> generatedKeys;
    generatedKeys.reserve(generated.size());
    for (auto* obj : generated) {
        generatedKeys.push_back(core::stripColorKeyIndices(obj->getSaveString(editorLayer)));
    }

    const auto matched = core::findExistingDuplicates(existingCounts, generatedKeys);
    const auto removedCount = static_cast<std::size_t>(
        std::count(matched.begin(), matched.end(), 1)
    );
    if (removedCount == 0) {
        return 0;
    }

    auto kept = Ref(CCArray::createWithCapacity(
        static_cast<unsigned int>(generated.size() - removedCount)
    ));
    outRemovals.reserve(removedCount);
    for (std::size_t i = 0; i < generated.size(); ++i) {
        if (!matched[i]) {
            kept->addObject(generated[i]);
        }
    }
    for (std::size_t i = generated.size(); i > 0; --i) {
        if (matched[i - 1]) {
            outRemovals.emplace_back(generated[i - 1]);
        }
    }

    generatedObjects->removeAllObjects();
    generatedObjects->addObjectsFromArray(kept);
    return removedCount;
}

}

std::size_t pruneExistingDuplicates(
    LevelEditorLayer* editorLayer,
    EditorUI* editorUI,
    CCArray* generatedObjects
) {
    std::vector<Ref<GameObject>> toRemove;
    const auto removedCount = collectDuplicateRemovals(editorLayer, generatedObjects, toRemove);
    for (const auto& objRef : toRemove) {
        if (auto* obj = objRef.data()) {
            editorUI->deselectObject(obj);
            editorLayer->removeObject(obj, true);
        }
    }
    return removedCount;
}

}
