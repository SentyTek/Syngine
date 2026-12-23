// ╒═════════════════ SerializeScene.cpp ═╕
// │ Syngine                              │
// │ Created 2026-11-07                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include "FsUtils.h"
#include "Syngine/Core/Logger.h"
#include "Syngine/Scene/GameObjectRegistry.h"
#include <Syngine/Utils/Serializer.h>
#include <Syngine/Utils/UUID.h>
#include <Syngine/Core/Core.h>
#include <Syngine/Utils/FsUtils.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include <string_view>
#include <filesystem>
#include <memory>
#include <charconv>
#include <functional>
#include <set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace Syngine {
namespace {
using Node = Serializer::DataNode;

std::string _PathText(const std::filesystem::path& path) {
    const auto text = path.string();
    return std::string(text.begin(), text.end());
}

void _WriteScene(scl::xml::XmlDocument& doc, const Node& node) {
    auto uuidElem = doc.new_elem("uuid");
    uuidElem->set_data(node["uuid"].As<Syngine::UUID>().ToString());
    auto persistentElem = doc.new_elem("persistent");
    persistentElem->set_data(node["persistent"].As<bool>() ? "true" : "false");
    doc.add_child(uuidElem);
    doc.add_child(persistentElem);

    // recursively write child nodes
    auto gameObjectsElem = doc.new_elem("gameObjects");
    doc.add_child(gameObjectsElem);
    for (const auto& child : node["gameObjects"].As<std::vector<Node>>()) {
        scl::xml::XmlElem* goElem = doc.new_elem("gameObject");
        Serializer::Prefab::WriteGameObject(child, doc, goElem);
        gameObjectsElem->add_child(goElem);
    }

    // TODO: implement this fr
    /*auto sceneSettingsElem = doc.new_elem("sceneSettings");
    doc.add_child(sceneSettingsElem);
    for (const auto& child : node["sceneSettings"].As<std::vector<Node>>()) {
        Serializer::Prefab::WriteGameObject(child, doc, sceneSettingsElem);
    }*/
}

std::string _Attribute(const scl::xml::XmlElem& elem, const char* name) {
    const auto* attribute = elem.find_attribute(name);
    if (!attribute) {
        Logger::Error(std::string("Missing attribute: ") + name);
        return "";
    }

    const scl::string value = attribute->data();
    return value.cstr() ? value.cstr() : "";
}

Node _ReadScene(const scl::xml::XmlDocument& elem) {
    if (!elem.find_children("uuid").empty() &&
        !elem.find_children("persistent").empty()) {
        Node node;
        node["uuid"] = elem.find_children("uuid").front()->data().cstr();
        node["persistent"] =
            elem.find_children("persistent").front()->data().cstr();

        auto gameObjectsChildren = elem.find_children("gameObjects");
        if (!gameObjectsChildren.empty()) {
            std::vector<Node> gameObjects;
            for (const auto& go : gameObjectsChildren.front()->children()) {
                Node gameObject;
                Serializer::Prefab::Deserialize(go, gameObject);
                gameObjects.push_back(gameObject);
            }
            node["gameObjects"] = gameObjects;
        }

        // Validates and applies material overrides to game objects' submeshes
        // based on XML attributes.
        const auto sections = elem.find_children("objectOverrides");
        std::set<std::pair<std::string, unsigned int>> seen;
        if (!sections.empty()) {
            for (const auto* entry : sections.front()->children()) {
                const auto* bundle = entry->find_attribute("bundle");
                if (!bundle) continue; // Editor-only override.

                const auto* object  = entry->find_attribute("object");
                const auto* file    = entry->find_attribute("file");
                const auto* submesh = entry->find_attribute("submesh");
                if (entry->tag() != "override" || !bundle->data() || !object ||
                    !object->data() || !file || !file->data() || !submesh ||
                    !submesh->data())
                    throw std::runtime_error(
                        "Invalid bundled material override");

                const std::string objectId  = object->data().cstr();
                const std::string indexText = submesh->data().cstr();
                unsigned int      index     = 0;
                const auto        parsed =
                    std::from_chars(indexText.data(),
                                    indexText.data() + indexText.size(),
                                    index);
                if (parsed.ec != std::errc{} ||
                    parsed.ptr != indexText.data() + indexText.size() ||
                    index >= UINT8_MAX || !seen.emplace(objectId, index).second)
                    throw std::runtime_error(
                        "Invalid material override submesh");

                std::function<bool(Node&)> attach = [&](Node& gameObject) {
                    if (gameObject.Has("pID") &&
                        gameObject["pID"].As<std::string>() == objectId) {
                        const std::string mesh =
                            std::to_string(SYN_COMPONENT_MESH);
                        if (!gameObject.Has("components") ||
                            !gameObject["components"].Has(mesh)) {
                            throw std::runtime_error(
                                "Material override object has no mesh");
                        }

                        auto& component = gameObject["components"][mesh];
                        Node  overrideNode;
                        overrideNode["bundle"]  = bundle->data().cstr();
                        overrideNode["file"]    = file->data().cstr();
                        overrideNode["submesh"] = static_cast<int>(index);
                        if (!component.Has("materialOverrides")) {
                            component["materialOverrides"].Set(
                                Node::NodeArray{});
                        }
                        component["materialOverrides"].Append(overrideNode);
                        return true;
                    }

                    if (gameObject.Has("children") &&
                        gameObject["children"].IsArray()) {
                        auto children =
                            gameObject["children"].As<Node::NodeArray>();
                        for (auto& child : children) {
                            if (attach(child)) {
                                gameObject["children"] = children;
                                return true;
                            }
                        }
                    }
                    return false;
                };

                auto objects = node["gameObjects"].As<Node::NodeArray>();
                bool found   = false;
                for (auto& gameObject : objects) {
                    if (attach(gameObject)) {
                        found = true;
                        break;
                    }
                }

                if (!found)
                    throw std::runtime_error(
                        "Material override references an unknown object");
                node["gameObjects"] = objects;
            }
        }

        // TODO: Implement reading sceneSettings

        return node;
    }
    Logger::Error("Invalid scene XML structure");
    return Node();
}
} // namespace

Serializer::DataNode Serializer::Scene::Serialize() const {
    DataNode node;
    node["uuid"]        = uuid;
    node["persistent"]  = persistent;
    node["gameObjects"] = gameObjects;
    // node["sceneSettings"] = sceneSettings; //TODO: Implement sceneSettings

    return node;
}

void Serializer::Scene::Deserialize(const DataNode& node) {
    // what a terrible conditional
    if (!node.IsObject() || !node.Has("uuid") || !node.Has("persistent") ||
        !node.Has("gameObjects") ||
        (node["uuid"].GetType() != DataNode::Type::String &&
         !(node["uuid"].IsArray() && node["uuid"].Size() == 1 &&
           node["uuid"].At(0).GetType() == DataNode::Type::String)) ||
        (node["uuid"].GetType() != DataNode::Type::String &&
         !(node["uuid"].IsArray() && node["uuid"].Size() == 1 &&
           node["uuid"].At(0).GetType() == DataNode::Type::String)) ||
        (node["persistent"].GetType() != DataNode::Type::String &&
         node["persistent"].GetType() != DataNode::Type::Boolean) ||
        !node["gameObjects"].IsArray()) {
        Logger::Error("Invalid scene data");
        return;
    }

    Scene parsed;
    parsed.uuid = node["uuid"].As<Syngine::UUID>();
    if (node["persistent"].GetType() == DataNode::Type::String) // ugh
        parsed.persistent = node["persistent"].As<std::string>() == "true";
    else
        parsed.persistent = node["persistent"].As<bool>();
    parsed.gameObjects = node["gameObjects"];
    // parsed.sceneSettings = node["sceneSettings"]; // TODO: Implement
    // sceneSettings
    parsed.isValid = true;
    *this          = parsed;
}

bool Serializer::Scene::SaveToFile(const std::string&   path,
                                   const SceneInstance& sceneInstance) {
#ifdef SYN_IS_EDITOR
    return _SaveToFile(path, sceneInstance, {});
#else
    return _SaveToFile(path, sceneInstance);
#endif
}

#ifdef SYN_IS_EDITOR
bool Serializer::Scene::SaveToFileForEditor(
    const std::string&                                 path,
    const SceneInstance&                               sceneInstance,
    const std::function<void(scl::xml::XmlDocument&)>& addMetadata) {
    return _SaveToFile(path, sceneInstance, addMetadata);
}
#endif

bool Serializer::Scene::_SaveToFile(
    const std::string&   path,
    const SceneInstance& sceneInstance
#ifdef SYN_IS_EDITOR
    ,
    const std::function<void(scl::xml::XmlDocument&)>& addMetadata
#endif
) {
    try {
        const Scene scene = _FromSceneInstance(sceneInstance);

        if (!scene.isValid) {
            Logger::Error("Scene is not valid");
            return false;
        }

        if (!scene.gameObjects.IsArray()) {
            Logger::Error("Scene gameObjects array invalid");
            return false;
        }

        // Resolve path, delete existing file if it exists, and create new XML
        // document
        std::string programName = Core::Get()
                                      ? Core::Get()->m_context->config.gameName
                                      : "UnknownGame";
        scl::xml::XmlDocument doc;

        // Base of the file is Scene root with attributes for version and name.
        scl::xml::XmlAttr* v = doc.new_attr("Version", SYNINT_SCENE_VERSION);
        scl::xml::XmlAttr* n = doc.new_attr(
            "Name", !scene.name.empty() ? scene.name : "UnnamedScene");
        doc.set_tag("Scene");
        doc.add_attr(v);
        doc.add_attr(n);

        _WriteScene(doc, scene.Serialize());
#ifdef SYN_IS_EDITOR
        if (addMetadata) {
            addMetadata(doc);
            scl::stream output;
            if (doc.print(output).code != scl::xml::OK) {
                Logger::Error("Failed to serialize scene: " + path);
                return false;
            }
            scl::stream file;
            file.open(path.c_str(), scl::OpenMode::WRITE);
            file.write(output.data(), output.tell());
            file.flush();
            file.close();
            return true;
        }
#endif

        scl::stream file;
        file.open(path.c_str(), scl::OpenMode::WRITE);
        const auto result = doc.print(file);
        if (result.code != scl::xml::OK) {
            Logger::Error("Failed to serialize scene: " + path);
            file.close();
            return false;
        }
        file.flush();
        file.close();

        Logger::LogF(LogLevel::INFO,
                     true,
                     "Saved scene \"%s\" to %s",
                     scene.name.c_str(),
                     path.c_str());

    } catch (const std::exception& e) {
        Logger::Error("Failed to save scene '" + path + "': " + e.what());
        return false;
    }
    return true;
}

Serializer::Scene Serializer::Scene::LoadFromFile(const std::string& path,
                                                  const std::string& bundle) {
    try {
        scl::string sceneData;
        if (bundle.empty()) {
            scl::stream contents =
                Syngine::_OpenFile(path, scl::OpenMode::READ);
            contents >> sceneData;
            contents.close();
        } else {
            auto stream = Serializer::_ReadFromBundle(bundle, path);
            stream >> sceneData;
        }

        scl::xml::XmlDocument document;
        if (!document.load_string(sceneData)) {
            Logger::Error("Failed to load scene file: " + path);
            return {};
        }

        if (document.tag() != "Scene" ||
            _Attribute(document, "Version") != SYNINT_SCENE_VERSION) {
            Logger::Error("Unsupported scene format or version "
                          "(Expected " SYNINT_SCENE_VERSION ", got " +
                          _Attribute(document, "Version") + ")");
            return {};
        }

        const auto children = document.children();
        if (children.size() != 3 &&
            !(children.size() == 4 &&
              document.find_children("objectOverrides").size() == 1)) {
            Logger::Error("Scene XML does not have expected values");
            return {};
        }

        Scene result;
        result.Deserialize(_ReadScene(document));
        result.name = _Attribute(document, "Name");

        return result;
    } catch (const std::exception& e) {
        Logger::Error("Failed to load scene '" + path + "': " + e.what());
        return {};
    }
}

const Serializer::Scene
Serializer::Scene::_FromSceneInstance(const SceneInstance& sceneInstance) {
    Scene scene;

    scene.name = !sceneInstance.GetName().empty() ? sceneInstance.GetName()
                                                  : "UnnamedScene";
    scene.uuid = sceneInstance.GetUUID();
    scene.persistent = sceneInstance.IsPersistent();
    scene.isValid    = true;
    scene.gameObjects.Set(Serializer::DataNode::NodeArray{});
    // TODO: Implement scene settings retrieval from SceneInstance

    for (const auto& id : sceneInstance.GetGameObjects()) {
        auto go = GameObjectRegistry::GetGameObjectByID(id);
        if (go) {
            auto serializedGameObject = go->Serialize();
            scene.gameObjects.Append(serializedGameObject);
        }
    }

    return scene;
}

} // namespace Syngine
