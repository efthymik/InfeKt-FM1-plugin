# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.25)

project(InfeKtFM1VST3 VERSION 0.1.0 LANGUAGES C CXX)

# Windows 10 1607 x64 is the floor (JUCE 8's deployment target); one build
# runs on Windows 10 and 11.  The static CRT keeps the modules free of a
# VC++ redistributable dependency on a clean machine, and SMTG_USE_STATIC_CRT
# makes the VST3 SDK's own libraries match.
if(WIN32)
    add_compile_definitions(
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
        NTDDI_VERSION=0x0A000002
    )
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(SMTG_USE_STATIC_CRT ON CACHE BOOL "use static CRT on Windows")
    message(STATUS "Windows target: 10.0.1607 (x64), static CRT")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Link the C++ runtime and unwinder statically into the plugin modules so the
# binaries do not depend on the build host's libstdc++/libgcc_s versions.
if(UNIX AND NOT APPLE)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-static-libstdc++" INFEKT_STATIC_LIBSTDCXX)
    check_cxx_compiler_flag("-static-libgcc" INFEKT_STATIC_LIBGCC)
    set(INFEKT_STATIC_RUNTIME_FLAGS "")
    if(INFEKT_STATIC_LIBSTDCXX)
        list(APPEND INFEKT_STATIC_RUNTIME_FLAGS -static-libstdc++)
    endif()
    if(INFEKT_STATIC_LIBGCC)
        list(APPEND INFEKT_STATIC_RUNTIME_FLAGS -static-libgcc)
    endif()
endif()

function(infekt_static_runtime target)
    if(TARGET ${target} AND INFEKT_STATIC_RUNTIME_FLAGS)
        target_link_options(${target} PRIVATE ${INFEKT_STATIC_RUNTIME_FLAGS})
    endif()
endfunction()

set(INFEKT_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/engine" CACHE PATH "Engine source directory")

# JUCE shell: VST3, CLAP and Standalone.  The raw VST3 below remains the
# regression/validator target.  Set INFEKT_JUCE=OFF for a raw-only build.
option(INFEKT_JUCE "Build the JUCE VST3/CLAP/Standalone shell" ON)
option(INFEKT_CLAP "Build CLAP through clap-juce-extensions" ON)
set(INFEKT_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE"
    CACHE PATH "JUCE source directory (pinned submodule)")
set(INFEKT_CLAP_EXT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap-juce-extensions"
    CACHE PATH "clap-juce-extensions source directory (pinned submodule)")

if(INFEKT_JUCE)
    set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
    if(NOT EXISTS "${INFEKT_JUCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "JUCE submodule missing at ${INFEKT_JUCE_DIR}; run: git submodule update --init --recursive")
    endif()
    add_subdirectory("${INFEKT_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")

    juce_add_binary_data(infektFonts SOURCES
        resources/fonts/Manrope-400-Regular.ttf
        resources/fonts/Manrope-500-Medium.ttf
        resources/fonts/Manrope-700-Bold.ttf
    )

    if(INFEKT_CLAP)
        if(NOT EXISTS "${INFEKT_CLAP_EXT_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "clap-juce-extensions submodule missing at ${INFEKT_CLAP_EXT_DIR}; run: git submodule update --init --recursive")
        endif()
        add_subdirectory("${INFEKT_CLAP_EXT_DIR}"
                         "${CMAKE_BINARY_DIR}/clap-juce-extensions")
    endif()
endif()

# VST3 SDK: no GUI, no examples.
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_WAYLAND_SUPPORT OFF CACHE BOOL "" FORCE)
# Keep the build self-contained: never create a link in the user's VST3 folder.
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3sdk")
if(NOT EXISTS "${SDK_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "VST3 SDK submodule missing at ${SDK_ROOT}; run: git submodule update --init --recursive")
endif()
add_subdirectory(third_party/vst3sdk EXCLUDE_FROM_ALL)

set(ENGINE_SOURCES
    ${INFEKT_ENGINE_DIR}/synth.c
    ${INFEKT_ENGINE_DIR}/sy_voice.c
    ${INFEKT_ENGINE_DIR}/sy_tables.c
    ${INFEKT_ENGINE_DIR}/sy_fx.c
    ${INFEKT_ENGINE_DIR}/sy_waves.c
    ${INFEKT_ENGINE_DIR}/sy_dist_tab.c
    ${INFEKT_ENGINE_DIR}/sy_arp_tab.c
    ${INFEKT_ENGINE_DIR}/sy_hyb_lfow.c
    ${INFEKT_ENGINE_DIR}/sy_cln_rv.c
)

set(ENGINE_DEFS
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)

# Keep the engine's floating point deterministic.  clang-cl ignores
# -ffp-contract=off and -fno-fast-math (it keeps contraction on), so pass them
# through /clang: there; MSVC has no direct equivalent (clang-cl is the
# supported Windows compiler).
set(INFEKT_FP_PUBLIC_FLAGS "")
set(INFEKT_FP_FLAGS "")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        set(INFEKT_FP_PUBLIC_FLAGS /clang:-ffp-contract=off /clang:-fno-fast-math)
    else()
        set(INFEKT_FP_PUBLIC_FLAGS -ffp-contract=off -fno-fast-math)
    endif()
    set(INFEKT_FP_FLAGS ${INFEKT_FP_PUBLIC_FLAGS} -fno-math-errno -fno-strict-aliasing)
    # The oracle targets historically used the public flags plus -fno-math-errno
    # (not -fno-strict-aliasing); keep that exact set.
    set(INFEKT_ORACLE_FP_FLAGS ${INFEKT_FP_PUBLIC_FLAGS} -fno-math-errno)
endif()

# One engine code copy. Every plugin instance owns a complete engine context
# (sy_synth + sy_rv_t, heap-allocated per instance); nothing mutable is shared.
add_library(infekt_engine STATIC ${ENGINE_SOURCES})
target_include_directories(infekt_engine PUBLIC ${INFEKT_ENGINE_DIR})
target_compile_definitions(infekt_engine PRIVATE ${ENGINE_DEFS})
target_compile_options(infekt_engine PRIVATE
    ${INFEKT_FP_FLAGS}
    $<$<C_COMPILER_ID:GNU,Clang>:
        -Wno-unused-parameter
        -Wno-unused-function
        -Wno-missing-braces
    >
)

add_library(infekt_patch STATIC
    src/patch/patch.h
    src/patch/patch_file.cpp
    src/patch/factory_bank.h
    src/patch/factory_bank.cpp
    src/patch/patch_state.h
    src/patch/patch_state.cpp
    src/patch/factory_data.h
    src/patch/factory_data.cpp
)
target_include_directories(infekt_patch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(infekt_patch PUBLIC cxx_std_17)

set(PLUGIN_SOURCES
    src/plugin/entry.cpp
    src/plugin/plugin.cpp
    src/plugin/plugin.h
    src/plugin/cids.h
    src/plugin/version.h
    src/plugin/init_patch.h
    src/plugin/param_meta.h
    src/host/engine_host.cpp
    src/host/engine_host.h
    src/host/resampler.h
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)

if(UNIX AND NOT APPLE)
    list(APPEND PLUGIN_SOURCES ${SDK_ROOT}/public.sdk/source/main/linuxmain.cpp)
elseif(WIN32)
    # The SDK adds this from smtg_target_make_plugin_package only when
    # public_sdk_SOURCE_DIR is visible in the caller's scope; it is set inside
    # the vst3sdk subdirectory, so add the Windows module entry explicitly
    # (mirrors the Linux main above) to export InitDll/ExitDll.
    list(APPEND PLUGIN_SOURCES ${SDK_ROOT}/public.sdk/source/main/dllmain.cpp)
endif()

smtg_add_vst3plugin(infekt-fm1
    PACKAGE_NAME "InfeKt-FM1"
    SOURCES_LIST ${PLUGIN_SOURCES}
)

# The VST3 SDK lays out the Windows bundle from CMAKE_CONFIGURATION_TYPES,
# which is empty for a single-config Ninja build.  Put the raw VST3 DLL into
# the bundle contents directly so the SDK's moduleinfo/validator post-build
# steps find it.  (The JUCE VST3 target handles single-config itself.)
if(WIN32 AND NOT CMAKE_CONFIGURATION_TYPES AND SMTG_CREATE_BUNDLE_FOR_WINDOWS AND TARGET infekt-fm1)
    get_target_property(infekt_vst3_arch infekt-fm1 SMTG_WIN_ARCHITECTURE_NAME)
    if(NOT infekt_vst3_arch)
        set(infekt_vst3_arch "x86_64-win")
    endif()
    set_target_properties(infekt-fm1 PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY
            "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/InfeKt-FM1.vst3/Contents/${infekt_vst3_arch}")
endif()

target_include_directories(infekt-fm1 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)

target_compile_features(infekt-fm1 PRIVATE cxx_std_17)
target_compile_definitions(infekt-fm1 PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt-fm1 PRIVATE sdk infekt_engine infekt_patch)

# Keep the dynamic export table to the VST3 entry points; the engine and JUCE
# symbols stay local to the module.
if(UNIX AND NOT APPLE)
    target_link_options(infekt-fm1 PRIVATE
        "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/resources/vst3.map")
endif()
infekt_static_runtime(infekt-fm1)

# The engine is C99; keep its floating point behaviour stable.  These flags
# propagate to the code that links the engine.
if(INFEKT_FP_PUBLIC_FLAGS)
    target_compile_options(infekt_engine PUBLIC ${INFEKT_FP_PUBLIC_FLAGS})
endif()

install(TARGETS infekt-fm1
    LIBRARY DESTINATION lib/vst3
    RUNTIME DESTINATION bin
)

add_executable(infekt_render_test
    tests/render_plugin.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_render_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_render_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_render_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_render_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

add_executable(infekt_render_cli
    tests/render_cli.cpp
    src/host/engine_host.cpp
)
target_include_directories(infekt_render_cli PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_render_cli PRIVATE cxx_std_17)
target_compile_definitions(infekt_render_cli PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_render_cli PRIVATE infekt_engine)

add_executable(infekt_state_test
    tests/state_test.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_state_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_state_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_state_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

add_executable(infekt_ab_plugin_test
    tests/ab_plugin_test.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_ab_plugin_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_ab_plugin_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_ab_plugin_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_ab_plugin_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

add_executable(infekt_midi_test
    tests/midi_test.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_midi_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_midi_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_midi_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_midi_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

add_executable(infekt_patch_test tests/patch_test.cpp)
target_link_libraries(infekt_patch_test PRIVATE infekt_patch)
target_compile_definitions(infekt_patch_test PRIVATE
    INFEKT_FACTORY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/factory"
)

add_executable(infekt_voices_test tests/voices_test.cpp)
target_include_directories(infekt_voices_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_voices_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_voices_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_voices_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_input_test tests/input_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_input_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_input_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_input_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_input_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_multi_instance_test tests/multi_instance_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_multi_instance_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_multi_instance_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_multi_instance_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_multi_instance_test PRIVATE infekt_patch infekt_engine)

find_package(Threads REQUIRED)
add_executable(infekt_concurrent_instance_test tests/concurrent_instance_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_concurrent_instance_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_concurrent_instance_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_concurrent_instance_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_concurrent_instance_test PRIVATE infekt_patch infekt_engine Threads::Threads)

add_executable(infekt_host_path_test tests/host_path_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_host_path_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_host_path_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_host_path_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_host_path_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_allocation_test tests/allocation_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_allocation_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_allocation_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_allocation_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_allocation_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_events_test tests/events_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_events_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_events_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_events_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_events_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_robustness_test tests/robustness_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_robustness_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_robustness_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_robustness_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_robustness_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_resampler_test tests/resampler_test.cpp
    src/host/engine_host.cpp)
target_include_directories(infekt_resampler_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/patch
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_resampler_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_resampler_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_resampler_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_factory_render_test
    tests/factory_render_test.cpp
    src/host/engine_host.cpp
)
target_include_directories(infekt_factory_render_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_factory_render_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_factory_render_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
    INFEKT_FACTORY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/factory"
)
target_link_libraries(infekt_factory_render_test PRIVATE infekt_patch infekt_engine)

add_executable(infekt_state_extension_test
    tests/state_extension_test.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_state_extension_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_state_extension_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_state_extension_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_state_extension_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

add_executable(infekt_factory_plugin_test
    tests/factory_plugin_test.cpp
    src/plugin/plugin.cpp
    src/host/engine_host.cpp
    ${SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
)
target_include_directories(infekt_factory_plugin_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/host
    ${CMAKE_CURRENT_BINARY_DIR}
    ${INFEKT_ENGINE_DIR}
)
target_compile_features(infekt_factory_plugin_test PRIVATE cxx_std_17)
target_compile_definitions(infekt_factory_plugin_test PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
)
target_link_libraries(infekt_factory_plugin_test PRIVATE sdk sdk_hosting infekt_engine infekt_patch)

# The 1.26 oracle comparison: one scenario renderer built against the plugin
# engine (here) and against the read-only upstream sources (tests/oracle/
# run_oracle.sh), plus the corpus generator.  Not part of the plugin.
add_executable(infekt_oracle_cli tests/oracle/engine_cli.c)
target_include_directories(infekt_oracle_cli PRIVATE ${INFEKT_ENGINE_DIR})
target_compile_definitions(infekt_oracle_cli PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
    INFEKT_ENGINE_HAS_XCLK_UL=1
    INFEKT_ENGINE_HAS_XCLK_PW=1
)
if(INFEKT_ORACLE_FP_FLAGS)
    target_compile_options(infekt_oracle_cli PRIVATE ${INFEKT_ORACLE_FP_FLAGS})
endif()
target_link_libraries(infekt_oracle_cli PRIVATE infekt_engine)

# The same renderer with the plugin engine built exactly as the oracle:
# SY_OSC_CLEAN=0 (no runtime CLEAN share).  The release build above keeps the
# runtime option; this target proves the strict flag match.
add_executable(infekt_oracle_cli_osc0
    tests/oracle/engine_cli.c
    ${INFEKT_ENGINE_DIR}/synth.c
    ${INFEKT_ENGINE_DIR}/sy_voice.c
    ${INFEKT_ENGINE_DIR}/sy_tables.c
    ${INFEKT_ENGINE_DIR}/sy_fx.c
    ${INFEKT_ENGINE_DIR}/sy_waves.c
    ${INFEKT_ENGINE_DIR}/sy_dist_tab.c
    ${INFEKT_ENGINE_DIR}/sy_arp_tab.c
    ${INFEKT_ENGINE_DIR}/sy_hyb_lfow.c
    ${INFEKT_ENGINE_DIR}/sy_cln_rv.c
)
target_include_directories(infekt_oracle_cli_osc0 PRIVATE ${INFEKT_ENGINE_DIR})
target_compile_definitions(infekt_oracle_cli_osc0 PRIVATE
    HYB_RV_BITS=32
    SY_MAX_VOICES=128
    SY_DELAY_FRAMES=32768
    SY_UNI_CAP
    SY_OSC_CLEAN=0
    INFEKT_ENGINE_HAS_XCLK_UL=1
    INFEKT_ENGINE_HAS_XCLK_PW=1
)
if(INFEKT_ORACLE_FP_FLAGS)
    target_compile_options(infekt_oracle_cli_osc0 PRIVATE ${INFEKT_ORACLE_FP_FLAGS})
endif()
if(UNIX)
    target_link_libraries(infekt_oracle_cli_osc0 PRIVATE m)
endif()

add_executable(infekt_oracle_corpus tests/oracle/make_corpus.cpp)
target_include_directories(infekt_oracle_corpus PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
)
target_compile_features(infekt_oracle_corpus PRIVATE cxx_std_17)
target_compile_definitions(infekt_oracle_corpus PRIVATE
    INFEKT_FACTORY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/factory"
)
target_link_libraries(infekt_oracle_corpus PRIVATE infekt_patch)

if(INFEKT_JUCE)
    juce_add_plugin(infekt-fm1-juce
        COMPANY_NAME "J0KERPACK"
        BUNDLE_ID "com.j0kerpack.infektfm1"
        PLUGIN_MANUFACTURER_CODE J0KP
        PLUGIN_CODE Ifm1
        FORMATS VST3 Standalone
        PRODUCT_NAME "InfeKt-FM1"
        DESCRIPTION "InfeKt-FM1 synthesizer"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
    )

    target_sources(infekt-fm1-juce PRIVATE
        src/juce/PluginProcessor.cpp
        src/juce/PluginProcessor.h
        src/host/engine_host.cpp
        src/host/engine_host.h
        src/host/resampler.h
        src/gui/InfektEditor.cpp
        src/gui/InfektEditor.h
        src/gui/InfektLookAndFeel.h
        src/gui/Theme.cpp
        src/gui/Theme.h
        src/gui/ui_layout.h
        src/gui/LayoutEngine.cpp
        src/gui/LayoutEngine.h
        src/gui/ParamFormat.cpp
        src/gui/ParamFormat.h
        src/gui/Controls.cpp
        src/gui/Controls.h
        src/gui/Panels.cpp
        src/gui/Panels.h
        src/gui/PatchBrowser.cpp
        src/gui/PatchBrowser.h
        src/gui/BankImport.cpp
        src/gui/BankImport.h
        src/gui/AppSettings.cpp
        src/gui/AppSettings.h
    )
    target_include_directories(infekt-fm1-juce PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/host
        ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
        ${CMAKE_CURRENT_SOURCE_DIR}/src/juce
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_BINARY_DIR}
        ${INFEKT_ENGINE_DIR}
    )
    target_compile_definitions(infekt-fm1-juce PRIVATE
        HYB_RV_BITS=32
        SY_MAX_VOICES=128
        SY_DELAY_FRAMES=32768
        SY_UNI_CAP
        JUCE_VST3_CAN_REPLACE_VST2=0
    )
    target_link_libraries(infekt-fm1-juce PRIVATE
        infekt_engine
        infekt_patch
        infektFonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
    )

    if(UNIX AND NOT APPLE)
        if(TARGET infekt-fm1-juce_VST3)
            target_link_options(infekt-fm1-juce_VST3 PRIVATE
                "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/resources/vst3.map")
        endif()
    endif()

    if(INFEKT_CLAP)
        clap_juce_extensions_plugin(TARGET infekt-fm1-juce
            CLAP_ID "com.j0kerpack.infektfm1"
            CLAP_FEATURES instrument synthesizer stereo
        )
        if(UNIX AND NOT APPLE AND TARGET infekt-fm1-juce_CLAP)
            target_link_options(infekt-fm1-juce_CLAP PRIVATE
                "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/resources/clap.map")
        endif()
    endif()

    juce_add_console_app(infekt-juce-processor-test
        PRODUCT_NAME "infekt-juce-processor-test"
    )
    target_sources(infekt-juce-processor-test PRIVATE
        tests/juce_processor_test.cpp
    )
    target_include_directories(infekt-juce-processor-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/host
        ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
        ${CMAKE_CURRENT_SOURCE_DIR}/src/juce
        ${CMAKE_CURRENT_BINARY_DIR}
        ${INFEKT_ENGINE_DIR}
    )
    target_compile_definitions(infekt-juce-processor-test PRIVATE
        HYB_RV_BITS=32
        SY_MAX_VOICES=128
        SY_DELAY_FRAMES=32768
        SY_UNI_CAP
        INFEKT_FACTORY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/factory"
    )
    target_link_libraries(infekt-juce-processor-test PRIVATE
        infekt-fm1-juce
        infekt_engine
        infekt_patch
        infektFonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
    )

    juce_add_console_app(infekt-tinyhost
        PRODUCT_NAME "infekt-tinyhost"
    )
    target_sources(infekt-tinyhost PRIVATE
        tools/tinyhost.cpp
    )
    target_include_directories(infekt-tinyhost PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/host
        ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin
        ${CMAKE_CURRENT_SOURCE_DIR}/src/juce
        ${CMAKE_CURRENT_BINARY_DIR}
        ${INFEKT_ENGINE_DIR}
    )
    target_compile_definitions(infekt-tinyhost PRIVATE
        HYB_RV_BITS=32
        SY_MAX_VOICES=128
        SY_DELAY_FRAMES=32768
        SY_UNI_CAP
        INFEKT_FACTORY_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/factory"
    )
    target_link_libraries(infekt-tinyhost PRIVATE
        infekt-fm1-juce
        infekt_engine
        infekt_patch
        infektFonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
    )

    infekt_static_runtime(infekt-fm1-juce_VST3)
    infekt_static_runtime(infekt-fm1-juce_CLAP)
    infekt_static_runtime(infekt-fm1-juce_Standalone)
endif()
