// ╒══════════════════════ SceneData.cpp ═╕
// │ Syngine                              │
// │ Created 2026-11-07                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <catch2/catch_test_macros.hpp>
#include "../defines.h"

#include <Syngine/GameObjects/Components/TransformComponent.h>
#include <Syngine/GameObjects/Components/MeshComponent.h>
#include <Syngine/GameObjects/Components/RigidbodyComponent.h>
#include <Syngine/GameObjects/ComponentRegistry.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/Graphics/Resources/MaterialManager.h>
#include <Syngine/Scene/Scene.h>
#include <Syngine/Utils/Serializer.h>
#include <Syngine/Utils/UUID.h>

#include <filesystem>
#include <fstream>
#include <unordered_set>

using namespace Syngine;

namespace Syngine {
struct MaterialSerializationTest {
    Material* loadedMaterial = nullptr;

    MaterialSerializationTest() {
        auto shader        = std::make_unique<Shader>();
        shader->shaderName = "material_test_shader";
        shader->isValid    = true;
        MaterialParameterDesc parameter{};
        parameter.name       = "u_test";
        parameter.type       = UniformType::VEC4;
        parameter.count      = 1;
        const float values[] = { 1.0f, 2.0f, 3.0f, 4.0f };
        std::memcpy(parameter.defaultStorage.data(), values, sizeof(values));
        shader->m_materialParams.push_back(parameter);
        shader->m_textureParams.push_back({ "s_test", 3, BGFX_INVALID_HANDLE });
        ShaderManager::m_loadedShaders.push_back(std::move(shader));
    }

    void SetShaderReady(bool ready) {
        ShaderManager::m_loadedShaders.back()->isValid = ready;
    }

    void InitializeMaterials() { MaterialManager::_CheckPendingMaterials(); }

    ~MaterialSerializationTest() {
        std::erase_if(MaterialManager::m_materials, [&](const auto& material) {
            return material.get() == loadedMaterial;
        });
        ShaderManager::m_loadedShaders.pop_back();
    }
};
} // namespace Syngine

TEST_CASE("New materials include shader defaults and round trip",
          "[Serializer][Material]") {
    MaterialSerializationTest shader;
    const std::string         name = "Metal & Glass";
    scl::stream               output;
    REQUIRE(MaterialManager::SerializeNewMaterial(
        name, "material_test_shader", output));
    REQUIRE_FALSE(MaterialManager::MaterialExists(name));

    std::string           xml(static_cast<const char*>(output.data()),
                              static_cast<size_t>(output.tell()));
    scl::xml::XmlDocument document;
    REQUIRE(document.load_string(xml));
    REQUIRE(document.find_attr("name")->data() == name);
    REQUIRE(document.find_attr("shader")->data() == "material_test_shader");
    const auto parameters = document.find_children("Parameters");
    REQUIRE(parameters.size() == 1);
    const auto params = parameters.front()->find_children("Parameter");
    REQUIRE(params.size() == 1);
    REQUIRE(params.front()->find_attr("name")->data() == "u_test");
    REQUIRE(params.front()->find_attr("value")->data().size() == 128);
    const auto textures = document.find_children("Textures");
    REQUIRE(textures.size() == 1);
    const auto samplers = textures.front()->find_children("Texture");
    REQUIRE(samplers.size() == 1);
    REQUIRE(samplers.front()->find_attr("name")->data() == "s_test");
    REQUIRE(samplers.front()->find_attr("stage")->data() == "3");
    const auto flags = xml.find("samplerFlags=\"0\"");
    REQUIRE(flags != std::string::npos);
    xml.replace(flags, std::strlen("samplerFlags=\"0\""), "samplerFlags=\"7\"");

    const auto path = std::filesystem::temp_directory_path() /
                      ("material-" + GenerateUUID().ToString() + ".mat");
    struct RemoveFile {
        std::filesystem::path path;
        ~RemoveFile() {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    } cleanup{ path };
    {
        std::ofstream file(path, std::ios::binary);
        REQUIRE(file.write(xml.data(), xml.size()));
    }
    auto& loaded          = MaterialManager::GetMaterialFromFile(path.string());
    shader.loadedMaterial = &loaded;
    const auto value = loaded.CreateInstance().Get<Math::Vector4>("u_test");
    REQUIRE(value.x() == 1.0f);
    REQUIRE(value.y() == 2.0f);
    REQUIRE(value.z() == 3.0f);
    REQUIRE(value.w() == 4.0f);

#ifdef SYN_IS_EDITOR
    scl::stream editorOutput;
    REQUIRE(MaterialManager::SerializeMaterialForEditor(loaded, editorOutput));
    const std::string editorXml(static_cast<const char*>(editorOutput.data()),
                                static_cast<size_t>(editorOutput.tell()));
    REQUIRE(editorXml.find('\0') == std::string::npos);
    const auto endTag = editorXml.find("</Material>");
    REQUIRE(endTag != std::string::npos);
    REQUIRE(editorXml.find_first_not_of(" \t\r\n", endTag + 11) ==
            std::string::npos);
    scl::xml::XmlDocument editorDocument;
    REQUIRE(editorDocument.load_string(editorXml));
    REQUIRE(editorDocument.tag() == "Material");
    REQUIRE(editorDocument.find_attr("name")->data() == name);
    REQUIRE(editorDocument.find_children("Parameters").size() == 1);
#endif

    MaterialManager::SaveMaterialToFile(loaded, path.string());
    scl::stream saved;
    REQUIRE(saved.open(scl::path(path.string()), scl::OpenMode::READ));
    scl::string savedXml;
    saved >> savedXml;
    scl::xml::XmlDocument restored;
    REQUIRE(restored.load_string(savedXml));
    const auto restoredTextures = restored.find_children("Textures");
    REQUIRE(restoredTextures.size() == 1);
    const auto restoredSamplers =
        restoredTextures.front()->find_children("Texture");
    REQUIRE(restoredSamplers.size() == 1);
    REQUIRE(restoredSamplers.front()->find_attr("stage")->data() == "3");
    REQUIRE(restoredSamplers.front()->find_attr("samplerFlags")->data() == "7");
}

TEST_CASE("New materials require a loaded shader", "[Serializer][Material]") {
    scl::stream output;
    REQUIRE_FALSE(MaterialManager::SerializeNewMaterial(
        "Metal & Glass", "unloaded_shader", output));
    REQUIRE(output.tell() == 0);
}

TEST_CASE("UUIDs are valid version 4 identifiers", "[UUID]") {
    std::unordered_set<std::string> values;
    for (int i = 0; i < 1000; ++i) {
        std::string id = GenerateUUID().ToString();
        REQUIRE(id.size() == 36);
        REQUIRE(id[8] == '-');
        REQUIRE(id[13] == '-');
        REQUIRE(id[18] == '-');
        REQUIRE(id[23] == '-');
        REQUIRE(id[14] == '4');
        REQUIRE(
            (id[19] == '8' || id[19] == '9' || id[19] == 'a' || id[19] == 'b'));
        REQUIRE(values.insert(id).second);
    }
}

TEST_CASE("DataNode quaternion round trips", "[Serializer]") {
    Serializer::DataNode node;
    node       = Math::Quaternion(0.1f, 0.2f, 0.3f, 0.4f);
    auto value = node.As<Math::Quaternion>();
    REQUIRE(value.x() == 0.1f);
    REQUIRE(value.y() == 0.2f);
    REQUIRE(value.z() == 0.3f);
    REQUIRE(value.w() == 0.4f);
    Serializer::DataNode empty;
    empty.Set(Serializer::DataNode::NodeArray{});
    const Math::Quaternion fallback(1.0f, 0.0f, 0.0f, 0.0f);
    REQUIRE(empty.As<Math::Quaternion>(fallback).x() == 1.0f);
}

TEST_CASE("Object serialization retains authored identity and enabled state",
          "[Serializer]") {
    GameObject original("Object", "default", {});
    auto*      transform = original.AddComponent<TransformComponent>();
    transform->SetEnabled(false);
    const auto node = original.Serialize();
    GameObject restored(node);
    REQUIRE(restored.GetPersistentID() == original.GetPersistentID());
    REQUIRE(restored.GetID() != original.GetID());
    REQUIRE_FALSE(restored.GetComponent<TransformComponent>()->IsEnabled());
}

TEST_CASE("Rigidbody serialization retains authored compound parameters",
          "[Serializer]") {
    GameObject          owner("Object", "default", {});
    RigidbodyParameters parameters;
    parameters.shape      = PhysicsShapes::COMPOUND;
    parameters.motionType = JPH::EMotionType::Kinematic;
    parameters.layer      = Layers::NON_MOVING;
    parameters.mass       = 4.0f;
    parameters.compoundParts.push_back(
        { .shape           = PhysicsShapes::BOX,
          .shapeParameters = Math::Vector3(1.0f, 2.0f, 3.0f),
          .position        = Math::Vector3(4.0f, 5.0f, 6.0f),
          .rotation        = Math::Quaternion(0.0f, 0.0f, 0.0f, 1.0f) });
    RigidbodyComponent original(&owner, parameters);
    auto               restored = ComponentRegistry::Instantiate(
        SYN_COMPONENT_RIGIDBODY, &owner, original.Serialize());
    REQUIRE(restored);
    const auto* rigidbody = static_cast<RigidbodyComponent*>(restored.get());
    auto        result    = rigidbody->GetCurrentParameters();
    REQUIRE(result.motionType == parameters.motionType);
    REQUIRE(result.layer == parameters.layer);
    REQUIRE(result.mass == parameters.mass);
    REQUIRE(result.compoundParts.size() == 1);
    REQUIRE(result.compoundParts[0].shape == PhysicsShapes::BOX);
    REQUIRE(result.compoundParts[0].shapeParameters.y() == 2.0f);
    REQUIRE(result.compoundParts[0].position.z() == 6.0f);
    REQUIRE(result.compoundParts[0].rotation.w() == 1.0f);
    parameters.mass = 8.0f;
    original.SetCurrentParameters(parameters);
    REQUIRE(original.Serialize()["mass"].As<float>() == 8.0f);
}

TEST_CASE("Scene data round trips typed nested values", "[Serializer][Scene]") {
    SYN_STARTENGINE;
    GameObjectRegistry::Clear();

    GameObject& object = GameObjectRegistry::CreateGameObject(
        "One <two>", "default", { "tag & value" });
    object.SetActive(false);
    auto* transform = object.AddComponent<TransformComponent>();
    transform->SetPosition(Math::Vector3(1.25f, 2.5f, 3.75f));

    SceneInstance scene("Scene & \"test\"");
    scene.SetPersistent(true);
    scene.AddGameObject(object);

    Serializer::Scene serialized;
    serialized.name       = scene.GetName();
    serialized.uuid       = scene.GetUUID();
    serialized.persistent = scene.IsPersistent();
    serialized.gameObjects.Set(Serializer::DataNode::NodeArray{});
    Serializer::Scene inMemory;
    inMemory.Deserialize(serialized.Serialize());
    REQUIRE(inMemory.isValid);
    REQUIRE(inMemory.uuid == scene.GetUUID());

    const auto path = std::filesystem::temp_directory_path() /
                      ("syngine-scene-" + GenerateUUID().ToString() + ".scene");
    REQUIRE(Serializer::Scene::SaveToFile(path.string(), scene));

    const auto data = Serializer::Scene::LoadFromFile(path.string());
    REQUIRE(data.isValid);
    REQUIRE(data.name == "Scene & \"test\"");
    REQUIRE(data.uuid == scene.GetUUID());
    REQUIRE(data.persistent);
    REQUIRE(data.gameObjects.IsArray());
    REQUIRE(data.gameObjects.Size() == 1);

    SceneInstance loaded(data, "", path.string());
    REQUIRE(loaded.GetName() == scene.GetName());
    REQUIRE(loaded.GetPath() == path.string());
    REQUIRE(loaded.GetBundle().empty());
    REQUIRE(loaded.GetGameObjects().size() == 1);

    const auto* restored = loaded.GetGameObject(loaded.GetGameObjects()[0]);
    REQUIRE(restored != nullptr);
    REQUIRE(restored->name == "One <two>");
    REQUIRE_FALSE(restored->IsActive());
    REQUIRE(restored->HasTag("tag & value"));
    const auto* restoredTransform =
        restored->GetComponent<TransformComponent>();
    REQUIRE(restoredTransform != nullptr);
    REQUIRE(restoredTransform->GetPosition().x() == 1.25f);
    REQUIRE(restoredTransform->GetPosition().y() == 2.5f);
    REQUIRE(restoredTransform->GetPosition().z() == 3.75f);

    GameObjectRegistry::Clear();
    std::filesystem::remove(path);
}

TEST_CASE("Invalid scene data is rejected without changing its destination",
          "[Serializer][Scene]") {
    Serializer::Scene scene;
    scene.name = "original";
    Serializer::DataNode invalid;

    REQUIRE_NOTHROW(scene.Deserialize(invalid));
    REQUIRE(scene.name == "original");
    REQUIRE_FALSE(scene.isValid);
}

TEST_CASE("Empty scenes can replace an existing scene", "[Serializer][Scene]") {
    SYN_STARTENGINE;
    GameObjectRegistry::Clear();

    GameObject& object =
        GameObjectRegistry::CreateGameObject("Original", "default", {});
    SceneInstance original("first");
    original.AddGameObject(object);

    const auto path =
        std::filesystem::temp_directory_path() /
        ("syngine-scene-replace-" + GenerateUUID().ToString() + ".scene");
    REQUIRE(Serializer::Scene::SaveToFile(path.string(), original));

    SceneInstance empty("empty");
    REQUIRE(Serializer::Scene::SaveToFile(path.string(), empty));

    const auto loaded = Serializer::Scene::LoadFromFile(path.string());
    REQUIRE(loaded.isValid);
    REQUIRE(loaded.name == "empty");
    REQUIRE_FALSE(loaded.persistent);
    REQUIRE(loaded.gameObjects.IsArray());
    REQUIRE(loaded.gameObjects.Size() == 0);

    GameObjectRegistry::Clear();
    std::filesystem::remove(path);
}

TEST_CASE("Scene files support Unicode paths", "[Serializer][Scene]") {
    SYN_STARTENGINE;
    SceneInstance scene("empty");
    const auto    path =
        std::filesystem::temp_directory_path() /
        std::filesystem::path(std::string("syngine-scene-\xc3\xa9-") +
                              GenerateUUID().ToString() + ".scene");
    const auto        encoded = path.string();
    const std::string text(encoded.begin(), encoded.end());

    REQUIRE(Serializer::Scene::SaveToFile(text, scene));
    const auto loaded = Serializer::Scene::LoadFromFile(text);
    REQUIRE(loaded.isValid);
    REQUIRE(loaded.gameObjects.IsArray());
    REQUIRE(loaded.gameObjects.Size() == 0);

    std::filesystem::remove(path);
}

TEST_CASE("Scene save round trips nested GameObjects", "[Serializer][Scene]") {
    SYN_STARTENGINE;
    GameObjectRegistry::Clear();

    GameObject& parent =
        GameObjectRegistry::CreateGameObject("Parent", "default", {});
    GameObject& child =
        GameObjectRegistry::CreateGameObject("Child", "default", {});
    parent.AddComponent<TransformComponent>();
    child.AddComponent<TransformComponent>();
    parent.AddChild(&child);
    const auto parentPersistentID = parent.GetPersistentID();
    const auto childPersistentID  = child.GetPersistentID();

    SceneInstance scene("hierarchy");
    scene.AddGameObject(parent);

    const auto path =
        std::filesystem::temp_directory_path() /
        ("syngine-scene-hierarchy-" + GenerateUUID().ToString() + ".scene");
    REQUIRE(Serializer::Scene::SaveToFile(path.string(), scene));

    const auto data = Serializer::Scene::LoadFromFile(path.string());
    REQUIRE(data.isValid);
    SceneInstance loaded(data, "", path.string());
    REQUIRE(loaded.GetGameObjects().size() == 1);
    const auto* restoredParent =
        loaded.GetGameObject(loaded.GetGameObjects()[0]);
    REQUIRE(restoredParent != nullptr);
    REQUIRE(restoredParent->GetID() != parent.GetID());
    REQUIRE(restoredParent->GetPersistentID() == parentPersistentID);
    REQUIRE(restoredParent->GetChildren().size() == 1);
    REQUIRE(restoredParent->GetChildren()[0]->name == "Child");
    REQUIRE(restoredParent->GetChildren()[0]->GetPersistentID() ==
            childPersistentID);

    const_cast<GameObject*>(restoredParent)->name = "Edited Parent";
    REQUIRE(Serializer::Scene::SaveToFile(path.string(), loaded));
    const auto reloaded = Serializer::Scene::LoadFromFile(path.string());
    REQUIRE(reloaded.isValid);
    REQUIRE(reloaded.gameObjects.At(0)["name"].As<std::string>() ==
            "Edited Parent");
    REQUIRE(reloaded.gameObjects.At(0)["pID"].As<Syngine::UUID>() ==
            parentPersistentID);
    REQUIRE(reloaded.gameObjects.At(0)["children"]
                .At(0)["pID"]
                .As<Syngine::UUID>() == childPersistentID);

    GameObjectRegistry::Clear();
    std::filesystem::remove(path);
}
