#pragma once

#include "bytecode.hpp"

#include <string>

namespace naag {

void runCliDebugger(const std::string& sourcePath,
                    const std::string& sourceText,
                    const BytecodeChunk& chunk);

int runDapServer();

} // namespace naag
