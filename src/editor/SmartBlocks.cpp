#include "editor/SmartBlocks.hpp"
#include "editor/ExtendedDecoration.hpp"
#include "utils/Lang.hpp"
#include "utils/ObjectString.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/GJSmartTemplate.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/SmartGameObject.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/file.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

using namespace geode::prelude;

namespace autobuild {

namespace {

constexpr float kSizeTolerance = 0.05f;
constexpr float kScaleTolerance = 0.001f;
constexpr float kRotationTolerance = 0.005f;
// 2x1 slopes need extra room here
constexpr float kNeighborMargin = 90.f;
constexpr std::array<int, 1> kInteriorBlockIDs{5};
constexpr const char* kInteriorTemplateKey = "interior-template-id";

bool isSmartBlockID(int objectID) {
    return objectID == 2895 || objectID == 2896 || objectID == 2897;
}

bool isInteriorBlockID(int objectID) {
    return std::find(kInteriorBlockIDs.begin(), kInteriorBlockIDs.end(), objectID) != kInteriorBlockIDs.end();
}

bool anglesEquivalent(double a, double b) {
    return std::abs(std::remainder(a - b, 360.0)) <= kRotationTolerance;
}

std::optional<int> snapOrthogonalRotation(float deg) {
    for (int angle : {0, 90, 180, 270}) {
        if (anglesEquivalent(deg, angle)) {
            return angle;
        }
    }
    return std::nullopt;
}

bool equalSmartTarget(const SmartTarget& a, const SmartTarget& b) {
    return worldYToSaveY(a.pos.y) == worldYToSaveY(b.pos.y) &&
        a.pos.x == b.pos.x &&
        a.smartID == b.smartID &&
        a.rotation == b.rotation &&
        a.flipX == b.flipX &&
        a.flipY == b.flipY;
}

SmartTarget canonicalizeSmartTarget(int smartID, cocos2d::CCPoint pos, int rot, bool fx, bool fy) {
    if (smartID == 2895) {
        rot = 0;
        fx = false;
        fy = false;
    } else if (fx == fy) {
        // both flips = 180 degrees
        rot = (rot + (fx ? 180 : 0)) % 360;
        fx = false;
        fy = false;
    } else if (smartID == 2896) {
        rot = (rot + (fx ? 90 : 270)) % 360;
        fx = false;
        fy = false;
    } else if (rot >= 180) {
        rot -= 180;
        fx = !fx;
        fy = !fy;
    }
    return {
        .smartID = smartID,
        .pos = pos,
        .rotation = rot,
        .flipX = fx,
        .flipY = fy,
    };
}

SmartTarget makeSmartTarget(GameObject* obj, int smartID, int rot) {
    return canonicalizeSmartTarget(smartID, obj->getPosition(), rot, obj->m_isFlipX, obj->m_isFlipY);
}

bool approxSize(float value, float target) {
    return std::abs(value - target) <= kSizeTolerance;
}

int cellCoord(float value, float cellSize) {
    return static_cast<int>(std::floor(value / cellSize));
}

std::optional<int> validRotation(GameObject* obj) {
    const auto rot = validFreeRotation(obj);
    if (!rot) {
        return std::nullopt;
    }
    return snapOrthogonalRotation(*rot);
}

std::optional<std::pair<int, int>> classifyLayoutTarget(GameObject* obj) {
    if (!obj || obj->m_isTrigger || isSmartBlockID(obj->m_objectID)) {
        return std::nullopt;
    }
    if (isInteriorBlockID(obj->m_objectID) &&
        approxSize(obj->m_width, 30.f) &&
        approxSize(obj->m_height, 30.f)) {
        if (const auto rot = validRotation(obj)) {
            return std::pair{2895, *rot};
        }
        return std::nullopt;
    }
    if (obj->m_isNoTouch || !approxSize(obj->m_height, 30.f)) {
        return std::nullopt;
    }
    int smartID = 0;
    if (obj->m_objectType == GameObjectType::Solid && approxSize(obj->m_width, 30.f)) {
        smartID = 2895;
    } else if (obj->m_objectType == GameObjectType::Slope && !obj->m_slopeIsHazard) {
        if (approxSize(obj->m_width, 30.f)) {
            smartID = 2896;
        } else if (approxSize(obj->m_width, 60.f)) {
            smartID = 2897;
        }
    }
    if (smartID == 0) {
        return std::nullopt;
    }
    if (const auto rot = validRotation(obj)) {
        return std::pair{smartID, *rot};
    }
    return std::nullopt;
}

}

float normalizeAngle(float deg) {
    double norm = std::fmod(static_cast<double>(deg), 360.0);
    if (norm < 0.0) {
        norm += 360.0;
    }
    norm = std::round(norm * 100.0) / 100.0;
    if (norm >= 360.0 || norm == 0.0) {
        return 0.f;
    }
    return static_cast<float>(norm);
}

std::optional<float> validFreeRotation(GameObject* obj) {
    if (std::abs(obj->getSkewX()) > kRotationTolerance ||
        std::abs(obj->getSkewY()) > kRotationTolerance ||
        std::abs(obj->getRScaleX() - 1.f) > kScaleTolerance ||
        std::abs(obj->getRScaleY() - 1.f) > kScaleTolerance) {
        return std::nullopt;
    }

    const float rotX = obj->getRotationX();
    const float rotY = obj->getRotationY();
    if (!std::isfinite(rotX) || !std::isfinite(rotY) ||
        !anglesEquivalent(rotX, rotY)) {
        return std::nullopt;
    }
    return normalizeAngle(rotX);
}

// empty pastes mess with undo/redo too
void restoreUndoHistory(CCArray* priorUndo, CCArray* priorRedo) {
    auto* editorLayer = LevelEditorLayer::get();
    editorLayer->m_undoObjects->removeAllObjects();
    editorLayer->m_undoObjects->addObjectsFromArray(priorUndo);
    if (priorRedo) {
        editorLayer->m_redoObjects->removeAllObjects();
        editorLayer->m_redoObjects->addObjectsFromArray(priorRedo);
    }
}

bool lessSmartTarget(const SmartTarget& a, const SmartTarget& b) {
    const float ay = worldYToSaveY(a.pos.y);
    const float by = worldYToSaveY(b.pos.y);
    if (ay != by) return ay < by;
    if (a.pos.x != b.pos.x) return a.pos.x < b.pos.x;
    if (a.smartID != b.smartID) return a.smartID < b.smartID;
    if (a.rotation != b.rotation) return a.rotation < b.rotation;
    if (a.flipX != b.flipX) return a.flipX < b.flipX;
    return a.flipY < b.flipY;
}

std::optional<std::size_t> findSmartTargetIndex(
    const std::vector<SmartTarget>& sortedTargets,
    const SmartTarget& key
) {
    const auto it = std::lower_bound(sortedTargets.begin(), sortedTargets.end(), key, lessSmartTarget);
    if (it == sortedTargets.end() || !equalSmartTarget(*it, key)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it - sortedTargets.begin());
}

std::string serializeSmartTargets(
    const std::vector<SmartTarget>& objects,
    bool referenceOnly
) {
    std::string out;
    out.reserve(objects.size() * (referenceOnly ? 38 : 32));

    for (const auto& obj : objects) {
        out += fmt::format(
            "1,{},2,{},3,{}",
            obj.smartID,
            obj.pos.x,
            worldYToSaveY(obj.pos.y)
        );
        if (obj.flipX) {
            out += ",4,1";
        }
        if (obj.flipY) {
            out += ",5,1";
        }
        if (obj.rotation != 0) {
            out += fmt::format(",6,{}", obj.rotation);
        }
        if (referenceOnly) {
            out += ",157,1";
        }
        out += ';';
    }

    return out;
}

Ref<CCArray> collectNearbyObjects(const std::vector<SmartTarget>& targets) {
    auto out = Ref(CCArray::create());
    auto* editorLayer = LevelEditorLayer::get();

    constexpr float kCellSize = 30.f;
    std::set<std::pair<int, int>> activeCells;
    for (const auto& target : targets) {
        const auto minCx = cellCoord(target.pos.x - kNeighborMargin, kCellSize);
        const auto maxCx = cellCoord(target.pos.x + kNeighborMargin, kCellSize);
        const auto minCy = cellCoord(target.pos.y - kNeighborMargin, kCellSize);
        const auto maxCy = cellCoord(target.pos.y + kNeighborMargin, kCellSize);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                activeCells.insert({cx, cy});
            }
        }
    }

    for (auto* obj : CCArrayExt<GameObject*, false>(editorLayer->m_objects)) {
        const auto pos = obj->getPosition();
        if (activeCells.contains({cellCoord(pos.x, kCellSize), cellCoord(pos.y, kCellSize)})) {
            out->addObject(obj);
        }
    }

    return out;
}

// some editor mods hook objectsInRect and make native nearby search slow,
// so collect neighbor refs here using 100-unit grid and scan order
std::vector<std::pair<SmartGameObject*, bool>> appendNearbySmartRefs(CCArray* buildObjects) {
    auto* editorLayer = LevelEditorLayer::get();
    if (!editorLayer || !buildObjects || buildObjects->count() == 0) {
        return {};
    }

    std::unordered_set<GameObject*> inBuild;
    inBuild.reserve(buildObjects->count() * 2 + 16);
    for (auto* obj : CCArrayExt<GameObject*, false>(buildObjects)) {
        inBuild.insert(obj);
    }

    struct GridEntry {
        SmartGameObject* obj = nullptr;
        cocos2d::CCRect rect;
    };
    std::vector<GridEntry> entries;
    std::unordered_map<unsigned long long, std::vector<std::size_t>> grid;

    constexpr float kCellInv = 0.01f;
    auto cellOf = [](float value) -> long long {
        return static_cast<long long>(std::floor(value * kCellInv));
    };
    auto cellStart = [cellOf](float value) -> long long {
        return cellOf(value) - 1;
    };
    auto cellEnd = [cellOf](float value) -> long long {
        return cellOf(value) + 1;
    };
    auto cellKey = [](long long cx, long long cy) -> unsigned long long {
        return (static_cast<unsigned long long>(cx) << 32) | static_cast<unsigned int>(cy);
    };

    for (auto* obj : CCArrayExt<GameObject*, false>(editorLayer->m_objects)) {
        if (obj->m_classType != GameObjectClassType::Smart || inBuild.contains(obj)) {
            continue;
        }
        const auto pos = obj->getPosition();
        grid[cellKey(cellOf(pos.x), cellOf(pos.y))].push_back(entries.size());
        entries.push_back({
            static_cast<SmartGameObject*>(obj),
            editorLayer->getObjectRect(obj, false, false),
        });
    }

    std::vector<std::pair<SmartGameObject*, bool>> restore;
    if (entries.empty()) {
        return restore;
    }

    // native checks newly added refs too
    for (unsigned int i = 0; i < buildObjects->count(); ++i) {
        auto* obj = static_cast<SmartGameObject*>(buildObjects->objectAtIndex(i));
        if (obj->m_objectID == 2896 || obj->m_objectID == 2897) {
            obj->determineSlopeDirection();
        }
        const auto offset = GJSmartTemplate::offsetForObject(obj);
        const auto pos = obj->getPosition();
        const cocos2d::CCRect scanRect(
            pos.x + offset.x - 37.5f,
            pos.y + offset.y - 37.5f,
            75.f,
            75.f
        );

        const auto minX = cellStart(scanRect.origin.x);
        const auto maxX = cellEnd(scanRect.origin.x + scanRect.size.width);
        const auto minY = cellStart(scanRect.origin.y);
        const auto maxY = cellEnd(scanRect.origin.y + scanRect.size.height);
        for (auto cx = minX; cx <= maxX; ++cx) {
            for (auto cy = minY; cy <= maxY; ++cy) {
                const auto it = grid.find(cellKey(cx, cy));
                if (it == grid.end()) {
                    continue;
                }
                for (auto index : it->second) {
                    auto& entry = entries[index];
                    if (inBuild.contains(entry.obj) || !scanRect.intersectsRect(entry.rect)) {
                        continue;
                    }
                    inBuild.insert(entry.obj);
                    buildObjects->addObject(entry.obj);
                    restore.emplace_back(entry.obj, entry.obj->m_referenceOnly);
                    entry.obj->m_referenceOnly = true;
                }
            }
        }
    }

    return restore;
}

std::optional<SmartTarget> normalizeSmartBlock(GameObject* obj) {
    if (!isSmartBlockID(obj->m_objectID)) {
        return std::nullopt;
    }
    const auto rot = validRotation(obj);
    if (!rot) {
        return std::nullopt;
    }
    return makeSmartTarget(obj, obj->m_objectID, *rot);
}

std::vector<SmartTarget> recognizeInteriorTargets(CCArray* objects) {
    std::vector<SmartTarget> out;
    out.reserve(objects->count());
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        if (!isInteriorBlockID(obj->m_objectID) ||
            obj->m_isTrigger ||
            !approxSize(obj->m_width, 30.f) ||
            !approxSize(obj->m_height, 30.f)) {
            continue;
        }
        const auto rot = validRotation(obj);
        if (!rot) {
            continue;
        }
        out.push_back(makeSmartTarget(obj, 2895, *rot));
    }

    std::sort(out.begin(), out.end(), lessSmartTarget);
    out.erase(std::unique(out.begin(), out.end(), equalSmartTarget), out.end());
    return out;
}

GJSmartTemplate* getInteriorSmartTemplate() {
    const int id = Mod::get()->getSavedValue<int>(kInteriorTemplateKey, -1);
    if (id < 0) {
        return nullptr;
    }
    auto* templates = GameLevelManager::get()->m_smartTemplates;
    if (!templates) {
        return nullptr;
    }
    for (auto* tpl : CCArrayExt<GJSmartTemplate*, false>(templates)) {
        if (tpl && tpl->m_nameIndex == id) {
            return tpl;
        }
    }
    return nullptr;
}

void setInteriorSmartTemplate(int templateID) {
    Mod::get()->setSavedValue(kInteriorTemplateKey, templateID);
    (void)Mod::get()->saveData();
}

void clearInteriorTemplateIfMatches(int templateID) {
    if (Mod::get()->getSavedValue<int>(kInteriorTemplateKey, -1) == templateID) {
        setInteriorSmartTemplate(-1);
    }
}

std::vector<SmartTarget> recognizeSmartTargets(CCArray* objects) {
    std::vector<SmartTarget> out;
    out.reserve(objects->count());
    for (auto* obj : CCArrayExt<GameObject*, false>(objects)) {
        if (isSmartBlockID(obj->m_objectID) ||
            obj->m_isTrigger ||
            obj->m_isNoTouch ||
            !approxSize(obj->m_height, 30.f)) {
            continue;
        }

        int smartID = 0;
        if (obj->m_objectType == GameObjectType::Solid && approxSize(obj->m_width, 30.f)) {
            smartID = 2895;
        } else if (obj->m_objectType == GameObjectType::Slope && !obj->m_slopeIsHazard) {
            if (approxSize(obj->m_width, 30.f)) {
                smartID = 2896;
            } else if (approxSize(obj->m_width, 60.f)) {
                smartID = 2897;
            }
        }
        if (smartID == 0) {
            continue;
        }

        const auto rot = validRotation(obj);
        if (!rot) {
            continue;
        }
        out.push_back(makeSmartTarget(obj, smartID, *rot));
    }

    std::sort(out.begin(), out.end(), lessSmartTarget);
    out.erase(std::unique(out.begin(), out.end(), equalSmartTarget), out.end());
    return out;
}

bool objectHasGroup(GameObject* obj, int groupID) {
    if (!obj || groupID <= 0 || !obj->m_groups || obj->m_groupCount <= 0) {
        return false;
    }
    const int count = std::min<int>(obj->m_groupCount, static_cast<int>(obj->m_groups->size()));
    for (int i = 0; i < count; ++i) {
        if ((*obj->m_groups)[i] == groupID) {
            return true;
        }
    }
    return false;
}

SmartTarget flipSmartTargetY(const SmartTarget& target, float centerY) {
    const cocos2d::CCPoint pos{target.pos.x, 2.f * centerY - target.pos.y};
    if (target.smartID == 2895) {
        return canonicalizeSmartTarget(2895, pos, 0, false, false);
    }
    const int rot = (360 - target.rotation) % 360;
    return canonicalizeSmartTarget(target.smartID, pos, rot, target.flipX, !target.flipY);
}

Ref<CCArray> expandConnectedStructures(CCArray* selected, CCArray* allObjects) {
    auto out = Ref(CCArray::create());
    if (!selected || !allObjects) {
        return out;
    }

    std::unordered_set<GameObject*> inOut;
    inOut.reserve(selected->count() * 2 + 16);
    for (auto* obj : CCArrayExt<GameObject*, false>(selected)) {
        if (obj && inOut.insert(obj).second) {
            out->addObject(obj);
        }
    }

    struct LayoutNode {
        GameObject* obj = nullptr;
        cocos2d::CCPoint pos;
        float hw = 15.f;
        float hh = 15.f;
    };

    constexpr float kCellSize = 60.f;
    auto cellKey = [](int cx, int cy) -> unsigned long long {
        return (static_cast<unsigned long long>(cx) << 32) | static_cast<unsigned int>(cy);
    };

    std::vector<LayoutNode> nodes;
    std::unordered_map<unsigned long long, std::vector<std::size_t>> grid;
    std::vector<std::size_t> queue;
    std::vector<GameObject*> spikes;

    for (auto* obj : CCArrayExt<GameObject*, false>(allObjects)) {
        if (!obj) {
            continue;
        }
        const auto info = classifyLayoutTarget(obj);
        if (!info) {
            if (obj->m_objectType == GameObjectType::Hazard &&
                !obj->m_isTrigger && !obj->m_isNoTouch &&
                obj->m_width <= 31.f && obj->m_height <= 31.f &&
                validFreeRotation(obj)) {
                spikes.push_back(obj);
            }
            continue;
        }
        const auto [smartID, rot] = *info;
        float hw = 15.f;
        float hh = 15.f;
        if (smartID == 2897) {
            if (rot == 90 || rot == 270) {
                hh = 30.f;
            } else {
                hw = 30.f;
            }
        }
        const auto pos = obj->getPosition();
        const std::size_t idx = nodes.size();
        nodes.push_back({obj, pos, hw, hh});
        grid[cellKey(cellCoord(pos.x, kCellSize), cellCoord(pos.y, kCellSize))].push_back(idx);
        if (inOut.contains(obj)) {
            queue.push_back(idx);
        }
    }

    if (queue.empty()) {
        return out;
    }

    std::vector<bool> visited(nodes.size(), false);
    for (const auto idx : queue) {
        visited[idx] = true;
    }

    auto touches = [](const LayoutNode& a, const LayoutNode& b) {
        const float dx = std::abs(a.pos.x - b.pos.x);
        const float dy = std::abs(a.pos.y - b.pos.y);
        const float sx = a.hw + b.hw;
        const float sy = a.hh + b.hh;
        return (std::abs(dx - sx) <= 1.f && dy < sy - 1.f) ||
            (std::abs(dy - sy) <= 1.f && dx < sx - 1.f) ||
            (dx < sx - 1.f && dy < sy - 1.f);
    };

    for (std::size_t qi = 0; qi < queue.size(); ++qi) {
        const auto& cur = nodes[queue[qi]];
        const int cx = cellCoord(cur.pos.x, kCellSize);
        const int cy = cellCoord(cur.pos.y, kCellSize);
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const auto it = grid.find(cellKey(cx + dx, cy + dy));
                if (it == grid.end()) {
                    continue;
                }
                for (const auto otherIdx : it->second) {
                    if (visited[otherIdx] || !touches(cur, nodes[otherIdx])) {
                        continue;
                    }
                    visited[otherIdx] = true;
                    queue.push_back(otherIdx);
                    if (inOut.insert(nodes[otherIdx].obj).second) {
                        out->addObject(nodes[otherIdx].obj);
                    }
                }
            }
        }
    }

    for (auto* spike : spikes) {
        if (inOut.contains(spike)) {
            continue;
        }
        const auto pos = spike->getPosition();
        const int cx = cellCoord(pos.x, kCellSize);
        const int cy = cellCoord(pos.y, kCellSize);
        bool attached = false;
        for (int dy = -1; dy <= 1 && !attached; ++dy) {
            for (int dx = -1; dx <= 1 && !attached; ++dx) {
                const auto it = grid.find(cellKey(cx + dx, cy + dy));
                if (it == grid.end()) {
                    continue;
                }
                for (const auto idx : it->second) {
                    if (!visited[idx]) {
                        continue;
                    }
                    const auto& n = nodes[idx];
                    const float adx = std::abs(pos.x - n.pos.x);
                    const float ady = std::abs(pos.y - n.pos.y);
                    if ((adx <= n.hw + 1.f && ady <= n.hh + 16.f) ||
                        (ady <= n.hh + 1.f && adx <= n.hw + 16.f)) {
                        inOut.insert(spike);
                        out->addObject(spike);
                        attached = true;
                        break;
                    }
                }
            }
        }
    }

    return out;
}

namespace {
bool g_suppressStructureExpand = false;
}

void setSuppressStructureExpand(bool suppress) {
    g_suppressStructureExpand = suppress;
}

bool isStructureExpandSuppressed() {
    return g_suppressStructureExpand;
}

bool placeSmartBlocks() {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create(tr("stop-playtest-first"), NotificationIcon::Warning)->show();
        return false;
    }

    auto selectedObjects = Ref(editorUI->getSelectedObjects());
    if (selectedObjects->count() == 0 && !Mod::get()->getSettingValue<bool>("entire-level")) {
        Notification::create(tr("select-objects-first"), NotificationIcon::Warning)->show();
        return false;
    }
    auto* sourceObjects = selectedObjects->count() > 0 ? selectedObjects.data() : editorLayer->m_objects;
    const auto targets = recognizeSmartTargets(sourceObjects);
    if (targets.empty()) {
        Notification::create(tr("no-compatible-layout"), NotificationIcon::Warning)->show();
        return false;
    }

    std::vector<bool> exists(targets.size(), false);
    for (auto* obj : CCArrayExt<GameObject*, false>(editorLayer->m_objects)) {
        if (const auto norm = normalizeSmartBlock(obj)) {
            if (static_cast<SmartGameObject*>(obj)->m_referenceOnly) {
                continue;
            }
            if (const auto idx = findSmartTargetIndex(targets, *norm)) {
                exists[*idx] = true;
            }
        }
    }

    std::vector<SmartTarget> missing;
    missing.reserve(targets.size());
    for (std::size_t i = 0; i < targets.size(); ++i) {
        if (!exists[i]) {
            missing.push_back(targets[i]);
        }
    }
    if (missing.empty()) {
        Notification::create(tr("all-smart-blocks-exist"), NotificationIcon::Info)->show();
        return false;
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(serializeSmartTargets(missing), false, false);
    if (!pasted) {
        return false;
    }

    const auto createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount == 0) {
        restoreUndoHistory(priorUndo, priorRedo);
        editorUI->updateButtons();
        Notification::create(tr("could-not-place-smart-blocks"), NotificationIcon::Warning)->show();
        return false;
    }

    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateObjectInfoLabel();

    if (createdCount < missing.size()) {
        Notification::create(
            fmt::format(fmt::runtime(tr("placed-partial-smart-blocks")), createdCount, missing.size()),
            NotificationIcon::Warning
        )->show();
        return false;
    }

    Notification::create(fmt::format(fmt::runtime(tr("placed-smart-blocks")), createdCount), NotificationIcon::Info)->show();
    return true;
}

namespace {

struct PastedBase {
    Ref<CCArray> objects;
    Ref<CCArray> priorUndo;
    Ref<CCArray> priorRedo;
};

std::optional<PastedBase> pasteTemplateBaseObjects() {
    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    if (editorLayer->m_playbackMode != PlaybackMode::Not) {
        Notification::create(tr("stop-playtest-first"), NotificationIcon::Warning)->show();
        return std::nullopt;
    }

    auto saveString = file::readString(
        Mod::get()->getResourcesDir() / "template-base.txt"
    ).unwrapOrDefault();
    const auto expectedCount = static_cast<std::size_t>(std::ranges::count(saveString, ';'));
    if (expectedCount == 0) {
        Notification::create(tr("could-not-load-base"), NotificationIcon::Error)->show();
        return std::nullopt;
    }

    auto priorUndo = Ref(editorLayer->m_undoObjects->shallowCopy());
    auto priorRedo = Ref(editorLayer->m_redoObjects->shallowCopy());

    auto* pasted = editorUI->pasteObjects(std::move(saveString), false, false);
    if (!pasted) {
        return std::nullopt;
    }

    if (pasted->count() == 0) {
        restoreUndoHistory(priorUndo, priorRedo);
        editorUI->updateButtons();
        Notification::create(tr("could-not-paste-base"), NotificationIcon::Warning)->show();
        return std::nullopt;
    }

    const auto winSize = CCDirector::get()->getWinSize();
    const auto screenCenter = CCPoint{
        winSize.width * 0.5f,
        (winSize.height + editorUI->m_toolbarHeight) * 0.5f,
    };
    const auto worldCenter = editorLayer->m_objectLayer->convertToNodeSpace(screenCenter);
    editorUI->repositionObjectsToCenter(pasted, editorUI->getGridSnappedPos(worldCenter), false);

    const auto createdCount = static_cast<std::size_t>(pasted->count());
    if (createdCount < expectedCount) {
        editorLayer->m_buildStats.noteAction();
        editorUI->updateButtons();
        editorUI->updateObjectInfoLabel();
        Notification::create(
            fmt::format(fmt::runtime(tr("pasted-partial-objects")), createdCount, expectedCount),
            NotificationIcon::Warning
        )->show();
        return std::nullopt;
    }

    return PastedBase{
        .objects = Ref(pasted),
        .priorUndo = priorUndo,
        .priorRedo = priorRedo,
    };
}

}

bool pasteTemplateBase() {
    const auto base = pasteTemplateBaseObjects();
    if (!base) {
        return false;
    }

    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateObjectInfoLabel();

    Notification::create(
        fmt::format(fmt::runtime(tr("pasted-template-base")), base->objects->count()),
        NotificationIcon::Info
    )->show();
    return true;
}

bool pasteActiveTemplate() {
    const auto base = pasteTemplateBaseObjects();
    if (!base) {
        return false;
    }

    auto* editorLayer = LevelEditorLayer::get();
    auto* editorUI = EditorUI::get();
    auto* baseUndo = static_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());
    auto extendedTargets = recognizeExtendedTargets(base->objects);

    if (auto* smartTemplate = GameLevelManager::get()->m_smartTemplate) {
        if (smartTemplate->m_prefabArrays && smartTemplate->m_prefabArrays->count() > 0) {
            auto* smartObjects = CCArray::create();
            for (auto* obj : CCArrayExt<GameObject*, false>(base->objects)) {
                if (obj->m_classType == GameObjectClassType::Smart) {
                    smartObjects->addObject(obj);
                }
            }
            editorUI->createSmartObjectsFromTemplate(smartTemplate, smartObjects, false, true, true, false);
            auto* lastUndo = static_cast<UndoObject*>(editorLayer->m_undoObjects->lastObject());
            if (lastUndo && lastUndo != baseUndo) {
                if (lastUndo->m_objects && baseUndo && baseUndo->m_objects) {
                    baseUndo->m_objects->addObjectsFromArray(lastUndo->m_objects);
                }
                if (baseUndo) {
                    Ref<UndoObject> mergedUndo = baseUndo;
                    restoreUndoHistory(base->priorUndo);
                    editorLayer->addToUndoList(mergedUndo, false);
                } else {
                    editorLayer->m_undoObjects->removeLastObject();
                }
            }
        }

        const auto counts = extendedTemplateObjectCounts();
        std::erase_if(extendedTargets, [&](const ExtendedTarget& target) {
            return counts[static_cast<std::size_t>(target.type)] == 0;
        });

        if (!extendedTargets.empty()) {
            auto* extPasted = pasteExtendedDecoration(extendedTargets);
            if (!extPasted) {
                if (baseUndo && baseUndo->m_objects) {
                    removeObjectsWithoutUndo(baseUndo->m_objects);
                }
                restoreUndoHistory(base->priorUndo, base->priorRedo);
                editorUI->updateButtons();
                return false;
            }
            if (baseUndo && baseUndo->m_objects) {
                baseUndo->m_objects->addObjectsFromArray(extPasted);
            }
        }
    }

    if (baseUndo && baseUndo->m_objects) {
        editorUI->deselectAll();
        editorUI->selectObjects(baseUndo->m_objects, true);
    }
    editorLayer->m_buildStats.noteAction();
    editorUI->updateButtons();
    editorUI->updateSelectionUI();
    editorUI->updateObjectInfoLabel();
    return true;
}

}
