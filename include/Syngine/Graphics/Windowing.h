// ╒══════════════════vvvvvv Windowing.h ═╕
// │ Syngine                              │
// │ Created 2025-08-05                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once
#include "Syngine/Core/Core.h"
#include "SDL3/SDL_video.h"
#include <string_view>
#include <string>

namespace Syngine {

/// @brief Manages all of the windowing operations
/// @section Window
/// @internal
class Window {
  public:
    /// @brief Constructor for the Window class
    /// @param config Engine configuration options
    /// @throws std::runtime_error if initialization fails (e.g.,
    /// SDL_CreateWindow() fails or missing files)
    /// @threadsafety not-safe
    /// @since v0.0.1
    Window(const EngineConfig& config);
    ~Window();

    /// @brief Checks if the window should close.
    /// @return True if the window should close, false otherwise
    /// @threadsafety safe
    /// @since v0.0.1
    bool ShouldClose() const noexcept;

    /// @brief Gets the width of the window.
    /// @return The width of the window in pixels.
    /// @threadsafety not-safe
    /// @since v0.0.1
    int GetWidth() const noexcept;

    /// @brief Gets the height of the window.
    /// @return The height of the window in pixels.
    /// @threadsafety not-safe
    /// @since v0.0.1
    int GetHeight() const noexcept;

    /// @brief Gets the aspect ratio of the window.
    /// @return The aspect ratio of the window.
    /// @threadsafety not-safe
    /// @since v0.0.1
    float GetAspectRatio() const noexcept;

    /// @brief Sets the title of the window.
    /// @param title The new title of the window.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static void SetTitle(const std::string_view& title);

    /// @brief Sets the state of the window (bordered, borderless,
    /// exclusive fullscreen)
    /// @param mode The new window mode. 0 = bordered, 1 = borderless
    /// fullscreen, 2 = exclusive fullscreen
    /// @threadsafety not-safe
    /// @since v0.0.1
    static void SetWindowMode(int mode);

    /// @brief Gets the current window mode.
    /// @return The current window mode. 0 = bordered, 1 = borderless
    /// fullscreen, 2 = exclusive fullscreen
    /// @threadsafety not-safe
    /// @since v0.0.1
    static int GetWindowMode() { return m_windowMode; }

    /// @brief Show or hide the window.
    /// @param visible True to show the window, false to hide it.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static void SetWindowVisible(bool visible);

    /// @brief Checks if the window is currently visible.
    /// @return True if the window is visible, false otherwise.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static bool IsWindowVisible();

    /// @brief Sets the visibility of the mouse cursor. Also restricts the mouse
    /// to the window, but still does movement events even when on the edge of
    /// the window.
    /// @param visible True to show the cursor, false to hide it.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static void SetMouseCursorVisible(bool visible);

    /// @brief Gets the current position of the mouse cursor.
    /// @return A Vector2 representing the X and Y position of the mouse cursor.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static Math::Vector2 GetMousePosition();

    /// @brief Sets the current position of the mouse cursor.
    /// @param position A Vector2 representing the new X and Y position of the
    /// mouse cursor.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static void SetMousePosition(const Math::Vector2& position);

    /// @brief Sets the window's close state.
    /// @param enabled True to close the window, false to keep it open.
    /// @threadsafety not-safe
    /// @since v0.0.1
    /// @internal
    static void _SetShouldClose(bool enabled) noexcept;

    /// @brief Sets the window's context creation state.
    /// @param enabled True to create the context, false to destroy it.
    /// @threadsafety not-safe
    /// @since v0.0.1
    /// @internal
    static void _SetContextCreated(bool enabled) noexcept;

    /// @brief Gets the SDL window pointer
    /// @return The SDL window pointer.
    /// @threadsafety read-only
    /// @since v0.0.1
    /// @internal
    static SDL_Window* _GetSDLWindow() noexcept;

    /// @brief Gets the window dimensions loaded from the engine settings.
    /// @param width Receives the configured width.
    /// @param height Receives the configured height.
    /// @threadsafety not-safe
    /// @since v0.0.3
    /// @internal
    static void _GetConfiguredWindowSize(int& width, int& height) noexcept;

    /// @brief Controls whether renderer resizes update saved window dimensions.
    /// @param enabled True to remember window dimensions.
    /// @threadsafety not-safe
    /// @since v0.0.3
    /// @internal
    static void _SetRememberWindowSize(bool enabled) noexcept;

    /// @brief Checks if the window is currently minimized.
    /// @return True if the window is minimized, false otherwise.
    /// @threadsafety not-safe
    /// @since v0.0.1
    static bool IsWindowMinimized();

  private:
    static std::string m_title;
    static bool        m_contextCreated;
    static bool        m_shouldClose;
    static int         m_windowMode;
    static SDL_Window* m_window;
    static bool        m_minimized;
    static bool        m_rememberWindowSize;

    static void _SetMinimized(bool minimized) noexcept;
    friend class Core;
    friend class RenderDirector;
};

} // namespace Syngine
