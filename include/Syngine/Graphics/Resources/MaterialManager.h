// ╒══════════════════ MaterialManager.h ═╕
// │ Syngine                              │
// │ Created 2026-07-23                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once

#include "Syngine/Core/JobSystem.h"
#include <Syngine/Core/Logger.h>
#include <Syngine/Graphics/Resources/UniformRegistry.h>
#include <Syngine/Graphics/Resources/ShaderManager.h>
#include <Syngine/Math/Math.hpp>

#include <bgfx/bgfx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace scl {
class stream;
}

namespace Syngine {

/// @brief Struct to hold information about a material parameter
/// @section MaterialManager
/// @since v0.0.2
struct MaterialParameter {
    std::string               name;    //* Name of the material parameter
    std::array<std::byte, 64> storage; //* Storage for the parameter data (used
                                       // for initializing MaterialParameter)
};

/// @brief Struct to hold information about a texture parameter
/// @section MaterialManager
/// @since v0.0.2
struct TextureParameter {
    std::string name; //* Name of the texture parameter
    bgfx::TextureHandle
        handle; //* Handle to the bgfx texture associated with this parameter
    uint32_t samplerFlags; //* Sampler flags for the texture parameter
    uint8_t  stage;        //* Stage of the texture parameter
};

class MaterialInstance;

/// @brief Immutable material asset. A material owns the shader and its default
/// values; per-renderer changes belong on a MaterialInstance.
/// @section MaterialManager
/// @since v0.0.2
class Material {
    std::vector<MaterialParameter> m_parameters; // Material parameters
    std::vector<TextureParameter>
        m_textures; // Textures associated with the material
    std::function<void(Material&)> m_deferredInitialization;
    bool                           m_parametersInitialized         = false;
    bool                           m_initializationCallbackApplied = false;

    friend class RenderDirector;
    friend class MaterialManager;
    friend class MaterialInstance;

    Material(const std::string& name)
        : name(name), shader(ShaderManager::EmptyShader()) {}

    /// @brief Set the default value for a material parameter
    /// @param paramName Name of the material parameter
    /// @param data Pointer to the data to set as the default value
    /// @param size Size of the data in bytes
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.2
    void
    _SetDefault(const std::string& paramName, const void* data, size_t size) {
        auto it = std::find_if(m_parameters.begin(),
                               m_parameters.end(),
                               [&](const MaterialParameter& param) {
                                   return param.name == paramName;
                               });
        if (it == m_parameters.end()) {
            Logger::Error("Material parameter not found: " + paramName);
            return;
        }
        std::memcpy(
            it->storage.data(), data, std::min(size, it->storage.size()));
    }

    /// @brief Set the default texture for a material parameter
    /// @param paramName Name of the material parameter
    /// @param texture Handle to the texture to set as the default value
    /// @param samplerFlags Sampler flags for the texture
    /// @param stage Stage of the texture parameter
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.2
    void _SetDefaultTexture(const std::string&  paramName,
                            bgfx::TextureHandle texture,
                            uint32_t            samplerFlags,
                            uint8_t             stage) {
        auto it = std::find_if(m_textures.begin(),
                               m_textures.end(),
                               [&](const TextureParameter& textureParam) {
                                   return textureParam.name == paramName;
                               });
        if (it == m_textures.end()) {
            Logger::Error("Material texture parameter not found: " + paramName);
            return;
        }
        it->handle       = texture;
        it->samplerFlags = samplerFlags;
        it->stage        = stage;
    }

    inline void _InitMaterialParameters() {
        if (m_parametersInitialized || !shader || !shader->isValid) return;

        _InitMaterialParameters(shader->m_materialParams,
                                shader->m_textureParams);
    }

    void _InitMaterialParameters(
        const std::vector<MaterialParameterDesc>& parameters,
        const std::vector<TextureParameterDesc>&  textures) {
        if (m_parametersInitialized) return;
        for (const auto& shaderParam : parameters) {
            MaterialParameter param;
            param.name = shaderParam.name;
            std::memcpy(param.storage.data(),
                        shaderParam.defaultStorage.data(),
                        sizeof(shaderParam.defaultStorage));
            m_parameters.push_back(param);
        }
        for (const auto& shaderTexture : textures) {
            m_textures.push_back({ shaderTexture.name,
                                   BGFX_INVALID_HANDLE,
                                   0,
                                   shaderTexture.stage });
        }
        m_parametersInitialized = true;

        if (m_deferredInitialization) {
            auto initialization      = std::move(m_deferredInitialization);
            m_deferredInitialization = nullptr;
            m_initializationCallbackApplied = true;
            initialization(*this);
        }
    };

    void _Serialize(scl::xml::XmlDocument& doc) const;
    void _Serialize(scl::xml::XmlDocument& doc,
                    const std::string&     shaderName) const;

  public:
    const std::string name; //* Name of the material
    const std::unique_ptr<Shader>&
        shader; //* Non-owning pointer to the associated shader

    Material(const Material& other) = delete;

    Material& operator=(const Material&) = delete;

    /// @brief Internal helper to set a deferred initialization callback for the
    /// material. This is used to set default values for material parameters
    /// after the shader has been loaded and the material is fully initialized.
    /// @param callback Function to call when the material is fully initialized
    /// @threadsafety not-safe
    void _SetDeferredInitialization(std::function<void(Material&)> callback) {
        if (m_initializationCallbackApplied) return;

        if (m_parametersInitialized) {
            m_initializationCallbackApplied = true;
            callback(*this);
        } else {
            m_deferredInitialization = std::move(callback);
        }
    }

    /// @brief Construct a Material with a given name and shader
    /// @param name Name of the material
    /// @param shader Pointer to the associated shader
    /// @note Generally recommended to use MaterialManager::CreateMaterial to
    /// create a new material.
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.2
    Material(const std::string& name, const std::unique_ptr<Shader>& shader)
        : name(name), shader(shader) {
        if (shader->isValid) {
            _InitMaterialParameters();
        }
    }

    /// @brief Create a MaterialInstance from this Material
    /// @return MaterialInstance A new MaterialInstance with default values
    /// @threadsafety not-safe
    /// @since v0.0.2
    MaterialInstance CreateInstance() const;

    /// @brief Clone this Material into a new MaterialInstance
    /// @return MaterialInstance A new MaterialInstance with default values
    /// @threadsafety not-safe
    /// @since v0.0.2
    MaterialInstance Clone() const;
};

/// Mutable values used by a single renderer. Unset values resolve to the
/// immutable defaults held by Material.
class MaterialInstance {
    const Material*                               m_material = nullptr;
    std::vector<std::optional<MaterialParameter>> m_parameterOverrides;
    std::vector<std::optional<TextureParameter>>  m_textureOverrides;
    std::vector<MaterialParameter>                m_pendingParameters;
    std::vector<TextureParameter>                 m_pendingTextures;

    friend class RenderDirector;

    /// @brief Find a material parameter by name
    /// @param paramName Name of the material parameter
    /// @return const MaterialParameter* Pointer to the material parameter, or
    /// nullptr if not found
    /// @threadsafety read-only
    /// @internal
    /// @since v0.0.2
    const MaterialParameter*
    _FindParameter(const std::string& paramName) const {
        if (!m_material) return nullptr;
        auto it = std::find_if(m_material->m_parameters.begin(),
                               m_material->m_parameters.end(),
                               [&](const MaterialParameter& param) {
                                   return param.name == paramName;
                               });
        return it == m_material->m_parameters.end() ? nullptr : &*it;
    }

    /// @brief Find a texture parameter by name
    /// @param paramName Name of the texture parameter
    /// @return const TextureParameter* Pointer to the texture parameter, or
    /// nullptr if not found
    /// @threadsafety read-only
    /// @internal
    /// @since v0.0.2
    const TextureParameter* _FindTexture(const std::string& paramName) const {
        if (!m_material) return nullptr;
        auto it = std::find_if(
            m_material->m_textures.begin(),
            m_material->m_textures.end(),
            [&](const TextureParameter& tex) { return tex.name == paramName; });
        return it == m_material->m_textures.end() ? nullptr : &*it;
    }

    void _SyncPendingOverrides() {
        if (!m_material || !m_material->m_parametersInitialized) return;

        m_parameterOverrides.resize(m_material->m_parameters.size());
        m_textureOverrides.resize(m_material->m_textures.size());

        for (const auto& pending : m_pendingParameters) {
            auto it = std::find_if(m_material->m_parameters.begin(),
                                   m_material->m_parameters.end(),
                                   [&](const MaterialParameter& parameter) {
                                       return parameter.name == pending.name;
                                   });
            if (it != m_material->m_parameters.end()) {
                const size_t index =
                    static_cast<size_t>(it - m_material->m_parameters.begin());
                m_parameterOverrides[index] = pending;
            }
        }
        m_pendingParameters.clear();

        for (const auto& pending : m_pendingTextures) {
            auto it = std::find_if(m_material->m_textures.begin(),
                                   m_material->m_textures.end(),
                                   [&](const TextureParameter& texture) {
                                       return texture.name == pending.name;
                                   });
            if (it != m_material->m_textures.end()) {
                const size_t index =
                    static_cast<size_t>(it - m_material->m_textures.begin());
                m_textureOverrides[index] = pending;
            }
        }
        m_pendingTextures.clear();
    }

  public:
    MaterialInstance() = default;

    /// @brief Construct a MaterialInstance from a given Material
    /// @param material Reference to the Material to create the instance from
    /// @threadsafety not-safe
    /// @since v0.0.2
    explicit MaterialInstance(const Material& material)
        : m_material(&material) {
        m_parameterOverrides.resize(material.m_parameters.size());
        m_textureOverrides.resize(material.m_textures.size());
    }

    /// @brief Get the associated Material of this MaterialInstance
    /// @return const Material* Pointer to the associated Material
    /// @threadsafety read-only
    /// @since v0.0.2
    const Material* GetMaterial() const { return m_material; }

    /// @brief Get the associated Shader of this MaterialInstance
    /// @return Shader* Pointer to the associated Shader
    /// @threadsafety read-only
    /// @since v0.0.2
    Shader* GetShader() const {
        return m_material ? m_material->shader.get() : nullptr;
    }

#ifdef SYN_IS_EDITOR
    /// @brief Read the effective parameter value, including instance overrides.
    /// @param name Parameter name.
    /// @param value Receives the complete parameter storage.
    /// @return True if the parameter is initialized and exists.
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.3
    bool GetParameterForEditor(const std::string&         name,
                               std::array<std::byte, 64>& value) {
        if (!m_material || !m_material->m_parametersInitialized) return false;
        _SyncPendingOverrides();
        const auto* param = _FindParameter(name);
        if (!param) return false;
        const size_t index =
            static_cast<size_t>(param - m_material->m_parameters.data());
        value = m_parameterOverrides[index]
                    ? m_parameterOverrides[index]->storage
                    : param->storage;
        return true;
    }

    /// @brief Read the effective texture slot, including instance overrides.
    /// @param name Texture slot name.
    /// @param value Receives the texture slot.
    /// @return True if the slot is initialized and exists.
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.3
    bool GetTextureForEditor(const std::string& name, TextureParameter& value) {
        if (!m_material || !m_material->m_parametersInitialized) return false;
        _SyncPendingOverrides();
        const auto* texture = _FindTexture(name);
        if (!texture) return false;
        const size_t index =
            static_cast<size_t>(texture - m_material->m_textures.data());
        value =
            m_textureOverrides[index] ? *m_textureOverrides[index] : *texture;
        return true;
    }
#endif

    /// @brief Set the value of a material parameter by name
    /// @param paramName Name of the material parameter
    /// @param data Pointer to the data to set
    /// @param size Size of the data in bytes
    /// @threadsafety not-safe
    /// @since v0.0.2
    inline void
    Set(const std::string& paramName, const void* data, size_t size) {
        if (!m_material) return;
        _SyncPendingOverrides();
        auto it = std::find_if(m_material->m_parameters.begin(),
                               m_material->m_parameters.end(),
                               [&](const MaterialParameter& param) {
                                   return param.name == paramName;
                               });
        if (it != m_material->m_parameters.end()) {
            const size_t index =
                static_cast<size_t>(it - m_material->m_parameters.begin());
            m_parameterOverrides[index] = *it;
            std::memcpy(
                m_parameterOverrides[index]->storage.data(),
                data,
                std::min(size, m_parameterOverrides[index]->storage.size()));
        } else if (!m_material->m_parametersInitialized) {
            MaterialParameter pending;
            pending.name = paramName;
            pending.storage.fill(std::byte{ 0 });
            std::memcpy(pending.storage.data(),
                        data,
                        std::min(size, pending.storage.size()));
            m_pendingParameters.push_back(std::move(pending));
        } else {
            Syngine::Logger::Error(
                "Material parameter not found: " + paramName +
                ". Note that only parameters defined in the shader can be "
                "set.");
        }
    };

    /// @brief Set the value of a material parameter by index
    /// @param paramIndex Index of the material parameter
    /// @param data Pointer to the data to set
    /// @param size Size of the data in bytes
    /// @threadsafety not-safe
    /// @since v0.0.2
    inline void Set(uint16_t paramIndex, const void* data, size_t size) {
        if (m_material && paramIndex < m_material->m_parameters.size()) {
            m_parameterOverrides[paramIndex] =
                m_material->m_parameters[paramIndex];
            std::memcpy(
                m_parameterOverrides[paramIndex]->storage.data(),
                data,
                std::min(size,
                         m_parameterOverrides[paramIndex]->storage.size()));
        } else {
            Syngine::Logger::Error("Material parameter index out of range: " +
                                   std::to_string(paramIndex));
        }
    };

    /// @brief Set the value of a texture parameter by name
    /// @param paramName Name of the texture parameter
    /// @param texture Handle to the texture to set
    /// @param samplerFlags Sampler flags for the texture
    /// @param stage Stage of the texture parameter
    /// @threadsafety not-safe
    /// @since v0.0.2
    inline void SetTexture(const std::string&  paramName,
                           bgfx::TextureHandle texture,
                           uint32_t            samplerFlags,
                           uint8_t             stage) {
        if (!m_material) return;
        _SyncPendingOverrides();
        auto it = std::find_if(
            m_material->m_textures.begin(),
            m_material->m_textures.end(),
            [&](const TextureParameter& tex) { return tex.name == paramName; });
        if (it == m_material->m_textures.end()) {
            if (!m_material->m_parametersInitialized) {
                m_pendingTextures.push_back(
                    { paramName, texture, samplerFlags, stage });
                return;
            }
            Syngine::Logger::Error("Texture parameter not found: " + paramName);
            return;
        }
        const size_t index =
            static_cast<size_t>(it - m_material->m_textures.begin());
        m_textureOverrides[index]               = *it;
        m_textureOverrides[index]->handle       = texture;
        m_textureOverrides[index]->samplerFlags = samplerFlags;
        m_textureOverrides[index]->stage        = stage;
    };

    /// @brief Set the value of a texture parameter by index
    /// @param paramIndex Index of the texture parameter
    /// @param texture Handle to the texture to set
    /// @param samplerFlags Sampler flags for the texture
    /// @param stage Stage of the texture parameter
    /// @threadsafety not-safe
    /// @since v0.0.2
    inline void SetTexture(uint16_t            paramIndex,
                           bgfx::TextureHandle texture,
                           uint32_t            samplerFlags,
                           uint8_t             stage) {
        if (m_material && paramIndex < m_material->m_textures.size()) {
            m_textureOverrides[paramIndex] = m_material->m_textures[paramIndex];
            m_textureOverrides[paramIndex]->handle       = texture;
            m_textureOverrides[paramIndex]->samplerFlags = samplerFlags;
            m_textureOverrides[paramIndex]->stage        = stage;
        } else {
            Syngine::Logger::Error("Texture parameter index out of range: " +
                                   std::to_string(paramIndex));
        }
    };

    /// @brief Destroy the material instance and release any associated
    /// resources
    /// @threadsafety not-safe
    /// @since v0.0.2
    inline void Destroy() {
        for (auto& tex : m_textureOverrides) {
            if (tex && bgfx::isValid(tex->handle)) {
                bgfx::destroy(tex->handle);
                tex->handle = BGFX_INVALID_HANDLE;
            }
        }
    };

    /// @brief Get the value of a material parameter by name
    /// @tparam T Type of the material parameter (e.g., Math::Vector4,
    /// Math::Mat4)
    /// @param paramName Name of the material parameter
    /// @return T Value of the material parameter, or default value if not found
    /// @threadsafety read-only
    /// @since v0.0.2
    template <typename T>
    inline T Get(const std::string& paramName) const = delete;
};

template <>
inline Math::Vector4
MaterialInstance::Get<Math::Vector4>(const std::string& paramName) const {
    const MaterialParameter* param = _FindParameter(paramName);
    if (!param) {
        auto pending = std::find_if(m_pendingParameters.begin(),
                                    m_pendingParameters.end(),
                                    [&](const MaterialParameter& parameter) {
                                        return parameter.name == paramName;
                                    });
        if (pending == m_pendingParameters.end()) return Math::Vector4();

        std::array<float, 4> values;
        std::memcpy(values.data(), pending->storage.data(), sizeof(values));
        return Math::Vector4(values[0], values[1], values[2], values[3]);
    }
    const size_t index =
        static_cast<size_t>(param - m_material->m_parameters.data());
    const auto& storage =
        index < m_parameterOverrides.size() && m_parameterOverrides[index]
            ? m_parameterOverrides[index]->storage
            : param->storage;
    std::array<float, 4> values;
    std::memcpy(values.data(), storage.data(), sizeof(values));
    return Math::Vector4(values[0], values[1], values[2], values[3]);
}

template <>
inline Math::Mat3
MaterialInstance::Get<Math::Mat3>(const std::string& paramName) const {
    const MaterialParameter* param = _FindParameter(paramName);
    if (!param) return Math::Mat3();
    const size_t index =
        static_cast<size_t>(param - m_material->m_parameters.data());
    const auto& storage =
        index < m_parameterOverrides.size() && m_parameterOverrides[index]
            ? m_parameterOverrides[index]->storage
            : param->storage;
    std::array<float, 9> values;
    std::memcpy(values.data(), storage.data(), sizeof(values));
    return Math::Mat3(values.data());
}

template <>
inline Math::Mat4
MaterialInstance::Get<Math::Mat4>(const std::string& paramName) const {
    const MaterialParameter* param = _FindParameter(paramName);
    if (!param) return Math::Mat4();
    const size_t index =
        static_cast<size_t>(param - m_material->m_parameters.data());
    const auto& storage =
        index < m_parameterOverrides.size() && m_parameterOverrides[index]
            ? m_parameterOverrides[index]->storage
            : param->storage;
    std::array<float, 16> values;
    std::memcpy(values.data(), storage.data(), sizeof(values));
    return Math::Mat4(values.data());
}

/// @brief Create a MaterialInstance from this Material
/// @return MaterialInstance A new MaterialInstance with default values
/// @threadsafety not-safe
/// @since v0.0.2
inline MaterialInstance Material::CreateInstance() const {
    return MaterialInstance(*this);
}

/// @brief Clone this Material into a new MaterialInstance
/// @return MaterialInstance A new MaterialInstance with default values
/// @threadsafety not-safe
/// @since v0.0.2
inline MaterialInstance Material::Clone() const { return CreateInstance(); }

/// @brief Class to manage materials and their instances
/// @section MaterialManager
/// @since v0.0.2
class MaterialManager {
    friend struct MaterialSerializationTest;
    static std::vector<std::unique_ptr<Material>>
                     m_materials; //* Vector of all loaded materials;
    static Material& _DeserializeMaterial(scl::stream& xmlStream);

    static void _CheckPendingMaterials() {
        for (auto& mat : m_materials) {
            if (!mat->m_parametersInitialized) {
                mat->_InitMaterialParameters();
            }
        }
    };
    friend class RenderDirector;

  public:
    /// @brief Get a material by its name
    /// @param name Name of the material to get
    /// @return Material& Reference to the material with the given name or a
    /// dummy material if not found
    /// @threadsafety read-only
    /// @since v0.0.2
    static Material& GetMaterialFromFile(const std::string& filePath);

    /// @brief Get a material from a bundle by its name
    /// @param bundlePath Path to the bundle
    /// @param materialName Name of the material to get
    /// @return Material& Reference to the material with the given name or a
    /// dummy material if not found
    /// @threadsafety read-only
    /// @since v0.0.2
    static Material& GetMaterialFromBundle(const std::string& bundlePath,
                                           const std::string& materialName);

    /// @brief Save a material to disk as an asset (.mat file)
    /// @param material Material to save
    /// @param filePath Path to save the material to
    /// @threadsafety not-safe
    /// @since v0.0.3
    static void SaveMaterialToFile(const Material&    material,
                                   const std::string& filePath);

    /// @brief Serialize a new material with the ready shader's default
    /// parameters.
    /// @param name Name of the material
    /// @param shaderName Name of the shader
    /// @param output Stream receiving the material XML
    /// @return true if the shader is ready and serialization succeeded
    /// @threadsafety not-safe
    /// @since v0.0.3
    static bool SerializeNewMaterial(const std::string& name,
                                     const std::string& shaderName,
                                     scl::stream&       output);

#ifdef SYN_IS_EDITOR
    /// @brief Serialize an initialized master material for editor use.
    /// @param material Master material to serialize.
    /// @param output Stream receiving the material XML, positioned after it.
    /// @return True on success.
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.3
    static bool SerializeMaterialForEditor(const Material& material,
                                           scl::stream&    output);

    /// @brief Serialize a new material using metadata without loading a shader
    /// @param name Name of the material
    /// @param shaderName Name of the shader
    /// @param metadata Material parameters and textures from the shader
    /// metadata
    /// @param output Stream receiving the material XML
    /// @return true if serialization succeeded
    /// @threadsafety not-safe
    /// @internal
    /// @since v0.0.3
    static bool
    SerializeNewMaterialForEditor(const std::string&            name,
                                  const std::string&            shaderName,
                                  const ShaderMaterialMetadata& metadata,
                                  scl::stream&                  output);
#endif

    /// @brief Get the default PBR material
    /// @return Material& Reference to the default PBR material
    /// @threadsafety read-only
    /// @since v0.0.2
    static Material& GetDefaultMaterialPBR();

    /// @brief Get the fallback albedo texture
    /// @return bgfx::TextureHandle Handle to the fallback albedo texture
    /// @threadsafety read-only
    /// @since v0.0.2
    static bgfx::TextureHandle GetFallbackAlbedoTexture();

    /// @brief Get the fallback normal texture
    /// @return bgfx::TextureHandle Handle to the fallback normal texture
    /// @threadsafety read-only
    /// @since v0.0.2
    static bgfx::TextureHandle GetFallbackNormalTexture();

    /// @brief Check if a material with the given name exists
    /// @param name Name of the material to check
    /// @return true if the material exists, false otherwise
    /// @threadsafety read-only
    /// @since v0.0.2
    static bool MaterialExists(const std::string& name) {
        auto it = std::find_if(m_materials.begin(),
                               m_materials.end(),
                               [&](const std::unique_ptr<Material>& mat) {
                                   return mat->name == name;
                               });
        return it != m_materials.end();
    };

    /// @brief Get a material by its name
    /// @param name Name of the material to get
    /// @return Material& Reference to the material with the given name or a
    /// dummy material if not found
    /// @threadsafety read-only
    /// @since v0.0.2
    static Material& GetMaterialByName(const std::string& name) {
        auto it = std::find_if(m_materials.begin(),
                               m_materials.end(),
                               [&](const std::unique_ptr<Material>& mat) {
                                   return mat->name == name;
                               });
        if (it != m_materials.end()) {
            return *it->get();
        } else {
            Syngine::Logger::Error(
                "Material not found: " + name +
                ". Note that only materials loaded through the MaterialManager "
                "can be retrieved.");
            return GetDefaultMaterialPBR();
        }
    };

    /// @brief Create a new material with the given name and shader
    /// @param name Name of the material to create
    /// @param shader Pointer to the shader to associate with the material
    /// @return Material& Reference to the newly created material
    /// @threadsafety not-safe
    /// @since v0.0.2
    static Material& CreateMaterial(const std::string&             name,
                                    const std::unique_ptr<Shader>& shader) {
        if (MaterialExists(name)) {
            return GetMaterialByName(name);
        }
        std::unique_ptr<Material> mat =
            std::make_unique<Material>(name, shader);
        m_materials.push_back(std::move(mat));
        return *m_materials.back().get();
    };

    /// @brief Destroy all materials
    /// @threadsafety not-safe
    /// @since v0.0.2
    static void DestroyAllMaterials();
};

} // namespace Syngine
