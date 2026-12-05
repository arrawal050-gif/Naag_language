#pragma once

#include <string>
#include <vector>

namespace naag {

struct AutoFixResult {
    bool changed = false;
    std::string fixedSource;
    std::vector<std::string> fixesApplied;
};

AutoFixResult autoFixNaagSource(const std::string& source);

} // namespace naag
