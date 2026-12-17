#include "utils/ObjectString.hpp"

#include <Geode/utils/general.hpp>
#include <Geode/utils/string.hpp>
#include <fmt/format.h>

#include <cstddef>
#include <vector>

using namespace geode::prelude;

namespace autobuild {

std::string stripColorKeys(std::string_view saveString, bool stripChannelIDs) {
    if (saveString.ends_with(';')) {
        saveString.remove_suffix(1);
    }

    const auto parts = string::splitView(saveString, ',');
    std::vector<std::string_view> kept;
    kept.reserve(parts.size());

    for (std::size_t i = 0; i + 1 < parts.size(); i += 2) {
        // color indices aren't always the same after saving
        if (parts[i] == "155" || parts[i] == "156") {
            continue;
        }
        if (stripChannelIDs && (parts[i] == "21" || parts[i] == "22")) {
            continue;
        }
        kept.push_back(parts[i]);
        kept.push_back(parts[i + 1]);
    }

    return string::join(kept, ",");
}

std::optional<std::string> shiftObjectString(
    std::string_view saveString,
    float deltaX,
    float deltaY
) {
    if (saveString.ends_with(';')) {
        saveString.remove_suffix(1);
    }

    auto parts = string::splitView(saveString, ',');
    if (parts.size() < 6) {
        return std::nullopt;
    }

    const auto xRes = numFromString<float>(parts[3]);
    const auto yRes = numFromString<float>(parts[5]);

    if (!xRes || !yRes) {
        return std::nullopt;
    }

    // id and pos are always saved first
    const auto newX = fmt::format("{}", xRes.unwrap() + deltaX);
    const auto newY = fmt::format("{}", yRes.unwrap() + deltaY);
    parts[3] = newX;
    parts[5] = newY;

    return string::join(parts, ",") + ';';
}

}
