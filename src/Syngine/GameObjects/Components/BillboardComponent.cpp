// ╒═════════════ BillboardComponent.cpp ═╕
// │ Syngine                              │
// │ Created 2025-12-16                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include "Syngine/GameObjects/Component.h"
#include <Syngine/GameObjects/Components/BillboardComponent.h>
#include <Syngine/GameObjects/ComponentRegistry.h>
#include <Syngine/GameObjects/GameObject.h>
#include <Syngine/Utils/FsUtils.h>
#include <Syngine/Graphics/Resources/TextureHelpers.h>
#include <Syngine/Graphics/Resources/ShaderManager.h>

#include <sol/sol.hpp>

namespace Syngine {
BillboardComponent::BillboardComponent(GameObject*   owner,
                                       std::string   texturePath,
                                       BillboardMode mode,
                                       float         size)
    : m_material(
          MaterialManager::CreateMaterial(
              "billboard_material", ShaderManager::Get("default_billboard"))
              .CreateInstance()),
      Syngine::IComponent(owner) {
    this->m_owner       = owner;
    this->size          = size;
    this->m_mode        = mode;
    this->m_texturePath = std::move(texturePath);
    this->m_bundlePath  = "imgs/imgs.spk";
    this->Init(m_bundlePath, m_texturePath);
}

BillboardComponent::BillboardComponent(GameObject*   owner,
                                       std::string   bundlePath,
                                       std::string   texturePath,
                                       BillboardMode mode,
                                       float         size)
    : m_material(
          MaterialManager::CreateMaterial(
              "billboard_material", ShaderManager::Get("default_billboard"))
              .CreateInstance()),
      Syngine::IComponent(owner) {
    this->m_owner       = owner;
    this->size          = size;
    this->m_mode        = mode;
    this->m_texturePath = std::move(texturePath);
    this->m_bundlePath  = std::move(bundlePath);
    this->Init(m_bundlePath, m_texturePath);
}

BillboardComponent::BillboardComponent(const BillboardComponent& other,
                                       GameObject*               owner)
    : m_material(other.m_material),
      Syngine::IComponent(owner, other.m_isEnabled) {
    this->size          = other.size;
    this->m_mode        = other.m_mode;
    this->m_texturePath = other.m_texturePath;
    this->m_bundlePath  = other.m_bundlePath;
    this->m_texture     = BGFX_INVALID_HANDLE;
    if (!this->m_texturePath.empty()) {
        this->Init(this->m_bundlePath, this->m_texturePath);
    }
}

BillboardComponent&
BillboardComponent::operator=(const BillboardComponent& other) {
    if (this != &other) {
        if (bgfx::isValid(this->m_texture)) {
            bgfx::destroy(this->m_texture);
            this->m_texture = BGFX_INVALID_HANDLE;
        }
        this->size          = other.size;
        this->m_mode        = other.m_mode;
        this->m_texturePath = other.m_texturePath;
        this->m_bundlePath  = other.m_bundlePath;
        this->m_material    = other.m_material;
        if (!this->m_texturePath.empty()) {
            this->Init(this->m_bundlePath, this->m_texturePath);
        }
    }
    return *this;
}

BillboardComponent::~BillboardComponent() {
    if (bgfx::isValid(this->m_texture)) {
        bgfx::destroy(this->m_texture);
        this->m_texture = BGFX_INVALID_HANDLE;
    }
}

Syngine::ComponentTypeID BillboardComponent::GetComponentType() {
    return SYN_COMPONENT_BILLBOARD;
}

Serializer::DataNode BillboardComponent::Serialize() const {
    Serializer::DataNode billboardNode;
    billboardNode / "type" = static_cast<int>(SYN_COMPONENT_BILLBOARD);
    billboardNode / "size" = size;
    billboardNode / "mode" = static_cast<int>(m_mode);
    if (!m_texturePath.empty()) billboardNode / "texturePath" = m_texturePath;
    if (!m_bundlePath.empty()) billboardNode / "bundlePath" = m_bundlePath;
    billboardNode / "rotation"        = m_rot;
    billboardNode / "receiveShadows"  = receiveShadows;
    billboardNode / "receiveSunLight" = receiveSunLight;
    // Note: We don't serialize the texture handle itself, as it's not
    // meaningful outside of the current runtime context. Instead, we serialize
    // the texture path, which can be used to reload the texture when
    // deserializing.
    return billboardNode;
}

bool BillboardComponent::Deserialize(const Serializer::DataNode& data) {
    const std::string texture =
        data.Has("texturePath") ? data["texturePath"].As<std::string>() : "";
    const std::string bundle =
        data.Has("bundlePath") ? data["bundlePath"].As<std::string>() : "";
    if (texture != m_texturePath || bundle != m_bundlePath) {
        if (!_SetTexture(bundle, texture)) return false;
    }
    if (data.Has("size")) size = data["size"].As<float>();
    if (data.Has("mode")) {
        const int mode = data["mode"].As<int>();
        if (mode >= 0 && mode < static_cast<int>(BillboardMode::COUNT))
            m_mode = static_cast<BillboardMode>(mode);
    }
    if (data.Has("rotation")) SetRot(data["rotation"].As<Math::Vector3>());
    if (data.Has("receiveShadows"))
        receiveShadows = data["receiveShadows"].As<bool>();
    if (data.Has("receiveSunLight"))
        receiveSunLight = data["receiveSunLight"].As<bool>();
    return true;
}

void BillboardComponent::Init(const std::string& bundlePath,
                              const std::string& texturePath) {
    if (!texturePath.empty()) _SetTexture(bundlePath, texturePath);
}

bool BillboardComponent::SetTextureFromFile(const std::string& texturePath) {
    if (texturePath.empty()) {
        Logger::Error("Cannot load an empty billboard texture path.");
        return false;
    }
    return _SetTexture("", texturePath);
}

bool BillboardComponent::_SetTexture(const std::string& bundlePath,
                                     const std::string& texturePath) {
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    if (!texturePath.empty()) {
        texture =
            bundlePath.empty()
                ? LoadTextureFromFile(texturePath.c_str())
                : LoadTextureFromBundle(
                      Internal::ResolvePath(bundlePath.c_str()), texturePath);
        if (!bgfx::isValid(texture)) {
            Logger::Error("Failed to load billboard texture: " + texturePath);
            return false;
        }
    }
    if (bgfx::isValid(m_texture)) bgfx::destroy(m_texture);
    m_texture     = texture;
    m_texturePath = texturePath;
    m_bundlePath  = bundlePath;
    m_material.SetTexture("s_albedo", m_texture, 0, 0);
    return true;
}

static Syngine::ComponentRegistrar s_billboardRegistrar(
    Syngine::SYN_COMPONENT_BILLBOARD,
    // ParseXML: XML element -> DataNode
    [](const scl::xml::XmlElem* elem) -> Serializer::DataNode {
        Serializer::DataNode node;
        node / "type" =
            static_cast<Syngine::ComponentTypeID>(SYN_COMPONENT_BILLBOARD);
        for (const auto& attr : elem->attributes()) {
            scl::string key   = attr->tag();
            scl::string value = attr->data();
            if (key == "size") {
                node / "size" = std::stof(value.cstr());
            } else if (key == "mode") {
                node / "mode" = std::stoi(value.cstr());
            } else if (key == "texturePath") {
                node / "texturePath" = value;
            } else if (key == "bundlePath") {
                node / "bundlePath" = value;
            } else if (key == "rotation") {
                node / "rotation" = Serializer::SplitFloat(value);
            } else if (key == "receiveShadows" || key == "receiveSunLight") {
                node[key.cstr()] = (value == "true");
            }
        }
        return node;
    },

    // Instantiate: DataNode -> Component instance
    [](GameObject*                 owner,
       const Serializer::DataNode& data) -> std::unique_ptr<IComponent> {
        float         size = data.Has("size") ? data["size"].As<float>() : 1.0f;
        BillboardMode mode = BillboardMode::CAMERA_ALIGNED;
        if (data.Has("mode")) {
            int modeInt = data["mode"].As<int>();
            if (modeInt >= 0 &&
                modeInt < static_cast<int>(BillboardMode::COUNT)) {
                mode = static_cast<BillboardMode>(modeInt);
            }
        }
        std::string texturePath = data.Has("texturePath")
                                      ? data["texturePath"].As<std::string>()
                                      : "";
        std::string bundlePath =
            data.Has("bundlePath") ? data["bundlePath"].As<std::string>() : "";
        auto component = std::make_unique<BillboardComponent>(
            owner, bundlePath, texturePath, mode, size);
        component->Deserialize(data);
        return component;
    },

    // Lua bindings
    [](sol::state& lua) {
        lua.new_usertype<BillboardComponent>(
            "BillboardComponent",
            // Methods
            "SetRot",
            [](BillboardComponent& self, float x, float y, float z) {
                self.SetRot(Vector3(x, y, z));
            },
            "GetRot",
            [](BillboardComponent& self) -> std::tuple<float, float, float> {
                Vector3 rot = self.GetRot();
                return { rot.x(), rot.y(), rot.z() };
            });
    });

} // namespace Syngine
