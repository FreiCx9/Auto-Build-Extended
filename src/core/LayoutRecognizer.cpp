#include "core/LayoutRecognizer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <optional>
#include <tuple>

namespace autobuild::core {

namespace {

constexpr float kSizeTolerance = 0.05f;
constexpr float kScaleTolerance = 0.001f;
constexpr float kRotationTolerance = 0.005f;

struct Orientation {
    int rot = 0;
    bool flipX = false;
    bool flipY = false;
};

bool anglesEquivalent(double a, double b) noexcept {
    return std::abs(std::remainder(a - b, 360.0)) <= kRotationTolerance;
}

std::optional<int> snapOrthogonalRotation(float deg) noexcept {
    for (int angle : {0, 90, 180, 270}) {
        if (anglesEquivalent(deg, angle)) {
            return angle;
        }
    }
    return std::nullopt;
}

bool approxSize(float value, float target) noexcept {
    return std::abs(value - target) <= kSizeTolerance;
}

int computeSlopeDirection(int rot, bool flipX, bool flipY) noexcept {
    bool const isVertical = (rot == 90 || rot == 270);
    bool const swapFlips = (rot == 180 || rot == 270);
    bool const fx = flipX ^ swapFlips;
    bool const fy = flipY ^ swapFlips;
    if (!isVertical) {
        if (!fx && !fy) return 0;
        if (!fx && fy) return 1;
        if (fx && !fy) return 2;
        return 3;
    }
    if (!fx && !fy) return 4;
    if (fx && fy) return 5;
    if (fx && !fy) return 6;
    return 7;
}

Orientation slope1x1Orientation(int rot, bool flipX, bool flipY) noexcept {
    constexpr std::array<Orientation, 8> kTable{{
        {0, false, false},
        {270, false, false},
        {90, false, false},
        {180, false, false},
        {90, false, false},
        {270, false, false},
        {180, false, false},
        {0, false, false},
    }};
    return kTable[static_cast<std::size_t>(computeSlopeDirection(rot, flipX, flipY))];
}

Orientation slope2x1Orientation(int rot, bool flipX, bool flipY) noexcept {
    constexpr std::array<Orientation, 8> kTable{{
        {0, false, false},
        {0, false, true},
        {0, true, false},
        {180, false, false},
        {90, false, false},
        {270, false, false},
        {90, true, false},
        {90, false, true},
    }};
    return kTable[static_cast<std::size_t>(computeSlopeDirection(rot, flipX, flipY))];
}

std::optional<int> snapValidRotation(RawLayoutObject const& raw) noexcept {
    if (!std::isfinite(raw.x) ||
        !std::isfinite(raw.y) ||
        !(std::abs(raw.skewX) <= kRotationTolerance) ||
        !(std::abs(raw.skewY) <= kRotationTolerance) ||
        !(std::abs(raw.scaleX - 1.f) <= kScaleTolerance) ||
        !(std::abs(raw.scaleY - 1.f) <= kScaleTolerance)) {
        return std::nullopt;
    }

    auto const rot = snapOrthogonalRotation(raw.rotationX);
    if (!rot || !anglesEquivalent(raw.rotationY, *rot) || !anglesEquivalent(raw.rotationX, raw.rotationY)) {
        return std::nullopt;
    }
    return rot;
}

RecognizedSmartObject canonicalSmartObject(
    RawLayoutObject const& raw,
    int smartObjectID,
    int rot
) noexcept {
    RecognizedSmartObject out;
    out.smartObjectID = smartObjectID;
    out.worldX = raw.x;
    out.worldY = raw.y;

    if (smartObjectID == 2896) {
        auto const orient = slope1x1Orientation(rot, raw.flipX, raw.flipY);
        out.rotationDegrees = orient.rot;
        out.flipX = orient.flipX;
        out.flipY = orient.flipY;
    } else if (smartObjectID == 2897) {
        auto const orient = slope2x1Orientation(rot, raw.flipX, raw.flipY);
        out.rotationDegrees = orient.rot;
        out.flipX = orient.flipX;
        out.flipY = orient.flipY;
    }
    return out;
}

std::optional<RecognizedSmartObject> normalizeSmartObject(RawLayoutObject const& raw) noexcept {
    if (!isSmartBlockID(raw.objectID)) {
        return std::nullopt;
    }
    auto const rot = snapValidRotation(raw);
    if (!rot) {
        return std::nullopt;
    }
    return canonicalSmartObject(raw, raw.objectID, *rot);
}

std::optional<RecognizedSmartObject> recognizeLayoutObject(RawLayoutObject const& raw) noexcept {
    if (raw.objectID <= 0 ||
        isSmartBlockID(raw.objectID) ||
        (raw.kind != RawObjectKind::Solid && raw.kind != RawObjectKind::Slope) ||
        raw.isNoTouch) {
        return std::nullopt;
    }

    auto const rot = snapValidRotation(raw);
    if (!rot) {
        return std::nullopt;
    }

    int smartObjectID = 0;
    if (raw.kind == RawObjectKind::Solid) {
        if (!approxSize(raw.width, 30.f) || !approxSize(raw.height, 30.f)) {
            return std::nullopt;
        }
        smartObjectID = 2895;
    } else if (approxSize(raw.width, 30.f) && approxSize(raw.height, 30.f)) {
        smartObjectID = 2896;
    } else if (approxSize(raw.width, 60.f) && approxSize(raw.height, 30.f)) {
        smartObjectID = 2897;
    } else {
        return std::nullopt;
    }

    return canonicalSmartObject(raw, smartObjectID, *rot);
}

auto smartObjectKey(RecognizedSmartObject const& obj) noexcept {
    return std::tuple{
        worldYToSaveY(obj.worldY),
        obj.worldX,
        obj.smartObjectID,
        obj.rotationDegrees,
        obj.flipX,
        obj.flipY
    };
}

bool lessSmartObject(RecognizedSmartObject const& a, RecognizedSmartObject const& b) noexcept {
    return smartObjectKey(a) < smartObjectKey(b);
}

}

bool isSmartBlockID(int objectID) noexcept {
    return objectID == 2895 || objectID == 2896 || objectID == 2897;
}

LayoutRecognitionResult recognizeLayout(std::span<RawLayoutObject const> rawObjects) {
    LayoutRecognitionResult result;

    std::vector<RecognizedSmartObject> candidates;
    candidates.reserve(rawObjects.size());

    for (auto const& raw : rawObjects) {
        if (auto const out = recognizeLayoutObject(raw)) {
            candidates.push_back(*out);
        } else {
            ++result.stats.skippedObjects;
        }
    }

    std::sort(candidates.begin(), candidates.end(), lessSmartObject);

    result.objects.reserve(candidates.size());
    for (auto const& cand : candidates) {
        if (!result.objects.empty() && smartObjectKey(cand) == smartObjectKey(result.objects.back())) {
            ++result.stats.skippedObjects;
            continue;
        }

        result.objects.push_back(cand);
        switch (cand.smartObjectID) {
        case 2895: ++result.stats.block1x1Count; break;
        case 2896: ++result.stats.slope1x1Count; break;
        case 2897: ++result.stats.slope2x1Count; break;
        }
    }

    return result;
}

std::optional<std::size_t> findRecognizedSmartObjectIndex(
    std::span<RecognizedSmartObject const> sortedRequired,
    RawLayoutObject const& existingRawObject
) {
    auto const normalized = normalizeSmartObject(existingRawObject);
    if (!normalized) {
        return std::nullopt;
    }
    auto const it = std::lower_bound(
        sortedRequired.begin(),
        sortedRequired.end(),
        *normalized,
        lessSmartObject
    );
    if (it == sortedRequired.end() || lessSmartObject(*normalized, *it)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(sortedRequired.begin(), it));
}

std::vector<RecognizedSmartObject> filterMissingSmartObjects(
    std::span<RecognizedSmartObject const> required,
    std::span<RawLayoutObject const> existingRawObjects
) {
    std::vector<RecognizedSmartObject> existing;
    existing.reserve(existingRawObjects.size());

    for (auto const& raw : existingRawObjects) {
        if (auto const normalized = normalizeSmartObject(raw)) {
            existing.push_back(*normalized);
        }
    }

    std::sort(existing.begin(), existing.end(), lessSmartObject);

    std::vector<RecognizedSmartObject> missing;
    missing.reserve(required.size());
    for (auto const& obj : required) {
        if (!std::binary_search(existing.begin(), existing.end(), obj, lessSmartObject)) {
            missing.push_back(obj);
        }
    }
    return missing;
}

std::string serializeSmartObjects(std::span<RecognizedSmartObject const> objects) {
    std::string out;
    out.reserve(objects.size() * 32);

    auto inserter = std::back_inserter(out);
    for (auto const& obj : objects) {
        std::format_to(
            inserter,
            "1,{},2,{},3,{}",
            obj.smartObjectID,
            obj.worldX,
            worldYToSaveY(obj.worldY)
        );
        if (obj.flipX) {
            out += ",4,1";
        }
        if (obj.flipY) {
            out += ",5,1";
        }
        if (obj.rotationDegrees != 0) {
            std::format_to(inserter, ",6,{}", obj.rotationDegrees);
        }
        out += ';';
    }

    return out;
}

}
