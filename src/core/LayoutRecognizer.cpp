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

bool approxSize(float value, float target) {
    return std::abs(value - target) <= kSizeTolerance;
}

int computeSlopeDirection(int rot, bool flipX, bool flipY) {
    const bool isVertical = (rot == 90 || rot == 270);
    const bool swapFlips = (rot == 180 || rot == 270);
    const bool fx = flipX ^ swapFlips;
    const bool fy = flipY ^ swapFlips;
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

int slope1x1Rotation(int rot, bool flipX, bool flipY) {
    constexpr std::array<int, 8> kTable{0, 270, 90, 180, 90, 270, 180, 0};
    return kTable[static_cast<std::size_t>(computeSlopeDirection(rot, flipX, flipY))];
}

Orientation slope2x1Orientation(int rot, bool flipX, bool flipY) {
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

std::optional<int> snapValidRotation(const RawLayoutObject& raw) {
    if (!std::isfinite(raw.x) ||
        !std::isfinite(raw.y) ||
        !(std::abs(raw.skewX) <= kRotationTolerance) ||
        !(std::abs(raw.skewY) <= kRotationTolerance) ||
        !(std::abs(raw.scaleX - 1.f) <= kScaleTolerance) ||
        !(std::abs(raw.scaleY - 1.f) <= kScaleTolerance)) {
        return std::nullopt;
    }

    const auto rot = snapOrthogonalRotation(raw.rotationX);
    if (!rot || !anglesEquivalent(raw.rotationY, *rot) || !anglesEquivalent(raw.rotationX, raw.rotationY)) {
        return std::nullopt;
    }
    return rot;
}

RecognizedSmartObject canonicalSmartObject(
    const RawLayoutObject& raw,
    int smartObjectID,
    int rot
) {
    RecognizedSmartObject out;
    out.smartObjectID = smartObjectID;
    out.worldX = raw.x;
    out.worldY = raw.y;

    if (smartObjectID == 2896) {
        out.rotationDegrees = slope1x1Rotation(rot, raw.flipX, raw.flipY);
    } else if (smartObjectID == 2897) {
        const auto orient = slope2x1Orientation(rot, raw.flipX, raw.flipY);
        out.rotationDegrees = orient.rot;
        out.flipX = orient.flipX;
        out.flipY = orient.flipY;
    }
    return out;
}

std::optional<RecognizedSmartObject> normalizeSmartObject(const RawLayoutObject& raw) {
    if (!isSmartBlockID(raw.objectID)) {
        return std::nullopt;
    }
    const auto rot = snapValidRotation(raw);
    if (!rot) {
        return std::nullopt;
    }
    return canonicalSmartObject(raw, raw.objectID, *rot);
}

std::optional<RecognizedSmartObject> recognizeLayoutObject(const RawLayoutObject& raw) {
    if (raw.objectID <= 0 ||
        isSmartBlockID(raw.objectID) ||
        (raw.kind != RawObjectKind::Solid && raw.kind != RawObjectKind::Slope) ||
        raw.isNoTouch) {
        return std::nullopt;
    }

    const auto rot = snapValidRotation(raw);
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

auto smartObjectKey(const RecognizedSmartObject& obj) {
    return std::tuple{
        worldYToSaveY(obj.worldY),
        obj.worldX,
        obj.smartObjectID,
        obj.rotationDegrees,
        obj.flipX,
        obj.flipY
    };
}

bool lessSmartObject(const RecognizedSmartObject& a, const RecognizedSmartObject& b) {
    return smartObjectKey(a) < smartObjectKey(b);
}

bool equalSmartObject(const RecognizedSmartObject& a, const RecognizedSmartObject& b) {
    return smartObjectKey(a) == smartObjectKey(b);
}

}

bool isSmartBlockID(int objectID) {
    return objectID == 2895 || objectID == 2896 || objectID == 2897;
}

LayoutRecognitionResult recognizeLayout(std::span<const RawLayoutObject> rawObjects) {
    LayoutRecognitionResult result;
    result.objects.reserve(rawObjects.size());

    for (const auto& raw : rawObjects) {
        if (const auto out = recognizeLayoutObject(raw)) {
            result.objects.push_back(*out);
        } else {
            ++result.stats.skippedObjects;
        }
    }

    std::sort(result.objects.begin(), result.objects.end(), lessSmartObject);
    const auto uniqueEnd = std::unique(result.objects.begin(), result.objects.end(), equalSmartObject);
    result.stats.skippedObjects += static_cast<std::size_t>(std::distance(uniqueEnd, result.objects.end()));
    result.objects.erase(uniqueEnd, result.objects.end());

    for (const auto& obj : result.objects) {
        switch (obj.smartObjectID) {
        case 2895: ++result.stats.block1x1Count; break;
        case 2896: ++result.stats.slope1x1Count; break;
        case 2897: ++result.stats.slope2x1Count; break;
        }
    }

    return result;
}

std::optional<std::size_t> findSmartObjectIndex(
    std::span<const RecognizedSmartObject> sortedRequired,
    const RawLayoutObject& existingRawObject
) {
    const auto normalized = normalizeSmartObject(existingRawObject);
    if (!normalized) {
        return std::nullopt;
    }
    const auto it = std::lower_bound(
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
    std::span<const RecognizedSmartObject> required,
    std::span<const RawLayoutObject> existingRawObjects,
    std::span<const RecognizedSmartObject> excluded
) {
    std::vector<RecognizedSmartObject> existing;
    existing.reserve(excluded.size() + existingRawObjects.size());
    existing.insert(existing.end(), excluded.begin(), excluded.end());

    for (const auto& raw : existingRawObjects) {
        if (const auto normalized = normalizeSmartObject(raw)) {
            existing.push_back(*normalized);
        }
    }

    std::sort(existing.begin(), existing.end(), lessSmartObject);

    std::vector<RecognizedSmartObject> missing;
    missing.reserve(required.size());
    for (const auto& obj : required) {
        if (!std::binary_search(existing.begin(), existing.end(), obj, lessSmartObject)) {
            missing.push_back(obj);
        }
    }
    return missing;
}

std::string serializeSmartObjects(
    std::span<const RecognizedSmartObject> objects,
    bool referenceOnly
) {
    std::string out;
    out.reserve(objects.size() * (referenceOnly ? 38 : 32));

    auto inserter = std::back_inserter(out);
    for (const auto& obj : objects) {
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
        if (referenceOnly) {
            out += ",157,1";
        }
        out += ';';
    }

    return out;
}

}
