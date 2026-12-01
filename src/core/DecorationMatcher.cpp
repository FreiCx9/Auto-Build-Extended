#include "core/DecorationMatcher.hpp"

namespace autobuild::core {

std::string stripColorKeyIndices(std::string_view saveString) {
    std::string out;
    out.reserve(saveString.size());

    std::size_t pos = 0;
    while (pos < saveString.size()) {
        const auto keyEnd = saveString.find(',', pos);
        if (keyEnd == std::string_view::npos) {
            if (!out.empty()) {
                out.push_back(',');
            }
            out.append(saveString.substr(pos));
            break;
        }

        const auto valStart = keyEnd + 1;
        const auto valEnd = saveString.find(',', valStart);
        const auto pairEnd = valEnd == std::string_view::npos
            ? saveString.size()
            : valEnd;
        const auto key = saveString.substr(pos, keyEnd - pos);

        // these color indices can change after saving
        if (key != "155" && key != "156") {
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

std::vector<std::uint8_t> findExistingDuplicates(
    std::unordered_map<std::string, std::size_t>& existingCounts,
    std::span<const std::string> generatedKeys
) {
    std::vector<std::uint8_t> matched(generatedKeys.size(), 0);
    if (existingCounts.empty() || generatedKeys.empty()) {
        return matched;
    }

    for (std::size_t i = 0; i < generatedKeys.size(); ++i) {
        const auto it = existingCounts.find(generatedKeys[i]);
        if (it != existingCounts.end() && it->second > 0) {
            --(it->second);
            matched[i] = 1;
        }
    }

    return matched;
}

}
