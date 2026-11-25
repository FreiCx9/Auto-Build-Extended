#include "core/LayoutRecognizer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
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

}

bool isSmartBlockID(int objectID) noexcept {
    return objectID == 2895 || objectID == 2896 || objectID == 2897;
}

LayoutRecognitionResult recognizeLayout(std::span<RawLayoutObject const> rawObjects) {
    LayoutRecognitionResult result;

    std::vector<RecognizedSmartObject> candidates;
    candidates.reserve(rawObjects.size());

    for (auto const& raw : rawObjects) {
        if (raw.objectID <= 0 ||
            isSmartBlockID(raw.objectID) ||
            (raw.kind != RawObjectKind::Solid && raw.kind != RawObjectKind::Slope) ||
            raw.isNoTouch) {
            ++result.stats.skippedObjects;
            continue;
        }
        if (!std::isfinite(raw.x) ||
            !std::isfinite(raw.y) ||
            !(std::abs(raw.skewX) <= kRotationTolerance) ||
            !(std::abs(raw.skewY) <= kRotationTolerance) ||
            !(std::abs(raw.scaleX - 1.f) <= kScaleTolerance) ||
            !(std::abs(raw.scaleY - 1.f) <= kScaleTolerance)) {
            ++result.stats.skippedObjects;
            continue;
        }

        auto const rot = snapOrthogonalRotation(raw.rotationX);
        if (!rot || !anglesEquivalent(raw.rotationY, *rot) || !anglesEquivalent(raw.rotationX, raw.rotationY)) {
            ++result.stats.skippedObjects;
            continue;
        }

        RecognizedSmartObject out;
        out.worldX = raw.x;
        out.worldY = raw.y;

        if (raw.kind == RawObjectKind::Solid) {
            if (!approxSize(raw.width, 30.f) || !approxSize(raw.height, 30.f)) {
                ++result.stats.skippedObjects;
                continue;
            }
            out.smartObjectID = 2895;
        } else {
            if (approxSize(raw.width, 30.f) && approxSize(raw.height, 30.f)) {
                auto const orient = slope1x1Orientation(*rot, raw.flipX, raw.flipY);
                out.smartObjectID = 2896;
                out.rotationDegrees = orient.rot;
                out.flipX = orient.flipX;
                out.flipY = orient.flipY;
            } else if (approxSize(raw.width, 60.f) && approxSize(raw.height, 30.f)) {
                auto const orient = slope2x1Orientation(*rot, raw.flipX, raw.flipY);
                out.smartObjectID = 2897;
                out.rotationDegrees = orient.rot;
                out.flipX = orient.flipX;
                out.flipY = orient.flipY;
            } else {
                ++result.stats.skippedObjects;
                continue;
            }
        }

        candidates.push_back(out);
    }

    std::sort(candidates.begin(), candidates.end(), [](RecognizedSmartObject const& a, RecognizedSmartObject const& b) {
        return std::tie(a.worldY, a.worldX, a.smartObjectID, a.rotationDegrees, a.flipX, a.flipY)
            < std::tie(b.worldY, b.worldX, b.smartObjectID, b.rotationDegrees, b.flipX, b.flipY);
    });

    result.objects.reserve(candidates.size());
    for (auto const& cand : candidates) {
        if (!result.objects.empty()) {
            auto const& prev = result.objects.back();
            if (cand.smartObjectID == prev.smartObjectID &&
                cand.worldX == prev.worldX &&
                cand.worldY == prev.worldY &&
                cand.rotationDegrees == prev.rotationDegrees &&
                cand.flipX == prev.flipX &&
                cand.flipY == prev.flipY) {
                ++result.stats.skippedObjects;
                continue;
            }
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

}
