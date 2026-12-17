cmake_minimum_required(VERSION 3.16)
project(godot_extended_images LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT DEFINED GODOTCPP_PLATFORM)
    if(WIN32)
        set(GODOTCPP_PLATFORM "windows")
    elseif(APPLE)
        set(GODOTCPP_PLATFORM "macos")
    else()
        set(GODOTCPP_PLATFORM "linux")
    endif()
endif()

if(NOT DEFINED AVIF_GDEXTENSION_TARGET)
    string(TOLOWER "${CMAKE_BUILD_TYPE}" _bt_lower)
    if(_bt_lower STREQUAL "debug" OR _bt_lower STREQUAL "relwithdebinfo")
        set(AVIF_GDEXTENSION_TARGET "template_debug")
    else()
        set(AVIF_GDEXTENSION_TARGET "template_release")
    endif()
endif()

if(NOT DEFINED AVIF_GDEXTENSION_ARCH)
    set(AVIF_GDEXTENSION_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    if(AVIF_GDEXTENSION_ARCH STREQUAL "AMD64" OR AVIF_GDEXTENSION_ARCH STREQUAL "x86")
        set(AVIF_GDEXTENSION_ARCH "x86_64")
    elseif(AVIF_GDEXTENSION_ARCH STREQUAL "aarch64")
        set(AVIF_GDEXTENSION_ARCH "arm64")
    endif()
endif()

message(STATUS "godot-extended-images: platform=${GODOTCPP_PLATFORM} target=${AVIF_GDEXTENSION_TARGET} arch=${AVIF_GDEXTENSION_ARCH}")

# ─── glibc compatibility (Linux) ────────────────────────────────────────────
# The release .so must load on Debian 11 / Ubuntu 20.04 (glibc 2.31), not just
# on the CI runner's newer glibc. Compiling against glibc >= 2.32 headers
# silently adds versioned references (pthread_create@GLIBC_2.34,
# __libc_single_threaded@GLIBC_2.32, arc4random@GLIBC_2.36 …) that make the
# .so fail to load on older hosts with a generic "undefined symbol" error
# from the dynamic loader. Two-part fix, both no-ops on non-Linux:
#   1) src/glibc_compat.c is linked FIRST into the extension and provides
#      weak definitions for symbols that do not exist in 2.31 at all
#      (arc4random, __isoc23_strtol/strtoul, _dl_find_object, weak
#      __libc_single_threaded = 0).
#   2) src/glibc_symver.h is force-included (-include) in every thirdparty
#      TU so the references that DO exist in 2.31 under an old version
#      (pthread_*, dlsym, fstat/__fxstat, hypotf…) are emitted with the old
#      version tags and resolve on any glibc.
if(GODOTCPP_PLATFORM STREQUAL "linux" AND NOT DEFINED EXTIMG_GLIBC_COMPAT)
    set(EXTIMG_GLIBC_COMPAT ON)
    add_compile_options(-include ${CMAKE_SOURCE_DIR}/src/glibc_symver.h)
endif()

# v1.4.0 size reduction: compile every thirdparty TU (avif/jxl/heif/de265
# and their C sources; NOT the dav1d asm, which ignores C flags) into
# function-level sections, so the final link with -Wl,--gc-sections (set on
# the extension target below) can discard unreachable code from the .so —
# encoder paths, tools, skcms test hooks, unused code tables. No-op on
# non-Linux; no API or behavior change.
if(GODOTCPP_PLATFORM STREQUAL "linux")
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-ffunction-sections>)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-fdata-sections>)
endif()

# 1. godot-cpp (master = Godot 4.7 API)
set(GODOTCPP_PLATFORM ${GODOTCPP_PLATFORM} CACHE STRING "" FORCE)
if(NOT DEFINED GODOTCPP_API_VERSION)
    set(GODOTCPP_API_VERSION "4.7" CACHE STRING "" FORCE)
endif()
add_subdirectory(thirdparty/godot-cpp)

# 2. libaom v3.15.3 — AV1 encoder (vendored source, BSD-3). Built C-only
# (AOM_TARGET_CPU=generic, same spirit as AVIF_DAV1D_DISABLE_ASM): no
# nasm/yasm dependency on any machine; SIMD speed loss is irrelevant for
# sprite/texture-sized images. Decode stays on dav1d.
set(AOM_TARGET_CPU "generic" CACHE STRING "" FORCE)
set(ENABLE_DOCS OFF CACHE BOOL "" FORCE)
set(ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ENABLE_TOOLS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTDATA OFF CACHE BOOL "" FORCE)
set(ENABLE_APPS OFF CACHE BOOL "" FORCE)
set(ENABLE_WERROR OFF CACHE BOOL "" FORCE)
# aom cache-writes -D_LARGEFILE_SOURCE / -D_FILE_OFFSET_BITS=64 into the
# GLOBAL CMAKE_C_FLAGS_<CONFIG> variables (aom_configure.cmake tests them
# for every config). Restore the pre-aom values so every other target
# keeps the exact flags v1.x/v2.0 were validated with — under LFS the
# glibc headers redirect fstat -> fstat64 and glibc_compat.c's shims
# collide. On 64-bit hosts dropping LFS for aom itself is a no-op
# (off_t is already 64-bit there).
set(_pre_aom_c_flags "${CMAKE_C_FLAGS}")
foreach(_aom_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(_pre_aom_c_${_aom_cfg} "${CMAKE_C_FLAGS_${_aom_cfg}}")
endforeach()
add_subdirectory(thirdparty/aom)
set(CMAKE_C_FLAGS "${_pre_aom_c_flags}")
foreach(_aom_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_C_FLAGS_${_aom_cfg} "${_pre_aom_c_${_aom_cfg}}" CACHE STRING "" FORCE)
endforeach()
unset(_pre_aom_c_flags)
unset(_pre_aom_c_flags CACHE)

# 3. libavif + dav1d
set(AVIF_CODEC_DAV1D "LOCAL" CACHE STRING "" FORCE)
set(AVIF_CODEC_AOM "SYSTEM" CACHE STRING "" FORCE)
set(AVIF_CODEC_AOM_DECODE OFF CACHE BOOL "" FORCE)
set(AVIF_CODEC_AOM_ENCODE ON CACHE BOOL "" FORCE)
set(AVIF_CODEC_LIBGAV1 "OFF" CACHE STRING "" FORCE)
set(AVIF_CODEC_RAV1E "OFF" CACHE STRING "" FORCE)
set(AVIF_CODEC_SVT "OFF" CACHE STRING "" FORCE)
set(AVIF_CODEC_AVM "OFF" CACHE STRING "" FORCE)
set(AVIF_BUILD_APPS OFF CACHE BOOL "" FORCE)
set(AVIF_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(AVIF_LIBYUV "OFF" CACHE STRING "" FORCE)
set(AVIF_LIBSHARPYUV "OFF" CACHE STRING "" FORCE)
set(AVIF_JPEG "OFF" CACHE STRING "" FORCE)
set(AVIF_ZLIBPNG "OFF" CACHE STRING "" FORCE)
option(AVIF_DAV1D_DISABLE_ASM "Build dav1d without hand-written assembly (no NASM required)" ON)
if(AVIF_DAV1D_DISABLE_ASM)
    set(AVIF_DAV1D_ENABLE_ASM "false" CACHE STRING "" FORCE)
else()
    set(AVIF_DAV1D_ENABLE_ASM "true" CACHE STRING "" FORCE)
endif()
add_subdirectory(thirdparty/libavif)
# libavif's aom codec wrapper (codec_aom.c) needs aom's public headers.
# The vendored source layout keeps them under thirdparty/aom/aom/ (the
# include/ dir only materialises at install time), and on Windows the aom
# target's INTERFACE include dirs do not reach libavif's object library.
# Add the source-tree path explicitly (harmless on Linux).
target_include_directories(avif_obj PRIVATE "${CMAKE_SOURCE_DIR}/thirdparty/aom")


# 3. libjxl
set(JPEGXL_ENABLE_TOOLS OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_MANPAGES OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_BENCHMARK OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_SJPEG OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_OPENEXR OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_DOXYGEN OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_PLUGINS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_SKCMS ON CACHE BOOL "" FORCE)
set(JPEGXL_ENABLE_VIEWERS OFF CACHE BOOL "" FORCE)
add_subdirectory(thirdparty/libjxl)
# The brotli vendored tree unconditionally builds its CLI tool (brotli.c);
# nothing in the add-on needs it and it is the only TU that fails strict
# C11 (fdopen). Keep it out of the default build; the brotli LIB archives
# (brotlienc/dec/common) are unaffected.
if(TARGET brotli)
    set_target_properties(brotli PROPERTIES EXCLUDE_FROM_ALL 1)
endif()

# 4. libde265 (HEVC decoder for libheif)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_DECODER ON CACHE BOOL "" FORCE)
set(ENABLE_ENCODER OFF CACHE BOOL "" FORCE)
add_subdirectory(thirdparty/libde265)

# 5. libheif (HEIC/HEIF container)
set(WITH_LIBDE265 ON CACHE BOOL "" FORCE)
set(WITH_X265 OFF CACHE BOOL "" FORCE)
set(WITH_AOM_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_AOM_ENCODER OFF CACHE BOOL "" FORCE)
set(WITH_DAV1D OFF CACHE BOOL "" FORCE)
set(WITH_OPENH264_DECODER OFF CACHE BOOL "" FORCE)
set(WITH_X264 OFF CACHE BOOL "" FORCE)
set(WITH_UNCOMPRESSED OFF CACHE BOOL "" FORCE)
set(ENABLE_PLUGIN_LOADING OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WITH_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WITH_GDK_PIXBUF OFF CACHE BOOL "" FORCE)
# Point FindLIBDE265.cmake at the built libde265
set(LIBDE265_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/thirdparty/libde265" CACHE PATH "" FORCE)
set(LIBDE265_LIBRARY "de265" CACHE STRING "" FORCE)
# v2.2.0 export-surface hygiene: libheif defines LIBHEIF_EXPORTS PUBLIC even
# for its static build, so under MinGW every public header expands to
# __declspec(dllexport) and the objects end up carrying 294 `-export:heif_*`
# drectve directives. Those are EXPLICIT PE exports — no module .def or
# --exclude-all-symbols can remove them afterwards — and they force-pull
# every member into the DLL. LIBHEIF_STATIC_BUILD is the upstream-sanctioned
# knob (heif_export.h): it skips the whole dllexport/dllimport branch. It
# must be visible to libheif's own objects AND to ours (we include heif.h),
# hence a directory-scoped define right before this add_subdirectory.
add_compile_definitions(LIBHEIF_STATIC_BUILD)
add_subdirectory(thirdparty/libheif)

# libde265's de265-version.h is generated by CMake into the build dir —
# add it to heif's include path so the build can find it.
target_include_directories(heif PRIVATE "${CMAKE_BINARY_DIR}/thirdparty/libde265")

# libde265 declares functions with __declspec(dllimport) on Windows unless
# LIBDE265_STATIC_BUILD is defined. Since we link statically, both the heif
# library and our extension need this define.
target_compile_definitions(heif PRIVATE LIBDE265_STATIC_BUILD)

# 6. Our GDExtension shared library
set(EXT_SRC
    src/glibc_compat.c
    src/register_types.cpp
    src/color_mgmt.cpp
    src/tonemap.cpp
    src/image_decoders.cpp
    src/image_loader_avif.cpp
    src/image_loader_jxl.cpp
    src/image_loader_heic.cpp
    src/image_loader_qoi.cpp
    src/resource_format_loader_extended.cpp
    src/editor_preview_generator_extended.cpp
    src/extended_images_editor_plugin.cpp
    src/extended_image_info.cpp
src/extended_image_format.cpp
src/encoders.cpp
src/avif_encoder.cpp
)

set(_ext_suffix "")
if(GODOTCPP_PLATFORM STREQUAL "windows")
    set(_ext_suffix "dll")
elseif(GODOTCPP_PLATFORM STREQUAL "macos")
    set(_ext_suffix "dylib")
else()
    set(_ext_suffix "so")
endif()

set(_output_name "libgodot_extended_images.${GODOTCPP_PLATFORM}.${AVIF_GDEXTENSION_TARGET}.${AVIF_GDEXTENSION_ARCH}")
set(_output_dir "${CMAKE_SOURCE_DIR}/bin/${GODOTCPP_PLATFORM}")

add_library(godot_extended_images SHARED ${EXT_SRC})

set_target_properties(godot_extended_images PROPERTIES
    OUTPUT_NAME "${_output_name}"
    PREFIX ""
    SUFFIX ".${_ext_suffix}"
    RUNTIME_OUTPUT_DIRECTORY "${_output_dir}"
    LIBRARY_OUTPUT_DIRECTORY "${_output_dir}"
    ARCHIVE_OUTPUT_DIRECTORY "${_output_dir}"
)

target_compile_definitions(godot_extended_images PRIVATE
    JXL_STATIC_DEFINE
    HWY_STATIC_DEFINE
    LIBDE265_STATIC_BUILD
)

target_include_directories(godot_extended_images PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/thirdparty/libavif/include"
    "${CMAKE_SOURCE_DIR}/thirdparty/libjxl/lib/include"
    "${CMAKE_BINARY_DIR}/thirdparty/libjxl/lib/include"
    "${CMAKE_SOURCE_DIR}/thirdparty/libjxl/third_party/skcms"
    "${CMAKE_SOURCE_DIR}/thirdparty/libjxl/third_party/highway"
    "${CMAKE_SOURCE_DIR}/thirdparty/libjxl/third_party/brotli/c/include"
    "${CMAKE_SOURCE_DIR}/thirdparty/libheif/libheif/api"
    "${CMAKE_BINARY_DIR}/thirdparty/libheif"
    "${CMAKE_SOURCE_DIR}/thirdparty/libde265"
    "${CMAKE_BINARY_DIR}/thirdparty/libde265"
    "${CMAKE_SOURCE_DIR}/thirdparty/qoi"
)

# Link all libraries
set(_jxl_build_lib_dir "${CMAKE_BINARY_DIR}/thirdparty/libjxl/lib")
set(_jxl_brotli_lib_dir "${CMAKE_BINARY_DIR}/thirdparty/libjxl/third_party/brotli")
set(_jxl_highway_lib_dir "${CMAKE_BINARY_DIR}/thirdparty/libjxl/third_party/highway")
set(_lib_suf ".a")

target_link_libraries(godot_extended_images PRIVATE
    godot-cpp
    avif
    aom
    heif
    de265
    ${_jxl_build_lib_dir}/libjxl${_lib_suf}
    ${_jxl_build_lib_dir}/libjxl_cms${_lib_suf}
    ${_jxl_build_lib_dir}/libjxl_dec-internal${_lib_suf}
    ${_jxl_brotli_lib_dir}/libbrotlidec${_lib_suf}
    ${_jxl_brotli_lib_dir}/libbrotlienc${_lib_suf}
    ${_jxl_brotli_lib_dir}/libbrotlicommon${_lib_suf}
    ${_jxl_highway_lib_dir}/libhwy${_lib_suf}
)
# NOTE: brotlicommon must come AFTER brotlidec/brotlienc: GNU ld processes
# archives left-to-right and would otherwise discard it before dec/enc pull
# in BrotliDefaultAllocFunc & friends (broke loading in a real Godot editor).

if(GODOTCPP_PLATFORM STREQUAL "linux")
    target_link_libraries(godot_extended_images PRIVATE pthread)
    # v1.4.0 size reduction: the thirdparty archives are compiled with
    # function-level sections (flags injected before the add_subdirectory
    # calls at the top), so the linker can garbage-collect every function
    # no reachable symbol references (unused encoder paths, skcms test
    # hooks, per-format code tables). Pure link-time optimization: no API
    # or behavior change. strip --strip-debug already runs in
    # scripts/build-linux.sh.
    target_link_options(godot_extended_images PRIVATE -Wl,--gc-sections)
    # Bind references to our own definitions first: the .so statically packs
    # brotli/jxl/hwy/heif/de265 and their symbol names (BrotliDecoder*,
    # _kBrotliPrefixCodeRanges, …) must not be interposable by (or leak into)
    # the host process — that is what produced the misleading
    # "_kBrotliPrefixCodeRanges not found" diagnostics on some hosts.
    target_link_options(godot_extended_images PRIVATE -Wl,-Bsymbolic)
    # v2.2.0 export-surface hygiene: the .so statically packs brotli/jxl/
    # hwy/heif/de265/aom/skcms and their symbols used to leak into the
    # dynamic table (318 dynsym entries). A version script hides every
    # symbol except the GDExtension entry point — Godot only dlsym's
    # that one (the .gdextension entry_symbol); everything else is
    # resolved at static-link time.
    target_link_options(godot_extended_images PRIVATE
        "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/exports.map")
endif()

if(GODOTCPP_PLATFORM STREQUAL "windows")
    # v2.2.0 export-surface hygiene (PE side): MinGW auto-exports every
    # symbol — the v2.1.0 DLL shipped 294 thirdparty exports (heif_*/
    # Brotli*/Jxl*/aom_*) besides the entry point, and lld's mingw driver
    # ignores --exclude-all-symbols on the auto-export path. A module
    # definition file disables the auto-export instead: exactly one
    # dynamic export, the GDExtension entry point (the explicit
    # __declspec(dllexport) from GDE_EXPORT dedups against the .def).
    target_link_libraries(godot_extended_images PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/module.def")
endif()
