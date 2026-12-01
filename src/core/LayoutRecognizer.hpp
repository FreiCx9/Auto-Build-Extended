#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace autobuild::core {

inline constexpr float kLevelStringGroundYOffset = 90.f;

constexpr float worldYToSaveY(float worldY) {
    return worldY - kLevelStringGroundYOffset;
}

enum class RawObjectKind {
    Solid,
    Slope,
    Other,
};

struct RawLayoutObject {
    int objectID = 0;
    RawObjectKind kind = RawObjectKind::Other;
    bool isNoTouch = false;
    float x = 0.f;
    float y = 0.f;
    float width = 30.f;
    float height = 30.f;
    float rotationX = 0.f;
    float rotationY = 0.f;
    float skewX = 0.f;
    float skewY = 0.f;
    float scaleX = 1.f;
    float scaleY = 1.f;
    bool flipX = false;
    bool flipY = false;
};

struct RecognizedSmartObject {
    int smartObjectID = 2895;
    float worldX = 0.f;
    float worldY = 0.f;
    int rotationDegrees = 0;
    bool flipX = false;
    bool flipY = false;
};

struct LayoutRecognitionStats {
    std::size_t block1x1Count = 0;
    std::size_t slope1x1Count = 0;
    std::size_t slope2x1Count = 0;
    std::size_t skippedObjects = 0;
};

struct LayoutRecognitionResult {
    std::vector<RecognizedSmartObject> objects;
    LayoutRecognitionStats stats{};
};

bool isSmartBlockID(int objectID);
LayoutRecognitionResult recognizeLayout(std::span<const RawLayoutObject> rawObjects);
std::optional<std::size_t> findSmartObjectIndex(
    std::span<const RecognizedSmartObject> sortedRequired,
    const RawLayoutObject& existingRawObject
);
std::vector<RecognizedSmartObject> filterMissingSmartObjects(
    std::span<const RecognizedSmartObject> required,
    std::span<const RawLayoutObject> existingRawObjects,
    std::span<const RecognizedSmartObject> excluded = {}
);
std::string serializeSmartObjects(
    std::span<const RecognizedSmartObject> objects,
    bool referenceOnly = false
);

}
