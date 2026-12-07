// ╒══════════════════ PlayerComponent.h ═╕
// │ Syngine                              │
// │ Created 2025-05-29                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once
#include <Syngine/GameObjects/Component.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/Graphics/Rendering/Renderer.h>
#include <Syngine/Physics/PhysicsManager.h>
#include <Syngine/Utils/Serializer.h>

#include <bx/math.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_events.h>
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/Character.h>

namespace Syngine {
// Forward declaration of TransformComponent
class TransformComponent;

/// @brief Enum representing the different states a player can be in. Each state
/// corresponds to a specific action or condition of the player
/// @section PlayerComponent
enum class PlayerState {
    IDLE      = 0,
    WALKING   = 1,
    SPRINTING = 2,
    CROUCHING = 3,
    FALLING   = 4,
    SLIDING   = 5,
    CLIMBING  = 6,
    SWIMMING  = 7,
    DEAD      = 8,
    SLEEPING  = 9,
    SITTING   = 10,
    INVALID   = 11,
};

/// @brief PlayerComponent is responsible for handling player input, movement,
/// and state. It manages the player's position, rotation, and interactions with
/// the game world.
/// @section PlayerComponent
/// @nameoverride PlayerComponent
/// @since v0.0.1
class PlayerComponent : public Syngine::IComponent {
  public:
    static constexpr Syngine::ComponentTypeID componentType =
        SYN_COMPONENT_PLAYER; //* Player component type

    /// @brief Constructor for PlayerComponent
    /// @param owner The GameObject that owns this component.
    /// @param camera The camera component to use for the player.
    /// @param win The SDL window for the player.
    /// @note This should only be called by GameObject::AddComponent<T>()
    /// @since v0.0.1
    /// @internal
    PlayerComponent(GameObject* owner, Syngine::CameraComponent* camera);

    PlayerComponent(const PlayerComponent& other, GameObject* owner);
    PlayerComponent(const PlayerComponent& other) = delete;
    PlayerComponent& operator=(const PlayerComponent& other) = delete;

    ~PlayerComponent();

    /// @brief Gets the component type
    /// @return The component type of this component.
    /// @threadsafety read-only
    /// @since v0.0.1
    Syngine::ComponentTypeID GetComponentType() override;

    /// @brief Clone the PlayerComponent
    /// @return A unique pointer to the cloned PlayerComponent
    std::unique_ptr<IComponent> Clone(GameObject* owner) const override {
        return std::make_unique<PlayerComponent>(*this, owner);
    }

    /// @brief Serializes the PlayerComponent to a data node
    /// @return A pointer to the serialized data node representing the
    /// PlayerComponent's state
    Serializer::DataNode Serialize() const override;
    bool                 Deserialize(const Serializer::DataNode& data) override;
    void OnComponentRemoved(GameObject* owner, IComponent* component) override;
    void OnComponentAdded(GameObject* owner, IComponent* component) override;

    /// @brief Get the camera currently used by this player.
    /// @return The camera, or nullptr if unavailable.
    /// @since v0.0.3
    CameraComponent* GetCamera() const noexcept { return m_camera; }

    /// @brief Change the camera used by this player.
    /// @param camera The camera to use.
    /// @return True if the camera was assigned.
    /// @threadsafety not-safe
    /// @since v0.0.3
    bool SetCamera(CameraComponent* camera);

    /// @brief Initializes the player component with camera, window, and physics
    /// manager.
    /// @param camera The camera component to use for the player.
    /// @param win The SDL window for the player.
    /// @param physicsManager The physics manager to use for the player.
    /// @note This should only be called when the component is added to a
    /// GameObject
    /// @threadsafety not-safe
    /// @since v0.0.1
    /// @internal
    void Init(Syngine::CameraComponent* camera);

    /// @brief Handles input events for the player component.
    /// @param event The SDL Events.
    /// @note This is called every time an input event occurs, such as key
    /// presses or mouse movements.
    /// @threadsafety not-safe
    /// @since v0.0.1
    /// @internal
    void _HandleInput(const SDL_Event& event);

    /// @brief Updates the player. Mostly handles movement, physics, and
    /// updating the state.
    /// @param deltaTime The time since the last update.
    /// @note This is called every frame to update the player's position,
    /// rotation, and state. Fetches keyboard state internally.
    /// @threadsafety not-safe
    /// @since v0.0.1
    void Update(float deltaTime) override;

    /// @brief Updates position and camera after physics simulation.
    /// @note This is called after the physics simulation to update the player's
    /// position and camera based on the physics simulation results.
    /// @threadsafety not-safe
    /// @since v0.0.1
    /// @internal
    void PostPhysicsUpdate() override;

    /// @brief Gets the current player state.
    /// @return The current player state.
    /// @threadsafety read-only
    /// @since v0.0.1
    PlayerState GetPlayerState() const;

    /// @brief Gets the player's world space rotation.
    /// @return Vector2, where x is the yaw and y is the pitch, in radians
    /// @threadsafety read-only
    /// @since v0.0.1
    Math::Vector2 GetRotation() const;

    /// @brief Sets the player's world space rotation.
    /// @param yaw The yaw rotation in radians.
    /// @param pitch The pitch rotation in radians.
    /// @threadsafety not-safe
    /// @since v0.0.1
    void SetRotation(float yaw, float pitch);

    /// @brief Sets the player's world space rotation.
    /// @param rotation Vector2, where x is the yaw and y is the pitch, in
    /// radians
    /// @threadsafety not-safe
    /// @since v0.0.1
    void SetRotation(Math::Vector2 rotation) {
        // Internal logic uses yaw and pitch separately, so it makes more sense
        // to call the other SetRotation function.
        SetRotation(rotation.x(), rotation.y());
    };

    /// @brief Reset the player component to its default state.
    /// @threadsafety not-safe
    /// @since v0.0.1
    void Reset();

    /// @brief Rebuilds the player character based on the current component
    /// settings.
    /// @threadsafety not-safe
    /// @since v0.0.1
    void RebuildCharacter();

    float maxPitchAngle =
        89.0f; //* Max vertical angle for the camera pitch (in degrees).

    float sprintMult   = 2.0f;   //* Multiplier for sprinting speed.
    float crouchSpeed  = 0.5f;   //* Speed when crouching.
    float moveSpeed    = 1.5f;   //* Default movement speed of the player.
    float mouseSens    = 0.002f; //* Mouse sensitivity for camera movement.
    float standHeight  = 2.0f;   //* Height of the player when standing.
    float crouchHeight = 1.0f;   //* Height of the player when crouching.
    float playerRadius = 0.35f;  //* Radius of the player collider.
    float slideDecay =
        4.5f; //* Rate at which sliding speed decays (Meters/second^2).
    float slideSpeedMult =
        1.45f; //* Multiplier for slide speed based on sprinting speed.

    bool enableMovement =
        true; //* Whether player movement is enabled (on by default).
    bool enableSliding =
        true; //* Whether player sliding is enabled (on by default).
    bool enableJumping =
        true; //* Whether player jumping is enabled (on by default).
    bool enableSprinting =
        true; //* Whether player sprinting is enabled (on by default).
    bool enableCrouching =
        true; //* Whether player crouching is enabled (on by default).

    float normalFov = 70.0f;  //* Normal field of view for the camera.
    float sprintFov = 90.0f;  //* Field of view when sprinting.
    float crouchFov = 60.0f;  //* Field of view when crouching.
    float slideFov  = 100.0f; //* Field of view when sliding.

  private:
    TransformComponent*       m_transform = nullptr;
    Syngine::CameraComponent* m_camera    = nullptr;
    Syngine::UUID             m_cameraOwnerId;
    SDL_Window*               m_window = nullptr;

    float m_targetEyeHeight =
        standHeight * 0.9f; // offset from feet to eye level. This is the target
                            // value that the actual eye height lerps towards
                            // for smooth crouching/standing transitions
    float m_crouchEyeHeight =
        crouchHeight *
        0.9f; // eye height when crouching, used for smooth transitions
    float m_targetMoveSpeed = 1.0f;
    float m_eyeHeight =
        m_targetEyeHeight; //* Current eye height, used for smooth
                           // crouching/standing transitions
    float m_realMoveSpeed = 1.0f;

    float m_currentPitch = 0.0f;
    float m_currentYaw   = 0.0f;

    PlayerState m_playerState     = PlayerState::IDLE;
    PlayerState m_prevPlayerState = PlayerState::IDLE;
    bool        m_simulate        = true;
    float       m_deltaTime       = 0.0f;

    // m_newVelocity stays as a JPH vec because it interacts directly with Jolt.
    // I feel it more natural to keep it as a Jolt type rather than converting
    // back and forth to a Syngine type.
    Math::Vector3 m_moveDirection;
    JPH::Vec3     m_newVelocity = {
        0.0f, 0.0f, 0.0f
    }; // New velocity to be applied to the character

    Syngine::Phys*           m_physicsManager = nullptr;
    JPH::Ref<JPH::Character> m_character;
};

} // namespace Syngine
