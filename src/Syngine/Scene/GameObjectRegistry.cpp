// ╒═════════════ GameObjectRegistry.cpp ═╕
// │ Syngine                              │
// │ Created 2025-07-24                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <Syngine/Scene/GameObjectRegistry.h>
#include <Syngine/Core/Core.h>
#include <Syngine/GameObjects/Component.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/GameObjects/Components/RigidbodyComponent.h>
#include <Syngine/GameObjects/Components/ZoneComponent.h>
#include <Syngine/GameObjects/Components/TransformComponent.h>
#include <Syngine/Graphics/Rendering/Renderer.h>
#include <Syngine/Scene/ZoneSystem.h>
#include <Syngine/Utils/UUID.h>
#include <utility>

namespace Syngine {

namespace {
void NotifyRemoved(GameObject* owner, IComponent* component) {
    if (component == Renderer::GetActiveCamera())
        Renderer::SetActiveCamera(nullptr);
    for (const auto& [type, dependent] : owner->GetComponents()) {
        if (dependent.get() != component)
            dependent->OnComponentRemoved(owner, component);
    }
    if (component->GetComponentType() == SYN_COMPONENT_CAMERA) {
        for (const auto& [id, object] :
             GameObjectRegistry::GetAllGameObjects()) {
            if (&object == owner) continue;
            for (const auto& [type, dependent] : object.GetComponents())
                dependent->OnComponentRemoved(owner, component);
        }
    }
}

void NotifyAdded(GameObject* owner, IComponent* component) {
    if (component->GetComponentType() == SYN_COMPONENT_CAMERA) {
        for (const auto& [id, object] :
             GameObjectRegistry::GetAllGameObjects()) {
            if (&object == owner) continue;
            for (const auto& [type, dependent] : object.GetComponents())
                dependent->OnComponentAdded(owner, component);
        }
    }
    for (const auto& [type, dependent] : owner->GetComponents())
        dependent->OnComponentAdded(owner, component);
}
} // namespace

// Static member initialization
std::unordered_map<Syngine::UUID, GameObject> GameObjectRegistry::m_AllObjects;
std::vector<GameObject*> GameObjectRegistry::m_PhysicsObjects;
std::vector<GameObject*> GameObjectRegistry::m_RenderableObjects;
std::vector<GameObject*> GameObjectRegistry::m_ScriptedObjects;
std::vector<GameObject*> GameObjectRegistry::m_Gizmos;
std::vector<GameObject*> GameObjectRegistry::m_queueToRemove;
std::vector<std::pair<GameObject*, Syngine::ComponentTypeID>>
    GameObjectRegistry::m_queueToRemoveComponents;

std::vector<DirectionalLightComponent*>
    GameObjectRegistry::m_DirectionalLights; // Directional lights for the
                                             // renderer

// Add/remove functions
GameObject&
GameObjectRegistry::CreateGameObject(std::string              name,
                                     std::string              type,
                                     std::vector<std::string> tags) noexcept {
    Syngine::UUID uuid;
    do {
        uuid = GenerateUUID();
    } while (m_AllObjects.contains(uuid));

    auto [it, inserted] = m_AllObjects.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(uuid),
        std::forward_as_tuple(
            std::move(name), std::move(type), std::move(tags), uuid));

    return it->second;
}

GameObject&
GameObjectRegistry::Instantiate(const Serializer::Prefab& prefab) noexcept {
    return Instantiate(prefab.rootGameObjectData);
}

GameObject& GameObjectRegistry::Instantiate(
    const Syngine::Serializer::DataNode& dataNode) noexcept {
    Syngine::UUID uuid;
    do {
        uuid = GenerateUUID();
    } while (m_AllObjects.contains(uuid));
    Serializer::DataNode rootData = dataNode;
    rootData["children"]          = Serializer::DataNode{};
    auto [it, inserted] =
        m_AllObjects.emplace(std::piecewise_construct,
                             std::forward_as_tuple(uuid),
                             std::forward_as_tuple(rootData, uuid));
    GameObject& root = it->second;
    if (dataNode.Has("children") && dataNode["children"].IsArray()) {
        const auto& children = dataNode["children"];
        for (size_t i = 0; i < children.Size(); ++i)
            root.AddChild(&Instantiate(children.At(i)));
    }
    return root;
}

GameObject* GameObjectRegistry::Restore(const Serializer::DataNode& dataNode,
                                        const Syngine::UUID&        uuid) {
    if (m_AllObjects.contains(uuid)) {
        Logger::Error(
            "Cannot restore GameObject: runtime ID is already in use");
        return nullptr;
    }
    Serializer::DataNode rootData = dataNode;
    rootData["children"]          = Serializer::DataNode{};
    auto [it, inserted] =
        m_AllObjects.emplace(std::piecewise_construct,
                             std::forward_as_tuple(uuid),
                             std::forward_as_tuple(rootData, uuid));
    GameObject* root = &it->second;
    if (dataNode.Has("children") && dataNode["children"].IsArray()) {
        const auto& children = dataNode["children"];
        for (size_t i = 0; i < children.Size(); ++i)
            root->AddChild(&Instantiate(children.At(i)));
    }
    return root;
}

bool GameObjectRegistry::CancelRemoval(const Syngine::UUID& uuid) noexcept {
    auto it = m_AllObjects.find(uuid);
    if (it == m_AllObjects.end()) return false;
    auto*      object  = &it->second;
    const auto oldSize = m_queueToRemove.size();
    std::erase(m_queueToRemove, object);
    return oldSize != m_queueToRemove.size();
}

bool GameObjectRegistry::IsRemovalPending(const Syngine::UUID& uuid) noexcept {
    auto it = m_AllObjects.find(uuid);
    return it != m_AllObjects.end() &&
           std::find(m_queueToRemove.begin(),
                     m_queueToRemove.end(),
                     &it->second) != m_queueToRemove.end();
}

bool GameObjectRegistry::IsComponentRemovalPending(
    GameObject* object, ComponentTypeID type) noexcept {
    return _IsComponentRemovalPending(object, type);
}

GameObject&
GameObjectRegistry::CloneGameObject(const GameObject& original) noexcept {
    GameObject& clone = CreateGameObject(
        original.name + "_clone", original.type, original.tags);
    clone.isActive = original.isActive;
    clone.gizmo    = original.gizmo;

    for (const auto& [type, component] : original.components) {
        auto clonedComponent     = component->Clone(&clone);
        clone.components[type]   = std::move(clonedComponent);

        _NotifyComponentAdded(&clone, type);
    }

    return clone;
}

void GameObjectRegistry::RemoveGameObject(GameObject* gameObject) noexcept {
    if (!gameObject) {
        return; // Null pointer, cannot remove
    }

    auto it = m_AllObjects.find(gameObject->GetID());
    if (it == m_AllObjects.end() || &it->second != gameObject) {
        return; // GameObject not found
    }

    // Tell children to delete themselves
    for (GameObject* child : gameObject->GetChildren()) {
        if (child) {
            RemoveGameObject(child);
        }
    }

    if (std::find(m_queueToRemove.begin(), m_queueToRemove.end(), gameObject) ==
        m_queueToRemove.end()) {
        m_queueToRemove.push_back(gameObject);
    }
}

void GameObjectRegistry::RemoveGameObjectByID(
    const Syngine::UUID& uuid) noexcept {
    auto it = m_AllObjects.find(uuid);
    if (it == m_AllObjects.end()) {
        return; // GameObject not found
    }

    RemoveGameObject(&it->second);
}

void GameObjectRegistry::Clear() noexcept {
    m_queueToRemove.clear();
    m_queueToRemoveComponents.clear();
    m_RenderableObjects.clear();
    m_PhysicsObjects.clear();
    m_ScriptedObjects.clear();
    m_Gizmos.clear();
    m_DirectionalLights.clear();
    m_AllObjects.clear();
}

void GameObjectRegistry::_RemoveQueuedObjects() noexcept {
    if (m_queueToRemove.empty()) return; // Nothing to remove
    for (GameObject* obj : m_queueToRemove) {
        std::erase_if(m_queueToRemoveComponents, [obj](const auto& queued) {
            return queued.first == obj;
        });
        for (const auto& [type, component] : obj->GetComponents())
            NotifyRemoved(obj, component.get());
        // Lambda to remove from indexed sublists. No, I do not like this either
        // reply: what's wrong with it?
        auto removeFrom = [&](std::vector<GameObject*>& vec) {
            vec.erase(std::remove(vec.begin(), vec.end(), obj), vec.end());
        };

        // If it has a zone component, clear it from all zones to prevent
        // dangling pointers in zone tracking
        if (obj->HasComponent(Syngine::SYN_COMPONENT_ZONE)) {
            auto* zoneComp = obj->GetComponent<ZoneComponent>();
            if (zoneComp) {
                // Unregister the zone from the ZoneSystem
                Core::_GetContext()->ZoneSystem->_UnregisterZone(zoneComp);
            }
        }

        // Remove from lists
        removeFrom(m_RenderableObjects);
        removeFrom(m_PhysicsObjects);
        removeFrom(m_ScriptedObjects);
        removeFrom(m_Gizmos);
        m_DirectionalLights.erase(
            std::remove(m_DirectionalLights.begin(),
                        m_DirectionalLights.end(),
                        obj->GetComponent<DirectionalLightComponent>()),
            m_DirectionalLights.end());
        m_AllObjects.erase(obj->GetID());
    }
    m_queueToRemove.clear(); // Clear the queue after processing
}

void GameObjectRegistry::_RemoveQueuedObjectComponents() noexcept {
    for (auto [object, type] : m_queueToRemoveComponents) {
        if (!object) return;

        auto removeFrom = [&](std::vector<GameObject*>& vec) {
            vec.erase(std::remove(vec.begin(), vec.end(), object), vec.end());
        };
        auto* directionalLight =
            type == Syngine::SYN_COMPONENT_LIGHT_DIRECTIONAL
                ? object->GetComponent<DirectionalLightComponent>()
                : nullptr;
        auto* component = object->GetComponent(type);
        if (!component) continue;
        NotifyRemoved(object, component);
        if (type == SYN_COMPONENT_TRANSFORM) {
            auto* transform = object->GetComponent<TransformComponent>();
            for (auto* child : object->GetChildren()) child->SetParent(nullptr);
            transform->SetParent(nullptr);
        }
        if (type == SYN_COMPONENT_ZONE)
            Core::_GetContext()->ZoneSystem->_UnregisterZone(
                object->GetComponent<ZoneComponent>());
        object->components.erase(type);

        switch (type) {
        case Syngine::SYN_COMPONENT_MESH:
        case Syngine::SYN_COMPONENT_TRANSFORM: // Trigger if either are removed
            if (!object->HasComponent(Syngine::SYN_COMPONENT_MESH) ||
                !object->HasComponent(Syngine::SYN_COMPONENT_TRANSFORM)) {
                removeFrom(m_RenderableObjects);
            }
            break;
        case Syngine::SYN_COMPONENT_RIGIDBODY:
            removeFrom(m_PhysicsObjects);
            break;
        case Syngine::SYN_COMPONENT_SCRIPT:
            removeFrom(m_ScriptedObjects);
            break;
        case Syngine::SYN_COMPONENT_CAMERA:
            if (object->HasComponent(
                    Syngine::SYN_COMPONENT_LIGHT_DIRECTIONAL)) {
                if (object->gizmo == "g_camera_render") {
                    object->gizmo = "g_light_sun";
                }
            } else {
                removeFrom(m_Gizmos);
                if (object->gizmo == "g_camera_render") {
                    object->gizmo = "none";
                }
            }
            break;
        case Syngine::SYN_COMPONENT_LIGHT_DIRECTIONAL:
            m_DirectionalLights.erase(std::remove(m_DirectionalLights.begin(),
                                                  m_DirectionalLights.end(),
                                                  directionalLight),
                                      m_DirectionalLights.end());
            if (object->HasComponent(Syngine::SYN_COMPONENT_CAMERA)) {
                if (object->gizmo == "g_light_sun") {
                    object->gizmo = "g_camera_render";
                }
            } else {
                removeFrom(m_Gizmos);
                if (object->gizmo == "g_light_sun") {
                    object->gizmo = "none";
                }
            }
            break;
        case Syngine::SYN_COMPONENT_ZONE: break;
        default: break; // No action for other component types
        }
    }
    m_queueToRemoveComponents.clear(); // Clear the queue after processing
}

// Getters
const GameObject*
GameObjectRegistry::GetGameObjectByName(std::string_view name) noexcept {
    // Iterate through all GameObjects to find the first match by name
    for (const auto& pair : m_AllObjects) {
        if (pair.second.name == name) {
            return &pair.second;
        }
    }
    return nullptr; // Return nullptr if not found
}

std::vector<GameObject*>
GameObjectRegistry::GetGameObjectsByType(std::string_view type) noexcept {
    std::vector<GameObject*> result;
    for (auto& pair : m_AllObjects) {
        if (pair.second.type == type) {
            result.push_back(&pair.second);
        }
    }
    return result; // Return all GameObjects of the specified type
}

const GameObject*
GameObjectRegistry::GetGameObjectByID(const Syngine::UUID& id) noexcept {
    auto it = m_AllObjects.find(id);
    if (it != m_AllObjects.end()) {
        return &it->second; // Return the GameObject with the given ID
    }
    return nullptr; // Not found
}

std::vector<GameObject*> GameObjectRegistry::GetGameObjectsWithComponent(
    Syngine::ComponentTypeID type) noexcept {
    std::vector<GameObject*> result;
    for (auto& pair : m_AllObjects) {
        if (pair.second.HasComponent(type)) {
            result.push_back(&pair.second);
        }
    }
    return result;
}

// Internal notifications
void GameObjectRegistry::_NotifyComponentAdded(
    GameObject* gameobject, Syngine::ComponentTypeID type) noexcept {
    if (!gameobject) return;

    switch (type) {
    case Syngine::SYN_COMPONENT_MESH:
    case Syngine::SYN_COMPONENT_TRANSFORM:
        // If both Mesh and Transform components are present, add to renderable
        // objects
        if (gameobject->HasComponent(Syngine::SYN_COMPONENT_MESH) &&
            gameobject->HasComponent(Syngine::SYN_COMPONENT_TRANSFORM)) {
            // Check if already in the list
            if (std::find(m_RenderableObjects.begin(),
                          m_RenderableObjects.end(),
                          gameobject) == m_RenderableObjects.end()) {
                m_RenderableObjects.push_back(gameobject);
            }
        }

        // If a rigidbody was added before transform, retry deferred init now.
        if (type == Syngine::SYN_COMPONENT_TRANSFORM &&
            gameobject->HasComponent(Syngine::SYN_COMPONENT_RIGIDBODY)) {
            auto* rb = gameobject->GetComponent<Syngine::RigidbodyComponent>();
            if (rb) {
                rb->RetryInitIfPending();
            }
        }
        break;
    case Syngine::SYN_COMPONENT_RIGIDBODY:
        if (std::find(m_PhysicsObjects.begin(),
                      m_PhysicsObjects.end(),
                      gameobject) == m_PhysicsObjects.end()) {
            m_PhysicsObjects.push_back(gameobject);
        }
        break;
    case Syngine::SYN_COMPONENT_SCRIPT:
        if (std::find(m_ScriptedObjects.begin(),
                      m_ScriptedObjects.end(),
                      gameobject) == m_ScriptedObjects.end()) {
            m_ScriptedObjects.push_back(gameobject);
        }
        break;
    case Syngine::SYN_COMPONENT_CAMERA:
        if (std::find(m_Gizmos.begin(), m_Gizmos.end(), gameobject) ==
            m_Gizmos.end()) {
            m_Gizmos.push_back(gameobject);
            Syngine::Core::_GetContext()->renderer->_RegisterGizmo(
                "g_camera_render");
        }
        break;
    case Syngine::SYN_COMPONENT_ZONE:
        Core::_GetContext()->ZoneSystem->_RegisterZone(
            gameobject->GetComponent<ZoneComponent>());
        break;
    case Syngine::SYN_COMPONENT_LIGHT_DIRECTIONAL:
        if (std::find(m_DirectionalLights.begin(),
                      m_DirectionalLights.end(),
                      gameobject->GetComponent<DirectionalLightComponent>()) ==
            m_DirectionalLights.end()) {
            m_DirectionalLights.push_back(
                gameobject->GetComponent<DirectionalLightComponent>());
        }
        if (std::find(m_Gizmos.begin(), m_Gizmos.end(), gameobject) ==
            m_Gizmos.end()) {
            m_Gizmos.push_back(gameobject);
            Syngine::Core::_GetContext()->renderer->_RegisterGizmo(
                "g_light_sun");
        }
        break;
    default: break; // No action for other component types
    }
    if (auto* component = gameobject->GetComponent(type))
        NotifyAdded(gameobject, component);
}

void GameObjectRegistry::_NotifyComponentRemoved(
    GameObject* gameobject, Syngine::ComponentTypeID type) noexcept {
    if (!gameobject || !gameobject->HasComponent(type)) return;

    const auto entry = std::make_pair(gameobject, type);
    if (std::find(m_queueToRemoveComponents.begin(),
                  m_queueToRemoveComponents.end(),
                  entry) == m_queueToRemoveComponents.end())
        m_queueToRemoveComponents.push_back(entry);
}

bool GameObjectRegistry::_CancelComponentRemoval(
    GameObject* object, Syngine::ComponentTypeID type) noexcept {
    const auto size = m_queueToRemoveComponents.size();
    std::erase(m_queueToRemoveComponents, std::make_pair(object, type));
    return size != m_queueToRemoveComponents.size();
}

bool GameObjectRegistry::_IsComponentRemovalPending(
    GameObject* object, Syngine::ComponentTypeID type) noexcept {
    return std::find(m_queueToRemoveComponents.begin(),
                     m_queueToRemoveComponents.end(),
                     std::make_pair(object, type)) !=
           m_queueToRemoveComponents.end();
}

} // namespace Syngine
