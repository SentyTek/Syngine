// ╒═══════════════ BillboardComponent.h ═╕
// │ Syngine                              │
// │ Created 2025-12-16                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once
#include <Syngine/GameObjects/Component.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/Graphics/Resources/MaterialManager.h>
#include <Syngine/Math/Math.hpp>
#include "Syngine/GameObjects/Components/TransformComponent.h"

#include <bgfx/bgfx.h>

#include <string>

namespace Syngine {

/// @brief Enum that describes how a billboard should render
/// @section BillboardComponent
/// @since v0.0.1
enum class BillboardMode {
    CAMERA_ALIGNED = 0, //* Always faces the camera
    AXIS_Y_ALIGNED = 1, //* Rotates around Y (vertical) axis only
    FIXED          = 2, //* No rotation, fixed orientation
    COUNT          = 3  //* Number of billboard modes (for validation)
};

/// @brief Syngine Billboard Component. The BillboardComponent is used to
/// represent a 2D model in the 3D game world.
/// @section BillboardComponent
/// @nameoverride BillboardComponent
/// @classprefix myBillboard.
/// @since v0.0.1
class BillboardComponent : public Syngine::IComponent {

    BillboardMode m_mode =
        BillboardMode::CAMERA_ALIGNED; //* Billboard rendering mode

    bgfx::TextureHandle m_texture =
        BGFX_INVALID_HANDLE;   //* Texture handle for the billboard
    std::string m_texturePath; //* Path to the billboard texture
    std::string m_bundlePath;  //* Path to the shader bundle containing the
                               // billboard texture

    MaterialInstance
        m_material; //* Material instance used for rendering the billboard

    Math::Vector3 m_rot =
        Math::Vector3(); //* Rotation around X, Y, Z axes in radians

    bgfx::TextureHandle     _GetTexture() const { return this->m_texture; }
    MaterialInstance&       _GetMaterial() { return this->m_material; }
    const MaterialInstance& _GetMaterial() const { return this->m_material; }
    bool                    _SetTexture(const std::string& bundlePath,
                                        const std::string& texturePath);

    friend class RenderDirector; // RenderDirector needs access to private
                                 // members for rendering
  public:
    float size            = 1.0f; //* Size of the billboard
    bool  receiveShadows  = true; //* Whether the billboard receives shadows
    bool  receiveSunLight = true; //* Whether the billboard receives sunlight

    static constexpr Syngine::ComponentTypeID componentType =
        SYN_COMPONENT_BILLBOARD; //* Billboard component type

    /// @brief Construct a new Billboard Component object
    /// @param owner Pointer to the owner GameObject
    /// @param texturePath Path to the billboard texture
    /// @param mode Billboard rendering mode
    /// @param size Size of the billboard
    /// @since v0.0.1
    /// @note The texturePath should be a valid path to a texture file, relative
    /// to the game's assets directory. owner GO handled by the ECS.
    BillboardComponent(GameObject*   owner,
                       std::string   texturePath,
                       BillboardMode mode = BillboardMode::CAMERA_ALIGNED,
                       float         size = 1.0f);

    /// @brief Construct a new Billboard Component objects
    /// @param owner Pointer to the owner GameObject
    /// @param bundlePath Path to the shader bundle containing the billboard
    /// texture
    /// @param textureName Name of the texture within the shader bundle
    /// @param mode Billboard rendering mode
    /// @param size Size of the billboard
    /// @since v0.0.1
    /// @note The bundlePath should be a valid path to a shader bundle file,
    /// relative to the game's assets directory. The textureName should be the
    /// name of a texture contained within that shader bundle. owner GO handled
    /// by the ECS.
    BillboardComponent(GameObject*   owner,
                       std::string   bundlePath,
                       std::string   textureName,
                       BillboardMode mode = BillboardMode::CAMERA_ALIGNED,
                       float         size = 1.0f);

    BillboardComponent(const BillboardComponent& other, GameObject* owner);
    BillboardComponent(const BillboardComponent& other) = delete;
    BillboardComponent& operator=(const BillboardComponent& other);

    ~BillboardComponent();

    /// @brief Get the type of this component
    /// @return The component type as an enum value
    ComponentTypeID             GetComponentType() override;
    std::unique_ptr<IComponent> Clone(GameObject* owner) const override {
        return std::make_unique<BillboardComponent>(*this, owner);
    }

    /// @brief Serializes the BillboardComponent to a data node
    /// @return A pointer to the serialized data node representing the
    /// BillboardComponent's state
    Serializer::DataNode Serialize() const override;
    bool                 Deserialize(const Serializer::DataNode& data) override;

    /// @brief Initialize the billboard component
    /// @param bundlePath Path to the shader bundle containing the billboard
    /// texture
    /// @param texturePath Path to the billboard texture
    /// @note This should only be called when the component is added to a
    /// GameObject
    /// @since v0.0.1
    /// @internal
    void Init(const std::string& bundlePath, const std::string& texturePath);

    /// @brief Update the billboard component. Unused.
    /// @param deltaTime Time elapsed since the last update, in seconds
    /// @since v0.0.1
    void Update(float deltaTime) override {};

    /// @brief Set rotation around X, Y, Z axes
    /// @param rot Rotation around X axis in radians
    void SetRotX(float rotX) { this->m_rot.setX(rotX); }

    /// @brief Set rotation around X, Y, Z axes
    /// @param rotY Rotation around Y axis in radians
    void SetRotY(float rotY) { this->m_rot.setY(rotY); }

    /// @brief Set rotation around X, Y, Z axes
    /// @param rotZ Rotation around Z axis in radians
    void SetRotZ(float rotZ) { this->m_rot.setZ(rotZ); }

    /// @brief Set rotation around X, Y, Z axes
    /// @param rot The rotation vector containing rotation around X, Y, Z axes
    /// in radians
    void SetRot(const Math::Vector3& rot) { this->m_rot = rot; }

    /// @brief Get rotation around X, Y, Z axes
    /// @return Math::Vector3 The rotation vector containing rotation around X,
    /// Y, Z axes in radians
    Math::Vector3 GetRot() const { return this->m_rot; }

    /// @brief Get the billboard mode
    /// @return BillboardMode The billboard rendering mode
    BillboardMode GetMode() const { return this->m_mode; }

    /// @brief Set the billboard mode
    /// @param mode The billboard rendering mode
    void SetMode(BillboardMode mode) { this->m_mode = mode; }

    /// @brief Get the bundle path of the billboard
    /// @return std::string The path to the bundle file
    std::string GetBundlePath() const { return this->m_bundlePath; }

    /// @brief Get the texture path of the billboard
    /// @return std::string The path to the texture file
    std::string GetTexturePath() const { return this->m_texturePath; }

    /// @brief Replace the billboard texture with a file on disk.
    /// @param texturePath Path to the image file.
    /// @return True if the image was loaded.
    /// @threadsafety not-safe
    /// @since v0.0.3
    bool SetTextureFromFile(const std::string& texturePath);

    /// @brief Get this billboard's mutable material instance.
    MaterialInstance&       GetMaterialInstance() { return m_material; }
    const MaterialInstance& GetMaterialInstance() const { return m_material; }

    /// @brief Get the min bounds of the billboard's bounding box
    /// @return Vector3 The minimum corner of the bounding box
    inline Math::Vector3 GetMinBounds() const {
        auto* t = this->m_owner->GetComponent<TransformComponent>();
        if (!t) return Math::Vector3();
        Math::Vector3 pos = t->GetWorldPosition();
        return Math::Vector3(pos.x() - this->size * 0.5f,
                             pos.y() - this->size * 0.5f,
                             pos.z() - this->size * 0.5f);
    }

    /// @brief Get the max bounds of the billboard's bounding box
    /// @return Vector3 The maximum corner of the bounding box
    inline Math::Vector3 GetMaxBounds() const {
        auto* t = this->m_owner->GetComponent<TransformComponent>();
        if (!t) return Vector3();
        Vector3 pos = t->GetWorldPosition();
        return Vector3(pos.x() + this->size * 0.5f,
                       pos.y() + this->size * 0.5f,
                       pos.z() + this->size * 0.5f);
    }
};

} // namespace Syngine
