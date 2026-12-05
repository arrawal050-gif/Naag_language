#pragma once

#include "bytecode.hpp"

#include <string>

namespace naag {

class Serializer {
public:
    static void writeToFile(const BytecodeChunk& chunk, const std::string& path);
    static BytecodeChunk readFromFile(const std::string& path);
};

} // namespace naag
