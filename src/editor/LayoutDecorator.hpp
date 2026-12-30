#pragma once

#include <cstddef>

namespace autobuild {

struct DecorateResult {
    bool decorated = false;
    std::size_t confirmCount = 0;
};

DecorateResult decorateEditorLayout(
    bool ignoreWarning = false,
    bool remapColors = false,
    bool flipY = false,
    int flipYGroup = 0
);

}
