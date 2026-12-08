cmake_minimum_required(VERSION 3.16)
project(naag_language VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NAAG_BUILD_STUDIO "Build Win32 Naag Studio IDE on Windows" ON)

set(NVM_SOURCES
    src/autofix.cpp
    src/compiler.cpp
    src/dap.cpp
    src/lexer.cpp
    src/main.cpp
    src/native_crypto.cpp
    src/native_registry.cpp
    src/pkg.cpp
    src/platform.cpp
    src/serializer.cpp
    src/stdlib.cpp
    src/vm.cpp
    third_party/monocypher/monocypher.c
    third_party/monocypher/monocypher-ed25519.c
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)

add_executable(nvm ${NVM_SOURCES})
target_include_directories(nvm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/monocypher
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz
)

if(MSVC)
    target_compile_options(nvm PRIVATE /W4 /permissive-)
else()
    target_compile_options(nvm PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    target_link_libraries(nvm PRIVATE ws2_32 gdi32 user32 winhttp winmm bcrypt advapi32)
else()
    find_package(Threads REQUIRED)
    find_package(CURL REQUIRED)
    if(APPLE)
        target_link_libraries(nvm PRIVATE Threads::Threads CURL::libcurl ${CMAKE_DL_LIBS})
    else()
        find_package(OpenSSL REQUIRED)
        target_link_libraries(nvm PRIVATE Threads::Threads CURL::libcurl OpenSSL::Crypto ${CMAKE_DL_LIBS})
    endif()
endif()

if(WIN32 AND NAAG_BUILD_STUDIO AND MINGW)
    add_executable(naag_idle WIN32 src/naag_idle.cpp src/studio_beginner.cpp src/naag_idle.rc)
    target_include_directories(naag_idle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(naag_idle PRIVATE comdlg32 gdi32 user32 shell32 ole32 oleacc uuid)
endif()
