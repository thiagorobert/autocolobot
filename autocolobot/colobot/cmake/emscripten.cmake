##
# Autocolobot: web build (Emscripten). Included from the top CMakeLists.txt when EMSCRIPTEN is set
# (emcmake cmake ...). Native builds never read this file. See autocolobot/web/README.md.
#
# What changes for the web:
#  - libraries come from Emscripten ports (SDL2, SDL2_image png, SDL2_ttf, libpng, zlib, Boost
#    headers) instead of find_package(); PhysFS is built from source (FetchContent);
#  - Boost.Filesystem is replaced by std::filesystem (common/filesystem.h), so the web build is C++17;
#  - sound through the page's Web Audio mixer (src/sound/websound; OPENAL_SOUND=OFF, libsndfile stubbed in
#    lib/webstubs), no translations (no po/;
#    gettext() is musl's built-in, which returns the English msgid), no desktop files;
#  - CBot is a static library; C++ exceptions are native wasm exceptions (-fwasm-exceptions);
#  - only the GL 3.3 device is built (WebGL 2); the gl14/gl21 devices are left out.
##

message(STATUS "Autocolobot web build (Emscripten ${EMSCRIPTEN_VERSION})")

# Forced options (option() keeps an existing cache value, so these win).
set(OPENAL_SOUND OFF CACHE BOOL "Build OpenAL sound support" FORCE)
set(CBOT_STATIC ON CACHE BOOL "Build CBot as static libary" FORCE)
set(DESKTOP OFF CACHE BOOL "Generate desktop files, manpages, etc" FORCE)
set(TESTS OFF CACHE BOOL "Build tests" FORCE)
set(TOOLS OFF CACHE BOOL "Build tool programs" FORCE)

# Compile flags. Emscripten's em++ is Clang: replace the Clang flags of the top CMakeLists.txt.
# C++17 for std::filesystem. Warnings stay warnings: new compiler, third-party port headers.
set(NORMAL_CXX_FLAGS "-std=gnu++17 -Wall -Wold-style-cast -Wmissing-prototypes -Wno-deprecated-declarations")
set(RELEASE_CXX_FLAGS "-O2")
set(DEBUG_CXX_FLAGS "-g -O0")

# Ports: the same flags on compile (headers) and link (libraries). Exceptions: native wasm EH.
set(WEB_PORT_FLAGS "--use-port=sdl2 --use-port=sdl2_image:formats=png --use-port=sdl2_ttf --use-port=libpng --use-port=zlib --use-port=boost_headers")
set(WEB_COMMON_FLAGS "${WEB_PORT_FLAGS} -fwasm-exceptions")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${WEB_COMMON_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${WEB_COMMON_FLAGS}")

# Link flags shared by both web executables (colobot = browser, colobot-node = headless under Node;
# see src/CMakeLists.txt for the per-target flags).
#  - WebGL 2 only (the GL 3.3 device). No FULL_ES3: the device maps no buffers and uses no client-side arrays, and with it
#    Emscripten asks WebGL for the element buffer (getParameter) on every glBindVertexArray, ~300 times per frame.
#  - Memory: a native headless Volcano game is ~380 MB RSS, the wasm one ~200 MB; start at 256 MB, grow.
#  - CBOT and the level parser recurse; the default 64 KB stack is too small.
set(WEB_LINK_FLAGS "${WEB_COMMON_FLAGS} -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2")
set(WEB_LINK_FLAGS "${WEB_LINK_FLAGS} -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=2GB -sSTACK_SIZE=4MB")
set(WEB_LINK_FLAGS "${WEB_LINK_FLAGS} -sEXPORTED_RUNTIME_METHODS=FS,ENV,ccall")
# ACWEB_PROFILING=1 in the environment at configure time: keep the C++ function names in the .wasm, so a browser's
# CPU profile (capture.mjs --cpu-profile) names them. About 1 MB more on the wire: not for a published build.
if(DEFINED ENV{ACWEB_PROFILING})
    set(WEB_LINK_FLAGS "${WEB_LINK_FLAGS} --profiling-funcs")
endif()
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} ${WEB_LINK_FLAGS}")

# Port headers live in the Emscripten sysroot (the ports install them there).
set(SDL2_INCLUDE_DIR ${EMSCRIPTEN_SYSROOT}/include/SDL2)
set(SDL2_IMAGE_INCLUDE_DIR ${EMSCRIPTEN_SYSROOT}/include/SDL2)
set(SDL2_TTF_INCLUDE_DIR ${EMSCRIPTEN_SYSROOT}/include/SDL2)
set(PNG_INCLUDE_DIRS ${EMSCRIPTEN_SYSROOT}/include)
set(GLEW_INCLUDE_PATH ${EMSCRIPTEN_SYSROOT}/include)   # Emscripten's GLEW emulation
set(Boost_INCLUDE_DIRS ${EMSCRIPTEN_SYSROOT}/include)  # boost_headers port (1.83, header-only)
set(LIBSNDFILE_INCLUDE_DIR ${colobot_SOURCE_DIR}/lib/webstubs)
# Libraries are linked by the --use-port flags; GL, GLEW and gettext come from the Emscripten runtime.
set(SDL2_LIBRARY "")
set(SDL2_IMAGE_LIBRARY "")
set(SDL2_TTF_LIBRARY "")
set(OPENGL_LIBRARY "")
set(PNG_LIBRARIES "")
set(GLEW_LIBRARY "")
set(Boost_LIBRARIES "")
set(LIBSNDFILE_LIBRARY "")

# PhysFS 3.2.0 from source (no Emscripten port). Plain directories only: no archivers.
# Offline: cmake -DFETCHCONTENT_SOURCE_DIR_PHYSFS=/path/to/physfs-release-3.2.0
set(PHYSFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(PHYSFS_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
foreach(_arc ZIP 7Z GRP WAD HOG MVL QPAK SLB ISO9660 VDF)
    set(PHYSFS_ARCHIVE_${_arc} OFF CACHE BOOL "" FORCE)
endforeach()
include(FetchContent)
FetchContent_Declare(physfs
    URL https://github.com/icculus/physfs/archive/refs/tags/release-3.2.0.tar.gz
    URL_HASH SHA256=1991500eaeb8d5325e3a8361847ff3bf8e03ec89252b7915e1f25b3f8ab5d560)
FetchContent_MakeAvailable(physfs)
set(PHYSFS_INCLUDE_PATH ${physfs_SOURCE_DIR}/src)
set(PHYSFS_LIBRARY physfs-static)
