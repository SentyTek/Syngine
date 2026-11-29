// ╒═══════════════════════════ Core.cpp ═╕
// │ Syngine                              │
// │ Created 2025-04-22                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#elif __APPLE__
#include <sys/types.h>
#include <sys/sysctl.h>

#else
#include "sys/utsname.h"

#endif

#include <cstdint> // for miniscl

#define SCL_IMPL
#include "miniscl.hpp"

#include <Syngine/Core/Core.h>
#include <Syngine/Core/Logger.h>
#include <Syngine/Core/Input.h>
#include <Syngine/Scene/GameObjectRegistry.h>
#include <Syngine/Scene/ZoneSystem.h>
#include <Syngine/Graphics/Windowing.h>
#include <Syngine/Graphics/Rendering/Renderer.h>
#include <Syngine/Graphics/Rendering/RenderDirector.h>
#include <Syngine/Physics/PhysicsManager.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/GameObjects/AllComponents.h>
#include <Syngine/GameObjects/Component.h>
#include <Syngine/Utils/FsUtils.h>
#include <Syngine/Utils/Version.h>
#include <Syngine/Utils/Profiler.h>
#include <Syngine/Utils/SpecsHelpers.h>
#include <lib/imgui/backends/imgui_impl_bgfx.hpp>

#include <SDL3/SDL.h>

#include <bgfx/defines.h>

#include <filesystem>
#include <memory>
#include <string>
#include <cstdint>

using namespace Syngine;

Syngine::Core*          Syngine::Core::m_instance = nullptr;
Syngine::Core::Context* Syngine::Core::m_context  = nullptr;
Core::_internal         Syngine::Core::m_internal;
Core::_FrameCounter     Syngine::Core::m_frameCounter;

float                                   Syngine::Core::deltaTime     = 0.0f;
bool                                    Syngine::Core::m_shouldClose = false;
Core::FrameCounts                       Syngine::Core::m_frameCounts;
std::vector<std::function<void(int)>>   Syngine::Core::m_frameCallbacks;
std::vector<std::function<void(float)>> Syngine::Core::m_fixedUpdateCallbacks;

HardwareSpecs Syngine::Core::m_hardwareSpecs;
bool          Syngine::Core::m_gottenHardwareSpecs = false;

#ifdef SYN_IS_EDITOR
bool Syngine::Core::viewportHovered      = false;
bool Syngine::Core::viewportActive       = false;
bool Syngine::Core::mouseCaptureOverride = false;
#endif

Core::Core(const EngineConfig config) {
    if (m_instance) {
        Syngine::Logger::Fatal("Only one instance of Core is allowed.");
    }
    m_instance = this;

    Logger::_Init(config.gameName);
    Logger::Info("Starting " + config.gameName, false);

    // Check if required folders exist (shaders, meshes)
    // CheckRequiredFolders will abort if any folder is missing
    if (Syngine::_CheckRequiredFolders(config.headless)) {
        Syngine::Logger::LogF(
            LogLevel::INFO, false, "Using Syngine v%s", SYN_VERSION_STRING);
        m_context         = new Context();
        m_context->config = config;
    }
}

Core::~Core() {
    // Cleanup

    // Destroy all game objects first. This ensures components (like Billboards,
    // Meshes) release their BGFX resources (textures, buffers) before we shut
    // down the renderer.
    Syngine::GameObjectRegistry::Clear();

    if (m_context) {
        Serializer::_SaveCoreSettings(m_context->config.gameName);
        if (m_context->luaState) {
            m_context->luaState->DoFunction("onModUnload", 0, 0);
            m_context->luaState.reset();
        }
        if (m_context->synModels) {
            // Don't call _UnloadAllMeshes() here because
            // GameObjectRegistry::Clear() has already done it for us. Doing it
            // again causes a BGFX assertion errors due to double-freeing.
            // Please don't have orphaned meshes.
            m_context->synModels.reset();
        }
        if (m_context->renderer) {
            m_context->renderer.reset();
        }
        if (m_context->window) {
            m_context->window.reset();
        }
        if (m_context->physicsManager) {
            m_context->physicsManager->_Shutdown();
            m_context->physicsManager.reset();
        }
        if (m_context->sceneManager) {
            m_context->sceneManager->_Shutdown();
            m_context->sceneManager.reset();
        }
        m_instance = nullptr; // Reset the singleton instance
    }
    Logger::_Shutdown();
    delete m_context;
    m_context = nullptr;
}

bool Core::Initialize(const RendererConfig rendererConfig) {
    if (!m_context) {
        Syngine::Logger::Fatal(
            "Core not initialized properly. Context is null.");
        return false;
    }
    if (m_instance->m_context->synModels || m_instance->m_context->renderer ||
        m_instance->m_context->window) {
        Syngine::Logger::Fatal("Core is already initialized. Multiple calls to "
                               "Initialize() are not allowed.");
        return false;
    }

    try {
        Serializer::_LoadCoreSettings(m_context->config.gameName);

        // Initialize SDL
        // notably only init events when headless
        uint32_t sdlInitFlags = m_context->config.headless
                                    ? SDL_INIT_EVENTS
                                    : SDL_INIT_VIDEO | SDL_INIT_EVENTS;
        if (!SDL_Init(sdlInitFlags)) {
            Syngine::Logger::LogF(Syngine::LogLevel::FATAL,
                                  false,
                                  "Failed to initialize SDL: %s",
                                  SDL_GetError());
            return false;
        }

        // Initialize window and renderer if not headless
        if (!m_context->config.headless) {
            m_context->window = std::make_unique<Window>(m_context->config);
            if (!m_context->window) {
                Logger::Error(
                    "Failed to create window. Check the log for more details.");
            }

            m_context->renderer =
                std::make_unique<Renderer>(m_context->config.windowWidth,
                                           m_context->config.windowHeight,
                                           rendererConfig);
            if (!m_context->renderer) {
                Logger::Error("Failed to create renderer. Check the log for "
                              "more details.");
            }
        } else {
            Logger::Info(
                "Running in headless mode, skipping renderer initialization.");
        }

        Syngine::Logger::LogHardwareInfo();

        // Init all subsystems
        m_context->synModels = std::make_unique<AssimpLoader>();
        if (!m_context->synModels) {
            Logger::Error("Failed to create AssimpLoader. Check the log for "
                          "more details.");
        }

        if (m_context->config.usePhysics) {
            m_context->physicsManager = std::make_unique<Phys>();
            if (!m_context->physicsManager) {
                Logger::Error("Failed to create PhysicsManager. Check the log "
                              "for more details.");
            }
        } else {
            m_context->physicsManager = nullptr;
        }

        m_context->ZoneSystem = std::make_unique<ZoneSystem>();
        if (!m_context->ZoneSystem) {
            Logger::Error("Failed to create ZoneSystem. Check the log for "
                          "more details.");
        }

        if (m_context->config.usePhysics && m_context->physicsManager) {
            m_context->physicsManager->_Init();
        }

        if (m_context->config.useLua) {
            m_context->luaState =
                std::make_unique<LuaManager>(m_context->config.luaLibs);
            if (!m_context->luaState) {
                Logger::Error("Failed to create Lua state. Check the log for "
                              "more details.");
            } else {
                Logger::Log("Lua state initialized successfully.");
            }
        } else {
            m_context->luaState = nullptr;
        }

        m_context->sceneManager = std::make_unique<SceneManager>();
        if (!m_context->sceneManager) {
            Logger::Error("Failed to create SceneManager. Check the log for "
                          "more details.");
        }
    } catch (const std::exception& e) {
        Syngine::Logger::LogF(
            LogLevel::FATAL, false, "Failed to initialize Core: %s", e.what());
        return false;
    }

    // if we ever need to disable debug keybinds we can put this block into an
    // if statement
    {
        Logger::Log("Initializing debug keybinds");

        /*InputAction::RegisterAction("syngine.debugMode",
                                    "Toggle debug mode",
                                    "Debug",
                                    KeyBinding(Keycode::F1),
                                    { .onPressed = Core::_ToggleDebugEnabled
           });*/
        InputAction::RegisterAction("syngine.debugWireframes",
                                    "Toggle debug wireframes",
                                    "Debug",
                                    KeyBinding(Keycode::F1),
                                    { .onPressed = []() {
                                        Syngine::DebugModes modes =
                                            Core::GetDebugMode();
                                        modes.PhysWireframes =
                                            !modes.PhysWireframes;
                                        Core::SetDebugMode(modes);
                                    } });

        InputAction::RegisterAction("syngine.debugGizmos",
                                    "Toggle debug gizmos",
                                    "Debug",
                                    KeyBinding(Keycode::F2),
                                    { .onPressed = []() {
                                        Syngine::DebugModes m =
                                            Core::GetDebugMode();
                                        m.Gizmos = !m.Gizmos;
                                        Core::SetDebugMode(m);
                                    } });

        InputAction::RegisterAction("syngine.debugShadows",
                                    "Toggle debug shadows",
                                    "Debug",
                                    KeyBinding(Keycode::F3),
                                    { .onPressed = []() {
                                        Syngine::DebugModes m =
                                            Core::GetDebugMode();
                                        m.CSMBounds = !m.CSMBounds;
                                        Core::SetDebugMode(m);
                                    } });

        InputAction::RegisterAction("syngine.debugBoundingBoxes",
                                    "Toggle debug bounding boxes",
                                    "Debug",
                                    KeyBinding(Keycode::F4),
                                    { .onPressed = []() {
                                        Syngine::DebugModes m =
                                            Core::GetDebugMode();
                                        m.DrawBoundingBoxes =
                                            !m.DrawBoundingBoxes;
                                        Core::SetDebugMode(m);
                                    } });

        InputAction::RegisterAction(
            "syngine.reloadAssets",
            "Reload Assets",
            "",
            KeyBinding(Keycode::F5),
            { .onPressed = Core::_ReloadChangedAssets });

        InputAction::RegisterAction("syngine.reloadShaders",
                                    "Reload Shaders",
                                    "",
                                    KeyBinding(Keycode::F6),
                                    { .onPressed = Core::_ReloadShaders });

        InputAction::RegisterAction("syngine.reloadLua",
                                    "Reload Lua State",
                                    "",
                                    KeyBinding(Keycode::F7),
                                    { .onPressed = Core::_ReloadLua });

        InputAction::RegisterAction(
            "syngine.toggleFullscreen",
            "Toggles between fullscreen and windowed mode",
            "",
            KeyBinding(Keycode::F11),
            { .onPressed = []() {
                if (m_context && m_context->window) {
                    int currentMode = m_context->window->GetWindowMode();
                    // toggles windowed and borderless fullscreen. i dont like
                    // exclusive.
                    if (currentMode == 0) {
                        m_context->window->SetWindowMode(1);
                    } else {
                        m_context->window->SetWindowMode(0);
                    }
                    Logger::ToConsole("Put in mode %d",
                                      m_context->window->GetWindowMode());
                }
            } });
    }

    Logger::Info("Syngine initialized successfully", false);
    return true;
}

Syngine::Core*          Syngine::Core::Get() { return m_instance; }
Syngine::Core::Context* Syngine::Core::_GetContext() {
    return m_instance ? m_instance->m_context : nullptr;
}

Syngine::Phys* Core::GetPhysicsManager() {
    return m_context->physicsManager.get();
}

bool Core::IsRunning() {
    return !m_shouldClose && !m_context->window->ShouldClose();
}

void Core::SetSimulationState(bool simulate) { m_internal.simulate = simulate; }

bool Core::GetSimulationState() { return m_internal.simulate; }

bool Core::HandleEvents() {
    SYN_PROFILE_FUNCTION();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_QUIT:
            Logger::Info("Quit event received, will exit on next frame", true);
            m_shouldClose = true;
            break;
        case SDL_EVENT_WINDOW_RESIZED: {
            if (m_context->config.headless)
                break; // Should never happen, but just in case

            int         w, h;
            SDL_Window* resizedWindow =
                SDL_GetWindowFromID(event.window.windowID);
            SDL_GetWindowSizeInPixels(resizedWindow, &w, &h);

            if (w <= 0 || h <= 0) {
                Logger::Warn("Window resized to invalid dimensions: " +
                             std::to_string(w) + "x" + std::to_string(h));
                break;
            }
            if (w == Renderer::width && h == Renderer::height) {
                break; // No change in size
            }

            RenderDirector::SetResolutionFlag(w, h);
            break;
        }
        case SDL_EVENT_WINDOW_MINIMIZED: Window::_SetMinimized(true); break;
        case SDL_EVENT_WINDOW_RESTORED: Window::_SetMinimized(false); break;
        }

// Handle input events
// Editor will have ImGui take over keyboard/mouse sometimes where we should
// return early
#ifdef SYN_IS_EDITOR
        RenderDirector::m_uiDebug.HandleEvent(&event);

        // Gate keyboard and mouse events independently so a keyboard-only
        // capture (e.g. ImGui nav) can't also swallow mouse motion, and vice
        // versa. mouseCaptureOverride bypasses both gates entirely while the
        // editor camera is being dragged, so input keeps flowing even if the
        // cursor leaves the Scene viewport mid-drag. Release events (key/mouse
        // up) always pass through regardless of capture state, otherwise a
        // dropped release leaves an action stuck "held" forever.
        bool isMouseDown  = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        bool isMouseUp    = event.type == SDL_EVENT_MOUSE_BUTTON_UP;
        bool isMouseEvent = isMouseDown || isMouseUp ||
                            event.type == SDL_EVENT_MOUSE_MOTION ||
                            event.type == SDL_EVENT_MOUSE_WHEEL;
        bool isKeyDown    = event.type == SDL_EVENT_KEY_DOWN;
        bool isKeyUp      = event.type == SDL_EVENT_KEY_UP;
        bool isKeyEvent   = isKeyDown || isKeyUp;

        if (!mouseCaptureOverride && !isKeyUp && !isMouseUp) {
            if (isMouseEvent && RenderDirector::m_uiDebug.WantCaptureMouse() &&
                !viewportHovered) {
                // continue;
            }
            if (isKeyEvent && RenderDirector::m_uiDebug.WantCaptureKeyboard() &&
                !viewportActive) {
                // continue;
            }
        }
#endif

        InputAction::_HandleEvent(event);

        if (m_internal.simulate) {
            auto players = GameObjectRegistry::GetGameObjectsWithComponent(
                SYN_COMPONENT_PLAYER);
            for (auto go : players) {
                if (!go || !go->IsActive()) continue;
                PlayerComponent* pc = go->GetComponent<PlayerComponent>();
                if (!pc) continue;
                pc->_HandleInput(event);
            }
        }
    }
    return true;
}

bool Core::Update() {
    SYN_PROFILE_FUNCTION();

#if defined(SYN_TEST_MODE)
    // During testing, it's a fixed 20ms per frame
    deltaTime = 0.02f;
#else
    if (m_internal.last == 0) {
        // Prime the timer so the first frame doesn't accumulate a huge dt.
        m_internal.now  = SDL_GetPerformanceCounter();
        m_internal.last = m_internal.now;
        deltaTime       = 0.0f;
        return true;
    }

    m_internal.last = m_internal.now;
    m_internal.now  = SDL_GetPerformanceCounter();
    deltaTime       = (m_internal.now - m_internal.last) /
                      (float)SDL_GetPerformanceFrequency();
#endif

    // Cap dt after stalls (breakpoints, app suspend) to avoid runaway
    // fixed-step loops.
    if (deltaTime > 0.25f) {
        deltaTime = 0.25f;
    }

    m_frameCounts.updates++;

    // Run component updates every frame so camera and visual state are not
    // locked to the fixed physics tick rate.
    auto& allGameObjects = GameObjectRegistry::GetAllGameObjects();
    {
        SYN_PROFILE_SCOPE("Component Updates")
        for (auto& [id, go] : allGameObjects) {
            if (!go.IsActive()) continue;
            auto& components = go.GetComponents();
            for (auto& [typeId, component] : components) {
                if (component && component->IsEnabled()) {
                    component->Update(deltaTime);
                }
            }
        }
    }

    m_internal.accumulator += deltaTime;
    const float fixedDeltaTime = m_internal.DEFAULT_PHYSICS_TIMESTEP;
    while (m_internal.accumulator >= m_internal.DEFAULT_PHYSICS_TIMESTEP) {
        SYN_PROFILE_SCOPE("Fixed Update");
        // Do tick
        if (m_internal.simulate) {
            // Physics step
            if (m_context->physicsManager) {
                m_context->physicsManager->_Update(
                    fixedDeltaTime, m_internal.DEFAULT_PHYSICS_STEPS);
            }

            // Update zones
            m_context->ZoneSystem->_UpdateZones();
        }

        // Tick Lua scripts
        if (m_context->luaState) {
            SYN_PROFILE_SCOPE("Modded Lua Tick")
            m_context->luaState->DoTick(
                fixedDeltaTime, fixedDeltaTime, m_internal.simulate);
        }

        // Call fixed update callbacks
        for (auto& callback : m_fixedUpdateCallbacks) {
            if (callback) {
                callback(fixedDeltaTime);
            }
        }

        m_internal.accumulator -= fixedDeltaTime;
        m_frameCounter.physCounter++;

        // Update frame counter and log FPS/TPS every second regardless of
        // simulation state
        m_frameCounter.Update(fixedDeltaTime,
                              m_internal.simulate,
                              GameObjectRegistry::GetGameObjectCount());
    }

    // Run one post-physics sync per frame so render/camera-facing state tracks
    // the latest simulation result even when physics doesn't tick this frame
    // TODO: Take another look at just commenting out this branch.
    // if (m_internal.simulate) {
    // SYN_PROFILE_SCOPE("Post Update")
    for (auto& [id, go] : allGameObjects) {
        if (!go.IsActive()) continue;
        auto& components = go.GetComponents();
        for (auto& [typeId, component] : components) {
            if (component && component->IsEnabled()) {
                component->PostPhysicsUpdate();
            }
        }
    }
    //}

    if (!Renderer::m_isRendering) {
        GameObjectRegistry::_RemoveQueuedObjects();
        GameObjectRegistry::_RemoveQueuedObjectComponents();
    }

    return true;
}

bool Core::Render() {
    SYN_PROFILE_FUNCTION();
    // Render the application
    if (Renderer::IsReady()) {
#ifdef SYN_IS_EDITOR
        RenderDirector::m_uiDebug.NewFrame();
#endif
        m_frameCounter.frameCount++;
        m_frameCounter.frameDisplay++;

        // Call render callbacks
        for (auto& callback : m_frameCallbacks) {
            if (callback) {
                callback(m_frameCounter.frameCount);
            }
        }

        m_context->renderer->_RenderFrame(m_context->debug);
        m_frameCounts.drawnObjects.debug = RenderDirector::m_drawnCounts.debug;
        m_frameCounts.drawnObjects.sky   = RenderDirector::m_drawnCounts.sky;
        m_frameCounts.drawnObjects.forward =
            RenderDirector::m_drawnCounts.forward;
        m_frameCounts.drawnObjects.shadows =
            RenderDirector::m_drawnCounts.shadows;
        m_frameCounts.drawnObjects.billboard =
            RenderDirector::m_drawnCounts.billboard;
        m_frameCounts.drawnObjects.ui = RenderDirector::m_drawnCounts.ui;
        m_frameCounts.drawnObjects.culledFrustum =
            RenderDirector::m_drawnCounts.culledFrustum;
        m_frameCounts.drawnObjects.culledSize =
            RenderDirector::m_drawnCounts.culledSize;

#ifdef SYN_IS_EDITOR
        RenderDirector::m_uiDebug.EndFrame();
#endif
    }
    return true;
}

void Core::RunLua() {
    SYN_PROFILE_FUNCTION();
    // Do the lua script in appdata
    if (m_context->luaState) { // Also checks if lua is enabled
        std::string scriptPath =
            _GetAppDataPath(m_context->config.gameName).string() + "/init.lua";
        if (std::filesystem::exists(scriptPath)) {
            m_context->luaState->SafeFile(scriptPath);
        }
    }
}

Syngine::HardwareSpecs Core::GetSystemSpecifications() {
    if (!Renderer::IsReady()) {
        Syngine::Logger::Warn("Attempt to get hardware specs before renderer "
                              "is ready. This is not allowed.");
        return Syngine::HardwareSpecs();
    }

    // Getting the hardware is expensive, so only do it once
    if (m_gottenHardwareSpecs) {
        return m_hardwareSpecs;
    }

    Syngine::HardwareSpecs specs;
#ifdef _WIN32
    // On Windows, gather system information using Windows API
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);

    // Get OS
    const char* platform = SDL_GetPlatform();
    specs.osName         = std::string(platform);

    specs.cpuModel = Syngine::_GetCPUName();

    // Get arch
    std::string cpuArch;
    switch (sysInfo.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64: cpuArch = "x64"; break;
    case PROCESSOR_ARCHITECTURE_INTEL: cpuArch = "x86"; break;
    case PROCESSOR_ARCHITECTURE_ARM: cpuArch = "ARM"; break;
    case PROCESSOR_ARCHITECTURE_ARM64: cpuArch = "ARM64"; break;
    default: cpuArch = "Unknown"; break;
    }
    specs.cpuArch  = cpuArch;
    specs.cpuCores = sysInfo.dwNumberOfProcessors;

    // Get total physical memory
    MEMORYSTATUSEX statex;
    statex.dwLength = sizeof(statex);
    GlobalMemoryStatusEx(&statex);
    specs.ramMB = (int)(statex.ullTotalPhys / (1024 * 1024));

#elif __APPLE__
    // On macOS, gather system information using sysctl
    specs.osName = "macOS";
    try {
        specs.cpuModel = Syngine::_GetCPUName();

        // Get logical CPU count
        int    cpuProc = 0;
        size_t size    = sizeof(cpuProc);
        sysctlbyname("machdep.cpu.core_count", &cpuProc, &size, NULL, 0);
        specs.cpuCores = cpuProc;

        // Get RAM info
        uint64_t ramSize = 0;
        size             = sizeof(ramSize);
        sysctlbyname("hw.memsize", &ramSize, &size, NULL, 0);
        specs.ramMB = ramSize / (1024 * 1024);
    } catch (const std::exception& e) {
        specs.ramMB = 0;
    }

#else
    // Get OS
    struct utsname sysInfo;
    if (uname(&sysInfo) < 0) {
        specs.osName = "Unknown";
        return specs;
    }
    specs.osName =
        std::string(sysInfo.sysname) + " " + std::string(sysInfo.release);

    // Get CPU info (name, architecture, etc.)
    specs.cpuModel = Syngine::_GetCPUName();

    specs.cpuArch = std::string(sysInfo.machine);

    // Get number of processors
    long numProcessors = sysconf(_SC_NPROCESSORS_ONLN);
    specs.cpuCores     = numProcessors;

    // Get total physical memory
    long totalMemory = sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGE_SIZE);
    specs.ramMB      = totalMemory / (1024 * 1024);
#endif

    // Get display size
    SDL_DisplayID dId =
        SDL_GetDisplayForWindow(m_context->window->_GetSDLWindow());
    if (dId == 0) {
        Logger::Error("Failed to get display for window: " +
                      std::string(SDL_GetError()));
        specs.screenWidth  = 0;
        specs.screenHeight = 0;
    } else {
        SDL_DisplayMode disMode = *SDL_GetCurrentDisplayMode(dId);
        specs.screenWidth       = disMode.w;
        specs.screenHeight      = disMode.h;
    }

    // Get window resolution
    int w, h;
    SDL_GetWindowSize(m_context->window->_GetSDLWindow(), &w, &h);
    specs.winWidth  = w;
    specs.winHeight = h;

    // Get various GPU info from bgfx
    const bgfx::Caps* caps = bgfx::getCaps();
    if (caps) {
        specs.gpuVendorID     = _FormatGpuVendorIdHex(caps->vendorId);
        specs.gpuName         = _TryGetGpuName(caps);
        specs.maxTextureSize  = caps->limits.maxTextureSize;
        specs.supportsCompute = (caps->supported & BGFX_CAPS_COMPUTE) != 0;
        specs.supports3DTextures =
            (caps->supported & BGFX_CAPS_TEXTURE_3D) != 0;
        specs.supportsTexArrays =
            (caps->supported & BGFX_CAPS_TEXTURE_2D_ARRAY) != 0;
    } else {
        specs.gpuVendorID        = "Unknown";
        specs.gpuName            = "Unknown";
        specs.maxTextureSize     = 0;
        specs.supportsCompute    = false;
        specs.supports3DTextures = false;
        specs.supportsTexArrays  = false;
    }

    m_hardwareSpecs       = specs;
    m_gottenHardwareSpecs = true;
    return specs;
}

void Core::_ReloadChangedAssets() {
    for (auto& go :
         GameObjectRegistry::GetGameObjectsWithComponent(SYN_COMPONENT_MESH)) {
        MeshComponent* mc = go->GetComponent<MeshComponent>();
        if (!mc) continue;
        ModelData& mesh = mc->modelData;
        if (!mesh.valid || mc->m_bundlePath.empty()) continue;
        if (mesh.lastWriteTime != std::filesystem::last_write_time(
                                      _ResolveOSPath(mc->m_bundlePath))) {
            mc->ReloadMesh();
        }
    }
}

void Core::_ReloadShaders() {
    RenderDirector::m_collectedresources = false;
    ShaderManager::ReloadAllShaders();
}

void Core::_ReloadLua() {
    if (m_context->luaState) {
        m_context->luaState->_ReloadLuaState();
        std::string scriptPath =
            _GetAppDataPath(m_context->config.gameName).string() + "/init.lua";
        if (std::filesystem::exists(scriptPath)) {
            m_context->luaState->SafeFile(scriptPath);
        }
    }
}

// DEPRECATED - in favor of the new input system
void Core::_HandleKeyEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN) {
        switch (event.key.key) {
        // Toggle debug modes
        case SDLK_F1: {
            // Toggle physics wireframes
            this->m_context->debug.PhysWireframes =
                !this->m_context->debug.PhysWireframes;
            if (this->m_context->debug.PhysWireframes) {
                Syngine::Logger::Info("Physics wireframes enabled");
            } else {
                Syngine::Logger::Info("Physics wireframes disabled");
            }
            break;
        }
        case SDLK_F2: {
            // Toggle gizmos
            this->m_context->debug.Gizmos = !this->m_context->debug.Gizmos;
            if (this->m_context->debug.Gizmos) {
                Syngine::Logger::Info("Gizmos enabled");
            } else {
                Syngine::Logger::Info("Gizmos disabled");
            }
            break;
        }
        case SDLK_F3: {
            // Toggle CSM bounds
            this->m_context->debug.CSMBounds =
                !this->m_context->debug.CSMBounds;
            if (this->m_context->debug.CSMBounds) {
                Syngine::Logger::Info("CSM Bounds enabled");
            } else {
                Syngine::Logger::Info("CSM Bounds disabled");
            }
            break;
        }
        case SDLK_F5: {
            // Reload changed assets
            for (auto& go : GameObjectRegistry::GetGameObjectsWithComponent(
                     SYN_COMPONENT_MESH)) {
                MeshComponent* mc = go->GetComponent<MeshComponent>();
                if (!mc) continue;
                ModelData& mesh = mc->modelData;
                if (!mesh.valid) continue;
                if (mesh.lastWriteTime !=
                    std::filesystem::last_write_time(mc->m_bundlePath)) {
                    mc->ReloadMesh();
                }
            }
            break;
        }
        case SDLK_F6: {
            // Reload all shaders
            ShaderManager::ReloadAllShaders();
        }
        }
    }
}
