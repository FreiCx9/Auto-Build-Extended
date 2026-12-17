#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace autobuild {

inline constexpr float worldYToSaveY(float worldY) {
    return worldY - 90.f;
}

std::string stripColorKeys(std::string_view saveString, bool stripChannelIDs = false);
std::optional<std::string> shiftObjectString(
    std::string_view saveString,
    float deltaX,
    float deltaY
);

}
