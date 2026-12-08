#pragma once

#include <string>

namespace naag {
namespace platform {

using LibHandle = void*;

const char* platformName();
LibHandle loadDynamicLibrary(const std::string& path, std::string& errOut);
void* getSymbolAddress(LibHandle handle, const std::string& symbol, std::string& errOut);
void unloadDynamicLibrary(LibHandle handle);
void clearConsole();

} // namespace platform
} // namespace naag
