#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace autobuild::core {

std::string stripColorKeyIndices(std::string_view saveString);
[[nodiscard]] std::vector<std::uint8_t> findExistingDuplicates(
    std::unordered_map<std::string, std::size_t>& existingCounts,
    std::span<const std::string> generatedKeys
);

}
