#include "platform.hpp"

#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace naag {
namespace platform {

const char* platformName() {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

LibHandle loadDynamicLibrary(const std::string& path, std::string& errOut) {
    errOut.clear();
#ifdef _WIN32
    HMODULE mod = LoadLibraryA(path.c_str());
    if (!mod) {
        errOut = "LoadLibraryA failed (code " + std::to_string(GetLastError()) + ") for: " + path;
        return nullptr;
    }
    return reinterpret_cast<LibHandle>(mod);
#else
    dlerror();
    void* mod = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!mod) {
        const char* e = dlerror();
        errOut = e ? std::string(e) : ("dlopen failed for: " + path);
        return nullptr;
    }
    return mod;
#endif
}

void* getSymbolAddress(LibHandle handle, const std::string& symbol, std::string& errOut) {
    errOut.clear();
    if (!handle) {
        errOut = "Null library handle.";
        return nullptr;
    }
#ifdef _WIN32
    FARPROC sym = GetProcAddress(reinterpret_cast<HMODULE>(handle), symbol.c_str());
    if (!sym) {
        errOut = "Symbol '" + symbol + "' not found (code " + std::to_string(GetLastError()) + ").";
        return nullptr;
    }
    return reinterpret_cast<void*>(sym);
#else
    dlerror();
    void* sym = dlsym(handle, symbol.c_str());
    const char* e = dlerror();
    if (e != nullptr || !sym) {
        errOut = e ? std::string(e) : ("Symbol '" + symbol + "' not found.");
        return nullptr;
    }
    return sym;
#endif
}

void unloadDynamicLibrary(LibHandle handle) {
    if (!handle) return;
#ifdef _WIN32
    FreeLibrary(reinterpret_cast<HMODULE>(handle));
#else
    dlclose(handle);
#endif
}

void clearConsole() {
#ifdef _WIN32
    std::system("cls");
#else
    std::cout << "\033[2J\033[H" << std::flush;
#endif
}

} // namespace platform
} // namespace naag
