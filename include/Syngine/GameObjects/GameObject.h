// ╒═══════════════════════ GameObject.h ═╕
// │ Syngine                              │
// │ Created 2025-05-20                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once

#include <Syngine/Scene/GameObjectRegistry.h>
#include <Syngine/GameObjects/Component.h>
#include <Syngine/Utils/Serializer.h>
#include <Syngine/Utils/UUID.h>

#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <map>
#include <vector>
namespace Syngine {

template <typename T>
concept Component = std::derived_from<T, IComponent> && requires {
    { T::componentType } -> std::convertible_to<Syngine::ComponentTypeID>;
};

template <typename T, typename... Args>
concept ComponentConstructible =
    Component<T> && std::constructible_from<T, GameObject*, Args...>;

/// @brief GameObject class representing an entity in the game world, such as a
/// player, enemy, or item. They can have various components attached to them,
/// such as a mesh, physics, AI, etc.
/// @section GameObject
/// @nameoverride GameObject
/// @since v0.0.1
class GameObject {
  public:
    std::string name; //* Name of the GameObject, used for identification and
                      //* debugging.

    std::string type; //* Type of the GameObject, used for shaders.

    std::string gizmo; //* Gizmo type for rendering in the editor, e.g.,
                       //* "camera_render", "mesh_render"

    std::vector<std::string>
        tags; //* Tags for grouping and identifying GameObjects

    GameObject(const GameObject& other)            = delete;
    GameObject& operator=(const GameObject& other) = delete;
    GameObject(GameObject&& other)                 = delete;
    GameObject& operator=(GameObject&& other)      = delete;

    /// @brief Constructor for the GameObject class
    /// @param name Name of the GameObject
    /// @param type Type of the GameObject, defaults to "default"
    /// @internal
    /// @since v0.0.1
    GameObject(std::string              name,
               std::string              type,
               std::vector<std::string> initialTags);

    /// @brief Construct a registry-owned GameObject with a runtime UUID.
    /// @param name Name of the GameObject.
    /// @param type Type of the GameObject.
    /// @param initialTags Initial tags assigned to the GameObject.
    /// @param uuid Unique runtime UUID assigned by the registry.
    /// @internal
    /// @since v0.0.3
    GameObject(std::string              name,
               std::string              type,
               std::vector<std::string> initialTags,
               Syngine::UUID            uuid);

    /// @brief Construct from a DataNode, used for deserialization
    /// @param data DataNode representing the serialized GameObject
    /// @internal
    /// @since v0.0.1
    GameObject(const Serializer::DataNode& data);

    /// @brief Construct serialized data with a registry-assigned runtime UUID.
    /// @param data Serialized GameObject data.
    /// @param uuid Unique runtime UUID assigned by the registry
    /// (Syngine::UUID).
    /// @internal
    /// @since v0.0.3
    GameObject(const Serializer::DataNode& data, Syngine::UUID uuid);

    ~GameObject();

    // Operator overload yippee
    bool operator==(const GameObject& other) const {
        return m_uuid == other.m_uuid;
    }

    /// @brief Get the GameObject's runtime UUID.
    /// @return The runtime UUID, regenerated when an object is instantiated.
    /// @threadsafety safe
    /// @since v0.0.3
    const Syngine::UUID& GetID() const noexcept { return m_uuid; }

    /// @brief Get the GameObject's persistent authored identity.
    /// @return The persistent ID preserved by scene serialization.
    /// @threadsafety safe
    /// @since v0.0.3
    const Syngine::UUID& GetPersistentID() const noexcept {
        return m_persistentID;
    }

    /// @brief Check if the GameObject is active
    /// @return true if the GameObject is active, false otherwise
    /// @threadsafety safe
    /// @since v0.0.1
    inline bool IsActive() const noexcept { return this->isActive; }

    /// @brief Set the active state of the GameObject
    /// @param active true to set the GameObject as active, false to set it as
    /// inactive
    /// @threadsafety safe
    /// @since v0.0.1
    void SetActive(bool active = true) noexcept;

    /// @brief Get the tags of the GameObject
    /// @return Vector of tags of the GameObject
    /// @threadsafety safe
    /// @since v0.0.1
    inline std::vector<std::string> GetTags() const noexcept { return tags; }

    /// @brief Add a tag to the GameObject
    /// @param tag Tag to add
    /// @threadsafety not-safe
    /// @since v0.0.1
    void AddTag(const std::string& tag);

    /// @brief Remove a tag from the GameObject
    /// @param tag Tag to remove
    /// @threadsafety not-safe
    /// @since v0.0.1
    void RemoveTag(const std::string& tag);

    /// @brief Check if the GameObject has a specific tag
    /// @param tag Tag to check
    /// @return true if the tag exists, false otherwise
    /// @threadsafety safe
    /// @since v0.0.1
    bool HasTag(const std::string& tag) const;

    /// @brief Clear all tags from the GameObject
    /// @threadsafety not-safe
    /// @since v0.0.1
    void ClearTags();

    /// @brief Set the tags of the GameObject
    /// @param tags Vector of tags to set
    /// @threadsafety not-safe
    /// @since v0.0.1
    void SetTags(const std::vector<std::string>& tags);

    /// @brief Get the number of components attached to the GameObject
    /// @return Number of components attached to the GameObject
    /// @threadsafety safe
    /// @since v0.0.1
    size_t GetComponentCount() const noexcept;

    /// @brief Remove a component from the GameObject. Defers the actual removal
    /// to the end of the frame.
    /// @param type Type of the component to remove
    /// @return True if the component was removed successfully
    /// @threadsafety not-safe
    /// @since v0.0.1
    bool RemoveComponent(Syngine::ComponentTypeID type);

    /// @brief Check if the GameObject has a component of the specified type
    /// @param type Type of the component to check
    /// @return true if the component exists, false otherwise
    /// @threadsafety safe
    /// @since v0.0.1
    bool HasComponent(Syngine::ComponentTypeID type);

    /// @brief Get a component of the specified type
    /// @param type Type of the component to get
    /// @return Pointer to the component if it exists, nullptr otherwise
    /// @threadsafety not-safe
    /// @since v0.0.1
    IComponent* GetComponent(Syngine::ComponentTypeID type) const;

    /// @brief Restore a component from serialized data using its registered
    /// factory.
    /// @param type Component type to restore.
    /// @param data Serialized component state.
    /// @return The restored component, or nullptr if restoration failed.
    /// @threadsafety not-safe
    /// @since v0.0.3
    IComponent* RestoreComponent(Syngine::ComponentTypeID    type,
                                 const Serializer::DataNode& data);

    /// @brief Get a component of the specified type
    /// @tparam T Type of the component to get
    /// @return Pointer to the component if it exists, nullptr otherwise
    /// @threadsafety not-safe
    /// @since v0.0.1
    template <Component T> T* GetComponent() const;

    /// @brief Add a component to the GameObject
    /// @tparam T Type of the component to add
    /// @param args Arguments to pass to the component constructor
    /// @return Pointer to the added component if successful, nullptr otherwise
    /// @threadsafety not-safe
    /// @since v0.0.1
    template <typename T, typename... Args>
        requires ComponentConstructible<T, Args...>
    T* AddComponent(Args&&... args);

    /// @brief Get const access to the components map for iteration
    /// @return Const reference to the components map
    /// @threadsafety safe
    /// @since v0.0.1
    const std::map<ComponentTypeID, std::unique_ptr<IComponent>>&
    GetComponents() const {
        return components;
    }

    /// @brief Serialize the GameObject and its components into a DataNode for
    /// saving
    /// @return DataNode representing the serialized GameObject
    /// @threadsafety safe
    /// @since v0.0.1
    Serializer::DataNode Serialize() const;

    /// @brief Set the parent of the GameObject
    /// @param parent Pointer to the parent GameObject
    /// @threadsafety not-safe
    /// @since v0.0.1
    void SetParent(GameObject* parent);

    /// @brief Get the parent of the GameObject
    /// @return Pointer to the parent GameObject, or nullptr if there is no
    /// parent
    /// @threadsafety safe
    /// @since v0.0.1
    GameObject* GetParent() const;

    /// @brief Add a child GameObject to this GameObject
    /// @param child Pointer to the child GameObject to add
    /// @threadsafety not-safe
    /// @since v0.0.1
    void AddChild(GameObject* child);

    /// @brief Remove a child GameObject from this GameObject
    /// @param child Pointer to the child GameObject to remove
    /// @threadsafety not-safe
    /// @since v0.0.1
    void RemoveChild(GameObject* child);

    /// @brief Get the children of the GameObject
    /// @return Vector of pointers to the child GameObjects
    /// @threadsafety safe
    /// @since v0.0.2
    std::vector<GameObject*> GetChildren() const;

    /// @brief Checks if this object can become parented to the provided object
    /// @param potentialParent Pointer to the potential parent GameObject
    /// @return True if this object can be parented to the provided object,
    /// false otherwise
    /// @threadsafety safe
    /// @since v0.0.2
    bool CanBeParentedTo(const GameObject* potentialParent) const;

  private:
    Syngine::UUID m_uuid;
    Syngine::UUID m_persistentID;

    std::map<Syngine::ComponentTypeID, std::unique_ptr<Syngine::IComponent>>
        components; // Map of components attached to the GameObject

    bool isActive = true; // Whether the GameObject is active or not

    friend class GameObjectRegistry; // Allow GameObjectRegistry to access
                                     // private members
};

template <Component T> T* GameObject::GetComponent() const {
    auto it = this->components.find(T::componentType);
    if (it == this->components.end()) {
        return nullptr; // Component not found
    }

    return static_cast<T*>(it->second.get());
};

template <typename T, typename... Args>
    requires ComponentConstructible<T, Args...>
T* GameObject::AddComponent(Args&&... args) {
    auto type = T::componentType;
    if (components.contains(type)) return nullptr;

    // Forward the arguments to the component constructor
    std::unique_ptr<T> component =
        std::make_unique<T>(this, std::forward<Args>(args)...);

    T* raw = component.get();

    components[type] = std::move(component);
    Syngine::GameObjectRegistry::_NotifyComponentAdded(this, type);

    return raw;
}

} // namespace Syngine
