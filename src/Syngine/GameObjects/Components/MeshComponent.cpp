// ╒══════════════════ MeshComponent.cpp ═╕
// │ Syngine                              │
// │ Created 2025-05-20                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <Syngine/Core/Core.h>
#include <Syngine/Core/Logger.h>
#include <Syngine/GameObjects/ComponentRegistry.h>
#include <Syngine/GameObjects/Components/TransformComponent.h>
#include <Syngine/Math/Vector3.hpp>
#include <Syngine/Graphics/Resources/ModelLoader.h>
#include <Syngine/Math/Vector4.hpp>
#include <Syngine/GameObjects/Components/MeshComponent.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/Utils/Serializer.h>
#include <Syngine/Utils/FsUtils.h>

#include "bgfx/bgfx.h"
#include <SDL3/SDL.h>
#include <sol/sol.hpp>
#include "miniscl.hpp"

#include <memory>
#include <cfloat>
#include <string>
#include <cstdint>
#include <charconv>

namespace Syngine {

namespace {
using MaterialValues =
    std::vector<std::pair<std::string, std::array<std::byte, 64>>>;

bool ReadBundledXml(const std::string&     bundle,
                    const std::string&     file,
                    scl::xml::XmlDocument& document) {
    scl::pack::Packager pack;
    auto stream = Serializer::_ReadFromBundle(bundle, file, pack);
    if (stream.size() == 0) return false;
    scl::string xml;
    stream >> xml;
    return document.load_string(xml);
}

bool ReadMaterialValues(scl::xml::XmlDocument& document,
                        MaterialValues&        values) {
    const auto sections = document.find_children("Parameters");
    if (sections.size() != 1) return false;

    for (const auto* parameter : sections.front()->children()) {
        const auto* name  = parameter->find_attribute("name");
        const auto* value = parameter->find_attribute("value");
        if (parameter->tag() != "Parameter" || !name || !name->data() ||
            !value || !value->data()) {
            return false;
        }

        const std::string         text = value->data().cstr();
        std::array<std::byte, 64> bytes{};
        if (text.size() != bytes.size() * 2) return false;

        for (size_t i = 0; i < bytes.size(); ++i) {
            unsigned int byte   = 0;
            const char*  begin  = text.data() + i * 2;
            const auto   result = std::from_chars(begin, begin + 2, byte, 16);
            if (result.ec != std::errc{} || result.ptr != begin + 2) {
                return false;
            }
            bytes[i] = static_cast<std::byte>(byte);
        }

        const std::string key = name->data().cstr();
        if (std::any_of(values.begin(), values.end(), [&](const auto& entry) {
                return entry.first == key;
            })) {
            return false;
        }

        values.emplace_back(key, bytes);
    }
    return true;
}
} // namespace

// This constructor does nothing. It is used for creating an empty MeshComponent
// that can be initialized later.
MeshComponent::MeshComponent(GameObject* owner) : IComponent(owner) {
    this->modelData       = Syngine::ModelData();
    this->modelData.valid = false;
    this->m_bundlePath    = "";
    this->m_modelPath     = "";
}

MeshComponent::MeshComponent(GameObject*        owner,
                             const std::string& path,
                             bool               loadTextures)
    : IComponent(owner) {
    this->modelData      = Syngine::ModelData();
    this->m_bundlePath   = "meshes/meshes.spk";
    this->m_modelPath    = path;
    this->m_loadTextures = loadTextures;
    this->Init(this->m_bundlePath, this->m_modelPath, loadTextures);
}

MeshComponent::MeshComponent(GameObject*        owner,
                             const std::string& bundlePath,
                             const std::string& modelPath,
                             bool               loadTextures)
    : IComponent(owner) {
    this->modelData      = Syngine::ModelData();
    this->m_bundlePath   = bundlePath;
    this->m_modelPath    = modelPath;
    this->m_loadTextures = loadTextures;
    this->Init(bundlePath, modelPath, loadTextures);
}

MeshComponent::MeshComponent(const MeshComponent& other, GameObject* owner)
    : IComponent(owner, other.m_isEnabled) {
    this->modelData               = Syngine::ModelData();
    this->modelData.valid         = false;
    this->m_loadTextures          = other.m_loadTextures;
    this->m_bundlePath            = other.m_bundlePath;
    this->m_modelPath             = other.m_modelPath;
    this->receiveShadows          = other.receiveShadows;
    this->castShadows             = other.castShadows;
    this->receiveSunLight         = other.receiveSunLight;
    this->m_objectUVScaleOverride = other.m_objectUVScaleOverride;
    this->bakeNodeTransforms      = other.bakeNodeTransforms;
    this->Init(this->m_bundlePath, this->m_modelPath, this->m_loadTextures);
}

MeshComponent& MeshComponent::operator=(const MeshComponent& other) {
    if (this != &other) {
        this->modelData    = other.modelData;
        this->m_bundlePath = other.m_bundlePath;
        this->m_modelPath  = other.m_modelPath;
    }
    return *this;
}

MeshComponent::~MeshComponent() {
    // Unload the mesh data when the component is destroyed
    this->UnloadMesh();
}

Syngine::ComponentTypeID MeshComponent::GetComponentType() {
    return SYN_COMPONENT_MESH;
}

Serializer::DataNode MeshComponent::Serialize() const {
    Serializer::DataNode node;
    node / "type" = static_cast<Syngine::ComponentTypeID>(SYN_COMPONENT_MESH);
    if (!m_bundlePath.empty())
        node / "bundle" = m_bundlePath;
    else if (!m_modelPath.empty())
        node / "source" = std::string("file");
    if (!m_modelPath.empty()) node / "path" = m_modelPath;
    node / "hasTextures"     = m_loadTextures;
    node / "receiveShadows"  = receiveShadows;
    node / "castShadows"     = castShadows;
    node / "receiveSunLight" = receiveSunLight;
    return node;
}

bool MeshComponent::Deserialize(const Serializer::DataNode& data) {
    const std::string path =
        data.Has("path") ? data["path"].As<std::string>() : "";
    const bool fileSource =
        data.Has("source") && data["source"].As<std::string>() == "file";
    const std::string bundle = fileSource ? ""
                               : data.Has("bundle")
                                   ? data["bundle"].As<std::string>()
                                   : "meshes/meshes.spk";
    const bool        textures =
        data.Has("hasTextures") ? data["hasTextures"].As<bool>() : false;
    if (path != m_modelPath || bundle != m_bundlePath ||
        textures != m_loadTextures) {
        if (m_isWaitingForMeshLoad) {
            Logger::Error("Cannot update a mesh while it is loading");
            return false;
        }
        if (!path.empty()) {
#ifdef SYN_IS_EDITOR
            PreviousMeshSource previous{ m_bundlePath,
                                         m_modelPath,
                                         m_loadTextures };
            m_previousSource = std::move(previous);
#endif
            if (!LoadMesh(bundle, path, textures)) return false;
        } else {
            UnloadMesh();
        }
        m_modelPath    = path;
        m_bundlePath   = bundle;
        m_loadTextures = textures;
    }
    if (data.Has("receiveShadows"))
        receiveShadows = data["receiveShadows"].As<bool>();
    if (data.Has("castShadows")) castShadows = data["castShadows"].As<bool>();
    if (data.Has("receiveSunLight"))
        receiveSunLight = data["receiveSunLight"].As<bool>();
    return true;
}

void MeshComponent::OnComponentRemoved(GameObject* owner,
                                       IComponent* component) {
    if (owner == m_owner && component == m_transform) {
        m_transform = nullptr;
        m_aabbDirty = true;
    }
}

void MeshComponent::Init(const std::string& bundlePath,
                         const std::string& modelPath,
                         bool               loadTextures) {
    if (!modelPath.empty()) this->LoadMesh(bundlePath, modelPath, loadTextures);
}

bool MeshComponent::LoadMeshFromFile(const std::string& modelPath,
                                     bool               loadTextures) {
    if (modelPath.empty()) {
        Logger::Error("Cannot load an empty mesh path.");
        return false;
    }
    auto data           = Serialize();
    data["source"]      = std::string("file");
    data["path"]        = modelPath;
    data["hasTextures"] = loadTextures;
    return Deserialize(data);
}

bool MeshComponent::LoadMesh(const std::string& bundlePath,
                             const std::string& modelPath,
                             bool               loadTextures) {
    if (m_isWaitingForMeshLoad) {
        Logger::Error("Cannot update a mesh while it is loading");
        return false;
    }
    const std::string sourcePath =
        bundlePath.empty() ? modelPath
                           : Internal::ResolvePath(bundlePath.c_str());
    auto meshStream = std::make_shared<scl::stream>();
    if (bundlePath.empty()) {
        if (!_ReadFileToMemory(sourcePath, *meshStream)) return false;
    } else {
        *meshStream = Serializer::_ReadFromBundle(sourcePath, modelPath);
    }
    if (meshStream->size() == 0) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              false,
                              "Failed to load mesh from %s with model %s",
                              sourcePath.c_str(),
                              modelPath.c_str());
        return false; // Error loading mesh stream
    }

    std::error_code ec;
    const auto sourceTime = std::filesystem::last_write_time(sourcePath, ec);
    if (ec) Logger::Warn("Cannot check mesh source timestamp: " + ec.message());
    this->m_loadTextures         = loadTextures;
    this->m_isReloadingMesh      = this->modelData.valid ||
                                   bgfx::isValid(this->modelData.vbh) ||
                                   bgfx::isValid(this->modelData.ibh);
    this->m_isWaitingForMeshLoad = true;
    this->m_aabbDirty            = true;
    // Keep the stream alive until the worker has finished importing it.
    this->m_meshLoadJob =
        Jobs().DispatchWithResult([meshStream = std::move(meshStream),
                                   modelPath,
                                   loadTextures,
                                   sourceTime,
                                   bake = this->bakeNodeTransforms]() mutable {
            ModelData    out;
            AssimpLoader loader;
            loader.bakeNodeTransforms = bake;
            loader._LoadModel(out, *meshStream, modelPath, loadTextures);
            out.lastWriteTime = sourceTime;
            return out;
        });

    return true; // Success
}

void MeshComponent::Update(float deltaTime) {
    if (this->m_isWaitingForMeshLoad) {
        if (m_meshLoadJob.IsComplete()) {
            m_isWaitingForMeshLoad = false;
            ModelData data         = m_meshLoadJob.Get();
            if (data.vertices.empty() || data.indices.empty()) {
                Logger::Error("Mesh loading failed: " + m_modelPath);
#ifdef SYN_IS_EDITOR
                if (m_previousSource) {
                    m_bundlePath   = std::move(m_previousSource->bundle);
                    m_modelPath    = std::move(m_previousSource->path);
                    m_loadTextures = m_previousSource->loadTextures;
                    m_previousSource.reset();
                }
#endif
                m_isReloadingMesh = false;
                return;
            }
#ifdef SYN_IS_EDITOR
            m_previousSource.reset();
#endif
            if (m_isReloadingMesh) {
                UnloadMesh();
            }
            this->modelData = std::move(data);
            if (!AssimpLoader::CreateBGFXResources(this->modelData)) {
                m_isReloadingMesh = false;
                return;
            }
            m_isReloadingMesh = false;
        }
    } else if (!this->modelData.valid && !this->modelData.vertices.empty() &&
               !this->modelData.indices.empty()) {
        AssimpLoader::CreateBGFXResources(this->modelData);
    }
    if (modelData.valid) _ApplyBundledMaterials();
}

bool MeshComponent::UnloadMesh() {
    m_submeshMaterials.clear();
    for (auto& entry : m_bundledMaterials) entry.applied = false;
    // Unload the mesh data
    if (bgfx::isValid(this->modelData.vbh)) {
        bgfx::destroy(this->modelData.vbh);
        this->modelData.vbh = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(this->modelData.ibh)) {
        bgfx::destroy(this->modelData.ibh);
        this->modelData.ibh = BGFX_INVALID_HANDLE;
    }
    for (auto& mat : this->modelData.materials) {
        mat.Destroy();
    }
    this->modelData.materials.clear();
    return true; // Success
}

bool MeshComponent::ReloadMesh() {
    if (m_isWaitingForMeshLoad) return false;

    const std::string sourcePath =
        m_bundlePath.empty() ? m_modelPath
                             : Internal::ResolvePath(m_bundlePath.c_str());
    auto meshStream = std::make_shared<scl::stream>();
    if (m_bundlePath.empty()) {
        if (!_ReadFileToMemory(sourcePath, *meshStream)) return false;
    } else {
        *meshStream = Serializer::_ReadFromBundle(sourcePath, m_modelPath);
    }
    if (meshStream->size() == 0) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              false,
                              "Failed to load mesh from %s with model %s",
                              sourcePath.c_str(),
                              this->m_modelPath.c_str());
        return false; // Error loading mesh stream
    }

    const int         modelId      = this->modelData.id;
    const std::string modelPath    = this->m_modelPath;
    const bool        loadTextures = this->m_loadTextures;
    std::error_code   ec;
    const auto sourceTime = std::filesystem::last_write_time(sourcePath, ec);
    if (ec) Logger::Warn("Cannot check mesh source timestamp: " + ec.message());
    this->m_isWaitingForMeshLoad = true;
    this->m_isReloadingMesh      = true;
    this->m_meshLoadJob = Jobs().DispatchWithResult([meshStream =
                                                         std::move(meshStream),
                                                     modelPath,
                                                     modelId,
                                                     loadTextures,
                                                     sourceTime]() mutable {
        ModelData    out;
        AssimpLoader loader;
        loader._ReloadModel(out, *meshStream, modelPath, modelId, loadTextures);
        out.lastWriteTime = sourceTime;
        return out;
    });
    return true; // Success
}

uint8_t MeshComponent::GetSubmeshCount() const {
    const size_t count = this->modelData.subMeshes.size();
    return static_cast<uint8_t>(count > UINT8_MAX ? UINT8_MAX : count);
}

uint8_t MeshComponent::GetSubmeshMaterialIndex(uint8_t submeshIndex) const {
    if (submeshIndex >= this->modelData.subMeshes.size()) {
        const int maxIndex =
            this->modelData.subMeshes.empty()
                ? -1
                : static_cast<int>(this->modelData.subMeshes.size() - 1);
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              false,
                              "Submesh index %d out of bounds (max %d)",
                              submeshIndex,
                              maxIndex);
        return 0; // Return default material index on error
    }
    return this->modelData.subMeshes[submeshIndex].materialIndex;
}

bool MeshComponent::SetSubmeshMaterialIndex(uint8_t submeshIndex,
                                            uint8_t materialIndex) {
    if (submeshIndex >= this->modelData.subMeshes.size()) {
        const int maxIndex =
            this->modelData.subMeshes.empty()
                ? -1
                : static_cast<int>(this->modelData.subMeshes.size() - 1);
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              false,
                              "Submesh index %d out of bounds (max %d)",
                              submeshIndex,
                              maxIndex);
        return false; // Error: submesh index out of bounds
    }
    if (materialIndex >= this->modelData.materials.size()) {
        const int maxIndex =
            this->modelData.materials.empty()
                ? -1
                : static_cast<int>(this->modelData.materials.size() - 1);
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              false,
                              "Material index %d out of bounds (max %d)",
                              materialIndex,
                              maxIndex);
        return false; // Error: material index out of bounds
    }
    if (submeshIndex < m_submeshMaterials.size())
        m_submeshMaterials[submeshIndex].reset();
    this->modelData.subMeshes[submeshIndex].materialIndex = materialIndex;
    return true; // Success
}

MaterialInstance* MeshComponent::GetMaterialInstance(uint8_t submeshIndex) {
    if (submeshIndex >= modelData.subMeshes.size()) return nullptr;
    if (submeshIndex < m_submeshMaterials.size() &&
        m_submeshMaterials[submeshIndex])
        return &*m_submeshMaterials[submeshIndex];
    const uint8_t materialIndex =
        modelData.subMeshes[submeshIndex].materialIndex;
    if (materialIndex >= modelData.materials.size()) return nullptr;
    return &modelData.materials[materialIndex];
}

const MaterialInstance*
MeshComponent::GetMaterialInstance(uint8_t submeshIndex) const {
    if (submeshIndex >= modelData.subMeshes.size()) return nullptr;
    if (submeshIndex < m_submeshMaterials.size() &&
        m_submeshMaterials[submeshIndex])
        return &*m_submeshMaterials[submeshIndex];
    const uint8_t materialIndex =
        modelData.subMeshes[submeshIndex].materialIndex;
    if (materialIndex >= modelData.materials.size()) return nullptr;
    return &modelData.materials[materialIndex];
}

void MeshComponent::QueueMaterialOverride(uint8_t     submeshIndex,
                                          std::string bundle,
                                          std::string file) {
    m_bundledMaterials.push_back(
        { submeshIndex, std::move(bundle), std::move(file), false });
}

void MeshComponent::_ApplyBundledMaterials() {
    for (auto& entry : m_bundledMaterials) {
        if (entry.applied) continue;
        auto* current = GetMaterialInstance(entry.submesh);
        if (!current) {
            Logger::Error("Material override has an invalid submesh: " +
                          entry.file);
            entry.applied = true;
            continue;
        }
        if (!current->GetShader() || !current->GetShader()->isValid) continue;

        scl::xml::XmlDocument instance;
        if (!ReadBundledXml(entry.bundle, entry.file, instance) ||
            instance.tag() != "MaterialInstance" ||
            !instance.find_attr("Version") ||
            instance.find_attr("Version")->data() != "1.0" ||
            !instance.find_attr("material") ||
            !instance.find_attr("material")->data()) {
            Logger::Error("Cannot load bundled material instance: " +
                          entry.file);
            entry.applied = true;
            continue;
        }

        scl::xml::XmlDocument master;
        const std::string     masterFile =
            instance.find_attr("material")->data().cstr();
        if (!ReadBundledXml(entry.bundle, masterFile, master) ||
            master.tag() != "Material" || !master.find_attr("Version") ||
            master.find_attr("Version")->data() != "1.0" ||
            !master.find_attr("shader") ||
            !master.find_attr("shader")->data()) {
            Logger::Error("Cannot load bundled master material: " + masterFile);
            entry.applied = true;
            continue;
        }

        const auto* shader = ShaderManager::GetIfReady(
            master.find_attr("shader")->data().cstr());
        if (!shader || shader->get() != current->GetShader()) {
            Logger::Error("Material shader does not match mesh: " + entry.file);
            entry.applied = true;
            continue;
        }

        MaterialValues base, overrides;
        if (!ReadMaterialValues(master, base) ||
            !ReadMaterialValues(instance, overrides)) {
            Logger::Error("Invalid bundled material parameters: " + entry.file);
            entry.applied = true;
            continue;
        }

        bool valid = true;
        for (const auto& desc : current->GetShader()->GetMaterialParameters()) {
            if (std::none_of(base.begin(), base.end(), [&](const auto& value) {
                    return value.first == desc.name;
                }))
                valid = false;
        }

        for (const auto& value : overrides) {
            if (std::none_of(
                    current->GetShader()->GetMaterialParameters().begin(),
                    current->GetShader()->GetMaterialParameters().end(),
                    [&](const auto& desc) { return desc.name == value.first; }))
                valid = false;
        }

        if (!valid) {
            Logger::Error("Material parameters do not match mesh: " +
                          entry.file);
            entry.applied = true;
            continue;
        }

        MaterialInstance material = *current;
        for (const auto& [name, value] : base)
            material.Set(name, value.data(), value.size());
        for (const auto& [name, value] : overrides)
            material.Set(name, value.data(), value.size());

        m_submeshMaterials.resize(modelData.subMeshes.size());
        m_submeshMaterials[entry.submesh] = std::move(material);
        entry.applied                     = true;
    }
}

#ifdef SYN_IS_EDITOR
bool MeshComponent::HasEditorMaterialInstance(uint8_t submeshIndex) const {
    return submeshIndex < m_submeshMaterials.size() &&
           m_submeshMaterials[submeshIndex].has_value();
}

MaterialInstance*
MeshComponent::CreateEditorMaterialInstance(uint8_t submeshIndex) {
    if (!modelData.valid || submeshIndex >= modelData.subMeshes.size())
        return nullptr;
    if (HasEditorMaterialInstance(submeshIndex))
        return &*m_submeshMaterials[submeshIndex];
    const auto materialIndex = modelData.subMeshes[submeshIndex].materialIndex;
    if (materialIndex >= modelData.materials.size()) return nullptr;
    m_submeshMaterials.resize(modelData.subMeshes.size());
    m_submeshMaterials[submeshIndex] = modelData.materials[materialIndex];
    return &*m_submeshMaterials[submeshIndex];
}
#endif

float MeshComponent::GetObjectUVScaleOverride() const {
    return this->m_objectUVScaleOverride;
}

void MeshComponent::SetObjectUVScaleOverride(float uvScaleOverride) {
    this->m_objectUVScaleOverride = uvScaleOverride;
}

bool MeshComponent::UploadMesh(std::vector<float>    vertices,
                               std::vector<uint32_t> indices,
                               Math::Vector4         baseColor) {
    if (this->modelData.vertices.size() > 0 ||
        this->modelData.subMeshes.size() > 0) {
        Syngine::Logger::LogF(Syngine::LogLevel::WARN,
                              false,
                              "MeshComponent already has mesh data");
        return false;
    }

    Syngine::ModelData modelData;
    bool useVertexColors = (baseColor == Math::Vector4(1.0f, 1.0f, 1.0f, 0.0f));
    int  vertexSize = useVertexColors
                          ? 12
                          : 8; // if no baseColor provided, expect vertex colors

    Syngine::SubMesh subMesh;
    subMesh.indexStart    = 0;
    subMesh.indexCount    = static_cast<uint32_t>(indices.size());
    subMesh.materialIndex = 0;
    modelData.subMeshes.push_back(subMesh);
    modelData.numSubMeshes = 1;

    // set vertex data
    modelData.vertices.resize(
        static_cast<uint32_t>(vertices.size() / vertexSize));

    // build vertices, apply baseColor if provided
    if (!useVertexColors) {
        // apply base color to all vertices
        std::vector<Vertex>::iterator vertexIt = modelData.vertices.begin();
        for (size_t i = 0; i < vertices.size(); i += 8) {
            Vertex vertex;
            vertex.pos = Vector3(vertices[i], vertices[i + 1], vertices[i + 2]);
            vertex.normal =
                Vector3(vertices[i + 3], vertices[i + 4], vertices[i + 5]);
            vertex.uv0   = Vector2(vertices[i + 6], vertices[i + 7]);
            vertex.color = baseColor;
            *vertexIt++  = vertex;
        }
    } else {
        std::vector<Vertex>::iterator vertexIt = modelData.vertices.begin();
        for (size_t i = 0; i < vertices.size(); i += 12) {
            Vertex vertex;
            vertex.pos = Vector3(vertices[i], vertices[i + 1], vertices[i + 2]);
            vertex.normal =
                Vector3(vertices[i + 3], vertices[i + 4], vertices[i + 5]);
            vertex.uv0   = Vector2(vertices[i + 6], vertices[i + 7]);
            vertex.color = Vector4(vertices[i + 8],
                                   vertices[i + 9],
                                   vertices[i + 10],
                                   vertices[i + 11]);
            *vertexIt++  = vertex;
        }
    }
    modelData.indices = indices;

    // create bgfx vertex layout
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float, false, false)
        .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float) // macro UV
        .add(bgfx::Attrib::TexCoord1, 2, bgfx::AttribType::Float) // detail UV
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Tangent, 4, bgfx::AttribType::Float)
        .end(); // stride = 72 bytes

    // create buffers
    const bgfx::Memory* mem = bgfx::alloc(
        static_cast<uint32_t>(modelData.vertices.size() * sizeof(Vertex)));
    memcpy(mem->data,
           modelData.vertices.data(),
           static_cast<uint32_t>(modelData.vertices.size() * sizeof(Vertex)));
    bgfx::VertexBufferHandle vbh = bgfx::createVertexBuffer(mem, layout);

    mem = bgfx::alloc(static_cast<uint32_t>(modelData.indices.size()) *
                      sizeof(uint32_t));
    memcpy(mem->data,
           modelData.indices.data(),
           static_cast<uint32_t>(modelData.indices.size()) * sizeof(uint32_t));
    bgfx::IndexBufferHandle ibh =
        bgfx::createIndexBuffer(mem, BGFX_BUFFER_INDEX32);

    // Add dummy material
    MaterialInstance mat =
        MaterialManager::GetDefaultMaterialPBR().CreateInstance();
    mat.Set("u_baseColor", baseColor.data(), sizeof(Math::Vector4));

    if (useVertexColors) {
        Math::Vector4 mp = mat.Get<Math::Vector4>("u_materialParams1");
        mp.setW(1.0f); // Enable VERTEX color usage
        mat.Set("u_materialParams1", mp.data(), sizeof(Math::Vector4));
    }

    Math::Vector4 mp = mat.Get<Math::Vector4>("u_materialParams2");
    mp.setY(1.0f); // Enable normal map usage
    mat.Set("u_materialParams2", mp.data(), sizeof(Math::Vector4));

    modelData.materials.push_back(mat);

    // checks
    if (!bgfx::isValid(vbh) || !bgfx::isValid(ibh)) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              true,
                              "Failed to create vertex/index buffer");
        return false;
    }

    // create aabb
    Math::Vector3 min(FLT_MAX, FLT_MAX, FLT_MAX);
    Math::Vector3 max(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const auto& vertex : modelData.vertices) {
        min.setX(std::min(min.x(), vertex.pos.x()));
        min.setY(std::min(min.y(), vertex.pos.y()));
        min.setZ(std::min(min.z(), vertex.pos.z()));

        max.setX(std::max(max.x(), vertex.pos.x()));
        max.setY(std::max(max.y(), vertex.pos.y()));
        max.setZ(std::max(max.z(), vertex.pos.z()));
    }
    modelData.localMin = min;
    modelData.localMax = max;
    m_aabb.min         = min;
    m_aabb.max         = max;

    // assign to meshData
    modelData.valid     = true;
    this->modelData     = modelData;
    this->modelData.vbh = vbh;
    this->modelData.ibh = ibh;
    return true;
}

void MeshComponent::_RecalculateAABB() {
    uint64_t currentTransformVersion = 0;

    if (m_transform == nullptr) {
        m_transform = this->m_owner->GetComponent<TransformComponent>();
        if (!m_transform) {
            return; // No transform available
        }
    }

    if (m_transform) {
        currentTransformVersion = m_transform->GetVersion();
    }

    // Fast Cache Return
    if (!this->m_aabbDirty &&
        this->m_cachedTransformVersion == currentTransformVersion) {
        return;
    }

    if (this->modelData.subMeshes.empty()) {
        return; // Return default empty AABB
    }

    // Get local AABB
    Math::Vector3 localMin(this->modelData.localMin);
    Math::Vector3 localMax(this->modelData.localMax);

    Math::Vector3 localCenter  = (localMin + localMax) * 0.5f;
    Math::Vector3 localExtents = (localMax - localMin) * 0.5f;

    // If no transform component, return local AABB straight up
    if (!m_transform) {
        this->m_aabb.min         = localMin;
        this->m_aabb.max         = localMax;
        this->m_aabb.center      = localCenter;
        this->m_aabb.halfExtents = localExtents;

        this->m_aabbDirty              = false;
        this->m_cachedTransformVersion = currentTransformVersion;
        return;
    }

    // Fast World AABB Transformation via Basis Vectors (Jim Arvo's Method)
    // Avoids transforming 8 individual corners or touching vertex memory.
    const Mat4& M = m_transform->GetModelMatrix();

    // World position from matrix translation column/row
    Math::Vector3 worldCenter = Math::Vector3(M.m(3, 0), M.m(3, 1), M.m(3, 2));
    Math::Vector3 worldExtents(0.0f);

    for (int i = 0; i < 3; ++i) {
        // Transform center: center_world.i += localCenter.x * M[0][i] +
        // localCenter.y * M[1][i] + localCenter.z * M[2][i]
        worldCenter.set(i,
                        worldCenter[i] + (localCenter[0] * M.m(0, i) +
                                          localCenter[1] * M.m(1, i) +
                                          localCenter[2] * M.m(2, i)));
        // Transform extents using absolute values of the transform matrix basis
        float extentI = 0.0f;
        for (int j = 0; j < 3; ++j) {
            extentI += std::abs(M.m(j, i)) * localExtents[j];
        }
        worldExtents.set(i, extentI);
    }

    // Store final world AABB
    this->m_aabb.center      = worldCenter;
    this->m_aabb.halfExtents = worldExtents;
    this->m_aabb.min         = worldCenter - worldExtents;
    this->m_aabb.max         = worldCenter + worldExtents;

    this->m_aabbDirty              = false;
    this->m_cachedTransformVersion = currentTransformVersion;
}

const MeshAABB& MeshComponent::GetAABB() const { return this->m_aabb; }

void MeshComponent::PostPhysicsUpdate() { _RecalculateAABB(); }

static Syngine::ComponentRegistrar s_meshRegistrar(
    Syngine::SYN_COMPONENT_MESH,
    // ParseXML: XML element -> DataNode
    [](const scl::xml::XmlElem* elem) -> Serializer::DataNode {
        Serializer::DataNode node;
        node / "type" =
            static_cast<Syngine::ComponentTypeID>(SYN_COMPONENT_MESH);
        for (const auto& attr : elem->attributes()) {
            scl::string key   = attr->tag();
            scl::string value = attr->data();
            if (key == "path") {
                std::string svalue = std::string(value.cstr());
                node / "path"      = svalue;
            } else if (key == "hasTextures") {
                node / "hasTextures" = (value == "true");
            } else if (key == "bundle") {
                std::string svalue = std::string(value.cstr());
                node / "bundle"    = svalue;
            } else if (key == "source") {
                node / "source" = std::string(value.cstr());
            } else if (key == "receiveShadows" || key == "castShadows" ||
                       key == "receiveSunLight") {
                node[key.cstr()] = (value == "true");
            }
        }
        return node;
    },

    // Instantiate: DataNode -> Component instance
    [](Syngine::GameObject* owner, const Serializer::DataNode& data)
        -> std::unique_ptr<Syngine::IComponent> {
        std::string path =
            data.Has("path") ? data["path"].As<std::string>() : "";
        const bool fileSource =
            data.Has("source") && data["source"].As<std::string>() == "file";
        std::string bundlePath = fileSource ? ""
                                 : data.Has("bundle")
                                     ? data["bundle"].As<std::string>()
                                     : "meshes/meshes.spk";
        bool        hasTextures =
            data.Has("hasTextures") ? data["hasTextures"].As<bool>() : false;
        auto meshComp = std::make_unique<MeshComponent>(
            owner, bundlePath, path, hasTextures);
        meshComp->Deserialize(data);
        if (data.Has("materialOverrides") &&
            data["materialOverrides"].IsArray()) {
            const auto overrides =
                data["materialOverrides"].As<Serializer::DataNode::NodeArray>();
            for (const auto& entry : overrides) {
                meshComp->QueueMaterialOverride(
                    static_cast<uint8_t>(entry["submesh"].As<int>()),
                    entry["bundle"].As<std::string>(),
                    entry["file"].As<std::string>());
            }
        }
        return meshComp;
    },

    [](sol::state& lua) {
        lua.new_usertype<MeshComponent>("MeshComponent"
                                        // Methods
                                        // (none worth exposing to Lua yet)
        );
    });

} // namespace Syngine
