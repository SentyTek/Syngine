# ╒═════════════════════ CMakeLists.txt ═╕
# │ Syngine                              │
# │ Created 2025-08-25                   │
# ├──────────────────────────────────────┤
# │ Copyright (c) SentyTek 2025-2026     │
# │ Licensed under the MIT License       │
# ╰──────────────────────────────────────╯
# Engine main CMakeLists (root/engine/CMakeLists.txt)

cmake_minimum_required(VERSION 3.31)

if (MSVC)
    cmake_policy(SET CMP0091 NEW)
    set(CMAKE_MSVC_RUNTIME_LIBRARY
        "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )
endif()

project(Syngine)
set(CMAKE_CXX_STANDARD 20)
set(SYNGINE_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR} CACHE STRING "Syngine source dir" FORCE)

# Enable CTest in the engine project so standalone engine CI can discover tests.
include(CTest)
include(FetchContent)

# Generate Version.h for all engine builds (including engine-only CI).
include(${CMAKE_CURRENT_LIST_DIR}/cmake/versioning.cmake)
define_version()

# Add all required source files
add_library(Syngine STATIC
    # Core
    src/Syngine/Core/Entry.cpp
    src/Syngine/Core/Core.cpp
    src/Syngine/Core/Logger.cpp
    src/Syngine/Core/Input.cpp
    src/Syngine/Core/LuaManager.cpp
    src/Syngine/Core/JobSystem.cpp
    src/Syngine/Core/ThreadManager.cpp
    src/Syngine/Core/Memory/ArenaAlloc.cpp

    #Scene
    src/Syngine/Scene/Scene.cpp
    src/Syngine/Scene/ZoneSystem.cpp
    src/Syngine/Scene/GameObjectRegistry.cpp

    # Graphics
    src/Syngine/Graphics/Rendering/Renderer.cpp
    src/Syngine/Graphics/Rendering/RenderDirector.cpp
    src/Syngine/Graphics/Rendering/DebugRenderer.cpp
    src/Syngine/Graphics/Rendering/GizmoOverlay.cpp
    src/Syngine/Graphics/Resources/TextureHelpers.cpp
    src/Syngine/Graphics/Resources/ShaderManager.cpp
    src/Syngine/Graphics/Resources/ModelLoader.cpp
    src/Syngine/Graphics/Resources/MaterialManager.cpp
    src/Syngine/Graphics/Windowing.cpp

    # Utils
    src/Syngine/Utils/FsUtils.cpp
    src/Syngine/Utils/Profiler.cpp
    src/Syngine/Utils/Serializer.cpp
    src/Syngine/Utils/SerializeScene.cpp
    src/Syngine/Utils/Prefab.cpp
    src/Syngine/Utils/UUID.cpp

    # Physics
    src/Syngine/Physics/PhysicsManager.cpp

    # GameObject system
    src/Syngine/GameObjects/GameObject.cpp
    src/Syngine/GameObjects/ComponentRegistry.cpp
    src/Syngine/GameObjects/Components/MeshComponent.cpp
    src/Syngine/GameObjects/Components/TransformComponent.cpp
    src/Syngine/GameObjects/Components/RigidbodyComponent.cpp
    src/Syngine/GameObjects/Components/PlayerComponent.cpp
    src/Syngine/GameObjects/Components/CameraComponent.cpp
    src/Syngine/GameObjects/Components/ZoneComponent.cpp
    src/Syngine/GameObjects/Components/BillboardComponent.cpp
    src/Syngine/GameObjects/Components/DirectionalLightComponent.cpp
)

set_target_properties(Syngine PROPERTIES FOLDER "Engine")

# Call the testing cmake
option(SYN_ENABLE_TEST_MODE "Enable test mode" OFF)
if(SYN_ENABLE_TEST_MODE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/tests ${CMAKE_BINARY_DIR}/engine_tests EXCLUDE_FROM_ALL)
endif()

# Uncomment to enable graphics debugging.
# This is done because programs like RenderDoc do not work if window's `dbghelp.dll` is loaded, which we use for crash handling/logging.
# And so this macro prevents those features from being compiled in. This also disables the Syngine Profiler, which may cause compile-time errors. Use at your own risk.
target_compile_definitions(Syngine PUBLIC SYN_DEBUG_GRAPHICS)

# Apple needs OBJC++ files for Metal support
if(APPLE)
    target_sources(Syngine PRIVATE
        src/Syngine/Graphics/Rendering/MetalBridge.mm
    )
endif()

# --- Dependency Configuration ---
# Function to set a default option if not already defined
function(set_default_option var value docstring)
    if(NOT DEFINED ${var})
        set(${var} ${value} CACHE BOOL "${docstring}")
    endif()
endfunction()

# SDL3 Options
set_default_option(SDL_TEST OFF "Build SDL tests")
set_default_option(SDL_SHARED OFF "Build SDL as a shared library")
set_default_option(SDL_STATIC ON "Build SDL as a static library")
set_default_option(SDL_AUDIO_DISABLED ON "Disable SDL audio subsystem")
set_default_option(SDL_SENSOR_DISABLED OFF "Disable SDL sensor subsystem")
set_default_option(SDL_LOADSO_DISABLED ON "Disable SDL dynamic loading subsystem")
set_default_option(SDLTTF_VENDORED ON "Use the vendored version of SDL TTF instead of the system version")
set_default_option(SDLTTF_SAMPLES OFF "Disable building SDL TTF samples")

# Assimp Options
set_default_option(BUILD_SHARED_LIBS OFF "Build Assimp as a shared library")
set_default_option(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF "Disable all exporters by default")
set_default_option(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF "Disable all importers by default")
set_default_option(ASSIMP_BUILD_ASSIMP_TOOLS OFF "Disable building Assimp tools")
set_default_option(ASSIMP_BUILD_TESTS OFF "Disable building Assimp tests")
set_default_option(ASSIMP_BUILD_GLTF_IMPORTER ON "Enable glTF importer")
set_default_option(ASSIMP_INSTALL OFF "Disable installing Assimp targets and config files")

# Jolt Physics Options
set_default_option(JOLT_BUILD_EXAMPLES OFF "Disable building Jolt examples")
set_default_option(JOLT_BUILD_TESTS OFF "Disable building Jolt tests")
set_default_option(JOLT_PROFILE_ENABLED OFF "Disable Jolt profiling")
# We may turn these on at some point. Currently we want to use bgfx for compute shaders,
# and we don't need Jolt's fancy hair simulation that runs on the GPU. If they move more
# to the GPU or we want to use Jolt's GPU features, we can turn these on.
set_default_option("JOLT_USE_DX12" OFF "Disable Jolt DX12 Compute")
set_default_option("JOLT_USE_VK" OFF "Disable Jolt Vulkan Compute")
set_default_option("JOLT_USE_MTL" OFF "Disable Jolt Metal Compute")
set_default_option("JOLT_USE_CPU_COMPUTE" OFF "Disable Jolt CPU Compute")

# BGFX Options
set_default_option(BGFX_BUILD_TOOLS ON "Enable building BGFX tools")
set_default_option(BGFX_BUILD_EXAMPLES OFF "Disable building BGFX examples")
set(BGFX_BUILD_TOOLS_BINARIES shaderc ON CACHE BOOL "Enable building shaderc binary for shader compilation")

# sol2 Options
set(SOL2_LUA_VERSION "5.5.0" CACHE STRING "The version of Lua used")
# we build Lua manually
set(SOL2_BUILD_LUA FALSE CACHE BOOL "Always build Lua, do not search for it in the system")

# Set platform specific options for BGFX and SDL
if(APPLE)
    set_default_option(BGFX_CONFIG_MULTITHREADED OFF "Disable multithreaded rendering for BGFX on Apple platforms")
    set_default_option(SDL_VIDEO_VULKAN OFF "Disable Vulkan support in SDL on Apple platforms")
    set_default_option(SDL_RENDER_DISABLED OFF "Enable SDL rendering subsystem on Apple platforms")

    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D12 OFF "Disable Direct3D 12 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D11 OFF "Disable Direct3D 11 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D9 OFF "Disable Direct3D 9 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_OPENGL OFF "Disable OpenGL Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_VULKAN OFF "Disable Vulkan Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_METAL ON "Enable Metal Renderer")

    add_compile_options(-frtti) # Jolt needs RTTI on Apple platforms
    target_compile_definitions(Syngine PRIVATE JPH_DEBUG_RENDERER)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DJPH_DEBUG_RENDERER")
elseif(MSVC)
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D12 ON "Enable Direct3D 12 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D11 OFF "Disable Direct3D 11 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D9 OFF "Disable Direct3D 9 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_OPENGL OFF "Disable OpenGL Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_VULKAN OFF "Disable Vulkan Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_METAL OFF "Disable Metal Renderer")
    if (NOT SYN_IS_EDITOR)
        message(STATUS "SDL rendering subsystem will be disabled on Windows platforms because SYN_IS_EDITOR is OFF")
        set_default_option(SDL_RENDER_DISABLED ON "Disable SDL rendering subsystem on Windows platforms")
    endif()

    set_default_option(ASSIMP_MSVC_STATIC_RUNTIME ON "Force Assimp to use static MSVC runtime (/MT or /MTd)")
    #set_default_option(USE_STATIC_MSVC_RUNTIME_LIBRARY ON "Force Jolt to use static MSVC runtime (/MT or /MTd)")
else() # Linux and other Unix-like systems
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D12 OFF "Disable Direct3D 12 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D11 OFF "Disable Direct3D 11 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_DIRECT3D9 OFF "Disable Direct3D 9 Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_OPENGL OFF "Disable OpenGL Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_VULKAN ON "Enable Vulkan Renderer")
    set_default_option(BGFX_CONFIG_RENDERER_METAL OFF "Disable Metal Renderer")
    if (NOT SYN_IS_EDITOR)
        message(STATUS "SDL rendering subsystem will be disabled on Linux/Unix platforms because SYN_IS_EDITOR is OFF")
        set_default_option(SDL_RENDER_DISABLED ON "Disable SDL rendering subsystem on Linux/Unix platforms")
    endif()

    target_compile_definitions(Syngine PRIVATE JPH_DEBUG_RENDERER)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DJPH_DEBUG_RENDERER")
    add_compile_options(-frtti) # Jolt needs RTTI on Unix platforms
endif()

# Apply patches
include(${CMAKE_CURRENT_LIST_DIR}/cmake/ApplyPatches.cmake)

apply_patch(
    "${CMAKE_CURRENT_LIST_DIR}/third_party/patches/fix_bgfx_uniform_assert.patch"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/bgfx.cmake/bgfx"
    "bgfx_uniform_assert_patch"
)
if (NOT APPLE AND NOT MSVC)
    apply_patch("${CMAKE_CURRENT_LIST_DIR}/third_party/patches/fix_assimp_linux_minizip.patch"
        "${CMAKE_CURRENT_LIST_DIR}/third_party/assimp"
        "assimp_linux_minizip_patch"
    )
endif()

# Configure all third party files by calling their cmake scripts
# EXCLUDE_FROM_ALL is used so that its install targets and configs don't pollute upwards into the parent project
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/third_party/SDL ${CMAKE_BINARY_DIR}/third_party/SDL EXCLUDE_FROM_ALL)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/third_party/bgfx.cmake ${CMAKE_BINARY_DIR}/third_party/bgfx.cmake EXCLUDE_FROM_ALL)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/third_party/assimp ${CMAKE_BINARY_DIR}/third_party/assimp EXCLUDE_FROM_ALL)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/third_party/JoltPhysics/Build ${CMAKE_BINARY_DIR}/third_party/JoltPhysics EXCLUDE_FROM_ALL)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/lib)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/third_party/sol2 ${CMAKE_BINARY_DIR}/third_party/sol2 EXCLUDE_FROM_ALL)

FetchContent_Declare(
    directxmath
    GIT_REPOSITORY https://github.com/microsoft/DirectXMath.git
    GIT_TAG jun2026
)
FetchContent_MakeAvailable(directxmath)
target_link_libraries(Syngine PUBLIC DirectXMath)

FetchContent_Declare(
    SDL3_ttf
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
    GIT_TAG release-3.2.2
)
FetchContent_MakeAvailable(SDL3_ttf)
target_link_libraries(Syngine PUBLIC SDL3_ttf::SDL3_ttf)

if (MSVC AND TARGET Jolt)
    target_compile_options(Jolt PRIVATE /wd4865 /WX-) # Disable "the underlying type of ... will change when '/Zc:enumTypes' is specified on the command line" warning and don't treat as error
endif()

# Add the third party things to respective folders
# set_target_properties(SDL_uclibc PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(SDL3_test PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(SDL3-static PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(bgfx PROPERTIES FOLDER "ThirdParty/bgfx")
set_target_properties(bx PROPERTIES FOLDER "ThirdParty/bgfx")
set_target_properties(bimg PROPERTIES FOLDER "ThirdParty/bgfx")
set_target_properties(assimp PROPERTIES FOLDER "ThirdParty/assimp")
set_target_properties(Jolt PROPERTIES FOLDER "ThirdParty/JoltPhysics")
set_target_properties(lua PROPERTIES FOLDER "ThirdParty/sol2")
set_target_properties(SDL3_ttf-static PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(freetype PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(harfbuzz PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(plutosvg PROPERTIES FOLDER "ThirdParty/SDL")
set_target_properties(plutovg PROPERTIES FOLDER "ThirdParty/SDL")
if(MSVC) # these are windows only targets (i dont know man)
    set_target_properties(zlibstatic PROPERTIES FOLDER "ThirdParty/assimp")
    set_target_properties(UpdateAssimpLibsDebugSymbolsAndDLLs PROPERTIES FOLDER "Engine") # this sucks
endif()

set_target_properties(shaderc PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIGURATION>/tools") # shaderc is a tool, so put it in the tools folder

# Allow not building SynTools if not needed
option(SYNGINE_BUILD_TOOLS "Build Syngine Tools (Shader Compiler, Asset Packager)" ON)
if(SYNGINE_BUILD_TOOLS)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/tools ${CMAKE_BINARY_DIR}/tools EXCLUDE_FROM_ALL)
    if (WIN32)
        set_target_properties(syntools PROPERTIES
            WIN32_EXECUTABLE OFF
        )
    endif()
endif()

if(WIN32)
    # Since the root CMakeLists sets CMAKE_WIN32_EXECUTABLE, we need to ensure that
    # shaderc (a CLI tool) is built as a console application, not a GUI application.
    set_target_properties(shaderc PROPERTIES
        WIN32_EXECUTABLE OFF
    )
endif()

if(NOT TARGET shaderc)
    message(FATAL_ERROR "shaderc target not found. Ensure bgfx.cmake is properly included and configured.")
endif()

if(APPLE)
    set_target_properties(shaderc PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO") # Don't sign shaderc binary on macOS
endif()

if(MSVC)
    target_compile_options(Syngine PRIVATE
        /Zc:__cplusplus
        /Zc:preprocessor
    )
endif()

# Also ensure the BX_CONFIG_DEBUG preprocessor macro is set for Syngine
target_compile_definitions(Syngine PRIVATE
    "$<$<CONFIG:Debug>:BX_CONFIG_DEBUG=1>"
    "$<$<NOT:$<CONFIG:Debug>>:BX_CONFIG_DEBUG=0>"
)

# --- Include Directories ---
target_include_directories(Syngine
    PUBLIC
        # Engine public headers directory
        ${CMAKE_CURRENT_LIST_DIR}/include

        # Third-party headers needed by engine's public headers
        ${CMAKE_CURRENT_LIST_DIR}/third_party/SDL/include
        ${CMAKE_CURRENT_LIST_DIR}/third_party/bgfx.cmake/bgfx/include
        ${CMAKE_CURRENT_LIST_DIR}/third_party/bgfx.cmake/bx/include   # Often needed by bgfx headers
        ${CMAKE_CURRENT_LIST_DIR}/third_party/bgfx.cmake/bimg/include # Often needed by bgfx headers
        ${CMAKE_CURRENT_LIST_DIR}/third_party/assimp/include
        ${CMAKE_CURRENT_LIST_DIR}/third_party/JoltPhysics
        ${CMAKE_CURRENT_LIST_DIR}/third_party/sol2
        ${CMAKE_CURRENT_LIST_DIR}/third_party/sol2/include
        ${CMAKE_CURRENT_LIST_DIR}/
        ${CMAKE_CURRENT_LIST_DIR}/lib
    PRIVATE
        # Engine private headers/sources directory
        ${CMAKE_CURRENT_LIST_DIR}/src
)

# --- Link Libraries ---
# Link the targets created by add_subdirectory
target_link_libraries(Syngine PRIVATE
    SDL3::SDL3
    assimp::assimp
    bx
    bimg
    bgfx
    Jolt
    lua
    sol2
)

if(MSVC)
    target_link_libraries(Syngine PRIVATE dxgi.lib)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/cmake/clangd.cmake)
clangd(
    TARGET Syngine
    EXCLUDE_PATHS "third_party/*"
    OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}"
    INLAY_HINTS
    INLAY_DEDUCED_TYPES
    INLAY_PARAMETER_NAMES
)
