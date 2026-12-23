// ╒══════════════════════════ Scene.cpp ═╕
// │ Syngine Studio                       │
// │ Created 2026-11-12                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <Syngine/Scene/Scene.h>
#include <Syngine/Utils/Serializer.h>
#include <Syngine/Graphics/Rendering/Renderer.h>
#include <Syngine/GameObjects/Components/CameraComponent.h>

#include <utility>

namespace Syngine {

using namespace Syngine;

namespace {
void SelectMainCamera(const GameObject& object) {
    auto* camera = object.GetComponent<CameraComponent>();
    if (camera && camera->isMainCamera) {
        Syngine::Renderer::SetActiveCamera(camera);
    }
}

void SelectMainCamera(const SceneInstance& scene) {
    for (const auto& id : scene.GetGameObjects()) {
        if (const auto* object = scene.GetGameObject(id))
            SelectMainCamera(*object);
    }
}
} // namespace

SceneManager*              SceneManager::m_instance = nullptr;
std::vector<SceneInstance> SceneManager::m_scenes;

SceneManager::SceneManager() {
    if (m_instance) {
        Logger::Error(
            "Attempting to create SceneManager when one already exists");
    }
    m_instance = this;
}

void SceneManager::_Shutdown() { m_scenes.clear(); }

bool SceneManager::LoadScene(const std::string& bundle,
                             const std::string& sceneName,
                             SceneLoadMode      mode) {
    auto scene = Serializer::Scene::LoadFromFile(sceneName, bundle);

    SceneInstance sceneInstance(scene, bundle, sceneName);

    if (mode == SceneLoadMode::Single) {
        for (size_t i = m_scenes.size(); i > 0; --i) {
            if (!m_scenes[i - 1].IsPersistent())
                UnloadScene(m_scenes[i - 1].m_uuid);
        }
    }

    if (GetScene(scene.uuid)) return false;

    m_scenes.emplace_back(std::move(sceneInstance));

    SelectMainCamera(m_scenes.back());

    return true;
}

bool SceneManager::LoadScene(const std::string& path, SceneLoadMode mode) {
    auto          scene = Serializer::Scene::LoadFromFile(path);
    SceneInstance sceneInstance(scene, "", path);

    if (mode == SceneLoadMode::Single) {
        for (size_t i = m_scenes.size(); i > 0; --i) {
            if (!m_scenes[i - 1].IsPersistent())
                UnloadScene(m_scenes[i - 1].m_uuid);
        }
    }

    if (GetScene(scene.uuid)) return false;

    m_scenes.emplace_back(std::move(sceneInstance));

    SelectMainCamera(m_scenes.back());

    return true;
}

bool SceneManager::UnloadScene(const UUID& uuid) {
    auto it = std::find_if(
        m_scenes.begin(), m_scenes.end(), [&](const SceneInstance& scene) {
            return scene.m_uuid == uuid;
        });
    if (it == m_scenes.end()) return false;

    // Preserve ownership until destruction; vector erase move-assigns entries.
    SceneInstance removed(std::move(*it));
    m_scenes.erase(it);
    return true;
}

SceneInstance* SceneManager::GetScene(const UUID& uuid) {
    auto it = std::find_if(
        m_scenes.begin(), m_scenes.end(), [&](const SceneInstance& scene) {
            return scene.m_uuid == uuid;
        });
    if (it == m_scenes.end()) return nullptr;
    return &(*it);
}

SceneManager& SceneManager::Get() { return *m_instance; }

} // namespace Syngine
