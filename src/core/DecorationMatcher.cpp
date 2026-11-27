#include "core/DecorationMatcher.hpp"

#include <algorithm>
#include <array>

namespace autobuild::core {

namespace {

constexpr std::array<std::string_view, 2> kColorKeyIndices = {"155", "156"};
constexpr std::array<std::string_view, 11> kFlexibleStyleKeys = {
    "20", "21", "22", "24", "25", "41", "42", "43", "44", "57", "61"
};

std::string stripSaveKeys(
    std::string_view saveString,
    std::span<std::string_view const> excludedKeys
) {
    std::string out;
    out.reserve(saveString.size());

    std::size_t pos = 0;
    while (pos < saveString.size()) {
        auto const keyEnd = saveString.find(',', pos);
        if (keyEnd == std::string_view::npos) {
            if (!out.empty()) {
                out.push_back(',');
            }
            out.append(saveString.substr(pos));
            break;
        }

        auto const valStart = keyEnd + 1;
        auto const valEnd = saveString.find(',', valStart);
        auto const pairEnd = valEnd == std::string_view::npos
            ? saveString.size()
            : valEnd;
        auto const key = saveString.substr(pos, keyEnd - pos);

        if (std::find(excludedKeys.begin(), excludedKeys.end(), key) == excludedKeys.end()) {
            if (!out.empty()) {
                out.push_back(',');
            }
            out.append(saveString.substr(pos, pairEnd - pos));
        }

        if (valEnd == std::string_view::npos) {
            break;
        }
        pos = valEnd + 1;
    }

    return out;
}

}

std::string stripColorKeyIndices(std::string_view saveString) {
    return stripSaveKeys(saveString, kColorKeyIndices);
}

std::vector<std::uint8_t> findExistingDuplicates(
    std::unordered_map<std::string, ExactMatchBucket>& exactCounts,
    std::span<GeneratedDedupeEntry const> generated
) {
    std::vector<std::uint8_t> matched(generated.size(), 0);
    if (exactCounts.empty() || generated.empty()) {
        return matched;
    }

    bool hasUnmatchedFlexible = false;
    for (std::size_t i = 0; i < generated.size(); ++i) {
        auto const it = exactCounts.find(generated[i].exactKey);
        if (it != exactCounts.end() && it->second.remaining > 0) {
            --(it->second.remaining);
            matched[i] = 1;
        } else if (generated[i].flexibleEligible) {
            hasUnmatchedFlexible = true;
        }
    }

    if (!hasUnmatchedFlexible) {
        return matched;
    }

    std::unordered_map<std::string, std::size_t> flexibleCounts;
    for (auto const& [exactKey, bucket] : exactCounts) {
        if (bucket.remaining > 0 && bucket.flexibleEligible) {
            flexibleCounts[stripSaveKeys(exactKey, kFlexibleStyleKeys)] += bucket.remaining;
        }
    }

    if (flexibleCounts.empty()) {
        return matched;
    }

    for (std::size_t i = 0; i < generated.size(); ++i) {
        if (matched[i] || !generated[i].flexibleEligible) {
            continue;
        }
        auto const it = flexibleCounts.find(
            stripSaveKeys(generated[i].exactKey, kFlexibleStyleKeys)
        );
        if (it != flexibleCounts.end() && it->second > 0) {
            --(it->second);
            matched[i] = 1;
        }
    }

    return matched;
}

}
