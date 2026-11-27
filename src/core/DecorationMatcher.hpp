#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace autobuild::core {

struct ExactMatchBucket {
    std::size_t remaining = 0;
    bool flexibleEligible = false;
};

struct GeneratedDedupeEntry {
    std::string exactKey;
    bool flexibleEligible = false;
};

[[nodiscard]] std::string stripColorKeyIndices(std::string_view saveString);
[[nodiscard]] std::vector<std::uint8_t> findExistingDuplicates(
    std::unordered_map<std::string, ExactMatchBucket>& exactCounts,
    std::span<GeneratedDedupeEntry const> generated
);

}
