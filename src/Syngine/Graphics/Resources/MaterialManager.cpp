// ╒════════════════════════════ MaterialManager.cpp ═╕
// │ Syngine                              │
// │ Created 2026-07-25                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <Syngine/Graphics/Resources/MaterialManager.h>
#include <Syngine/Utils/Serializer.h>
#include "SDL3/SDL_iostream.h"
#include "Syngine/Utils/FsUtils.h"

#include "bgfx/bgfx.h"
#include "bgfx/defines.h"

#include <charconv>
#include <cstddef>
#include <limits>
#include <memory>
#include <miniscl.hpp>

#define SYNINT_MATERIAL_VERSION "1.0"

namespace Syngine {

std::vector<std::unique_ptr<Material>> MaterialManager::m_materials;

namespace {

bgfx::TextureHandle
_CreateSolidRGBA8Texture(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const uint8_t pixel[4] = { r, g, b, a };
    return bgfx::createTexture2D(1,
                                 1,
                                 false,
                                 1,
                                 bgfx::TextureFormat::RGBA8,
                                 BGFX_SAMPLER_MIN_POINT |
                                     BGFX_SAMPLER_MAG_POINT,
                                 bgfx::copy(pixel, sizeof(pixel)));
}

bgfx::TextureHandle _CreateFlatNormalTexture() {
    static bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    if (!bgfx::isValid(texture)) {
        texture = _CreateSolidRGBA8Texture(128, 128, 255, 255);
    }
    return texture;
}

bgfx::TextureHandle _CreateFallbackAlbedoTexture() {
    static bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    if (!bgfx::isValid(texture)) {
        texture = _CreateSolidRGBA8Texture(255, 0, 255, 255);
    }
    return texture;
}

void _SetMaterialAttributes(scl::xml::XmlDocument& doc,
                            const std::string&     name,
                            const std::string&     shaderName) {
    doc.set_tag("Material");
    doc.add_attr(doc.new_attr("name", name));
    doc.add_attr(doc.new_attr("Version", SYNINT_MATERIAL_VERSION));
    doc.add_attr(doc.new_attr("shader", shaderName));
}

} // namespace

Material& MaterialManager::_DeserializeMaterial(scl::stream& xmlStream) {
    scl::xml::XmlDocument doc;
    scl::string           xmlStr;
    xmlStream.seek(scl::StreamPos::start, 0);
    xmlStr.clear();
    xmlStream >> xmlStr;
    if (!doc.load_string(xmlStr)) {
        Syngine::Logger::LogF(
            Syngine::LogLevel::ERR, true, "Failed to parse material XML");
        static Material dummy("");
        return dummy;
    }

    auto versionAttr = doc.find_attr("Version");
    if (!versionAttr || versionAttr->data() != SYNINT_MATERIAL_VERSION) {
        Syngine::Logger::LogF(
            Syngine::LogLevel::ERR, true, "Material version mismatch");
        static Material dummy("");
        return dummy;
    }

    if (doc.tag() != "Material") {
        Syngine::Logger::LogF(
            Syngine::LogLevel::ERR, true, "Material XML missing root element");
        static Material dummy("");
        return dummy;
    }

    std::string matName = doc.find_attr("name")
                              ? doc.find_attr("name")->data().cstr()
                              : "unknown material";
    std::string shaderName =
        doc.find_attr("shader") ? doc.find_attr("shader")->data().cstr() : "";
    if (!ShaderManager::Get(shaderName) ||
        !ShaderManager::Get(shaderName)->isValid) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              true,
                              "Failed to find shader: %s",
                              shaderName.c_str());
        static Material dummy("");
        return dummy;
    }

    // Load params first, apply later
    std::vector<MaterialParameter> parameters;
    auto                           paramElems = doc.find_children("Parameters");
    if (!paramElems.empty()) {
        auto* paramElem = paramElems.front();
        for (auto param : paramElem->find_children("Parameter")) {
            if (param) {
                auto nameAttr  = param->find_attr("name");
                auto valueAttr = param->find_attr("value");
                if (nameAttr && valueAttr) {
                    // Stored as hex string in the XML
                    std::array<std::byte, 64> valueArray;
                    const std::string valueStr = valueAttr->data().cstr();
                    if (valueStr.size() != valueArray.size() * 2) {
                        Syngine::Logger::LogF(
                            Syngine::LogLevel::ERR,
                            true,
                            "Invalid hex value for material parameter '%s'",
                            nameAttr->data().cstr());
                        static Material dummy("");
                        return dummy;
                    }
                    for (size_t i = 0; i < valueArray.size(); ++i) {
                        const char*  begin = valueStr.data() + i * 2;
                        unsigned int byte  = 0;
                        const auto   result =
                            std::from_chars(begin, begin + 2, byte, 16);
                        if (result.ec != std::errc{} ||
                            result.ptr != begin + 2) {
                            Syngine::Logger::LogF(
                                Syngine::LogLevel::ERR,
                                true,
                                "Invalid hex value for material parameter '%s'",
                                nameAttr->data().cstr());
                            static Material dummy("");
                            return dummy;
                        }
                        valueArray[i] = static_cast<std::byte>(byte);
                    }

                    parameters.push_back(
                        { nameAttr->data().cstr(), valueArray });
                }
            }
        }
    }

    // Apply parameters after loading them
    Material& mat = CreateMaterial(matName, ShaderManager::Get(shaderName));
    for (const auto& param : parameters) {
        auto it = std::find_if(
            mat.m_parameters.begin(),
            mat.m_parameters.end(),
            [&](const MaterialParameter& p) { return p.name == param.name; });
        if (it != mat.m_parameters.end()) {
            *it = param;
        } else {
            mat.m_parameters.push_back(param);
        }
    }

    auto texElems = doc.find_children("Textures");
    if (!texElems.empty()) {
        auto* texElem = texElems.front();
        for (auto tex : texElem->find_children("Texture")) {
            if (tex) {
                auto nameAttr         = tex->find_attr("name");
                auto samplerFlagsAttr = tex->find_attr("samplerFlags");
                auto stageAttr        = tex->find_attr("stage");
                if (nameAttr && samplerFlagsAttr && stageAttr) {
                    const std::string flagsText =
                        samplerFlagsAttr->data().cstr();
                    const std::string stageText   = stageAttr->data().cstr();
                    uint32_t          flags       = std::stoi(flagsText);
                    unsigned int      stage       = std::stoul(stageText);
                    const std::string textureName = nameAttr->data().cstr();
                    auto              existing =
                        std::find_if(mat.m_textures.begin(),
                                     mat.m_textures.end(),
                                     [&](const TextureParameter& texture) {
                                         return texture.name == textureName;
                                     });
                    if (existing != mat.m_textures.end()) {
                        existing->samplerFlags = flags;
                        existing->stage        = static_cast<uint8_t>(stage);
                    } else {
                        mat.m_textures.push_back(
                            { textureName,
                              BGFX_INVALID_HANDLE,
                              flags,
                              static_cast<uint8_t>(stage) });
                    }
                }
            }
        }
    }

    return mat;
}

Material&
MaterialManager::GetMaterialFromBundle(const std::string& bundlePath,
                                       const std::string& materialName) {
    scl::stream xmlStream =
        Serializer::_ReadFromBundle(bundlePath, materialName);

    return _DeserializeMaterial(xmlStream);
}

Material& MaterialManager::GetMaterialFromFile(const std::string& filePath) {
    std::string filePathStr(_ResolveOSPath(filePath));

    scl::stream xmlStream;
    xmlStream.open(scl::path(filePathStr), scl::OpenMode::READ);
    if (!xmlStream.is_open()) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              true,
                              "Failed to open material file %s",
                              filePathStr.c_str());
        static Material dummy("");
        return dummy;
    }

    return _DeserializeMaterial(xmlStream);
}

void MaterialManager::SaveMaterialToFile(const Material&    material,
                                         const std::string& filePath) {

    scl::xml::XmlDocument xml;
    material._Serialize(xml);

    scl::stream file;
    file.open(scl::path(filePath), scl::OpenMode::RWTRUNC);
    if (xml.print(file).code != scl::xml::OK) {
        Syngine::Logger::LogF(Syngine::LogLevel::ERR,
                              true,
                              "Failed to save material to file %s",
                              filePath.c_str());
    }
    file.close();
}

bool MaterialManager::SerializeNewMaterial(const std::string& name,
                                           const std::string& shaderName,
                                           scl::stream&       output) {
    const auto* shader = ShaderManager::GetIfReady(shaderName);
    if (!shader) {
        Logger::Error(
            "Cannot create material: shader is not loaded or ready: " +
            shaderName);
        return false;
    }
    Material              material(name, *shader);
    scl::xml::XmlDocument xml;
    material._Serialize(xml);
    if (xml.print(output).code != scl::xml::OK) {
        Logger::Error("Failed to serialize new material: " + name);
        return false;
    }
    return true;
}

#ifdef SYN_IS_EDITOR
bool MaterialManager::SerializeMaterialForEditor(const Material& material,
                                                 scl::stream&    output) {
    if (!material.m_parametersInitialized || !material.shader ||
        !material.shader->isValid) {
        Logger::Error("Cannot serialize an uninitialized material: " +
                      material.name);
        return false;
    }
    scl::xml::XmlDocument xml;
    material._Serialize(xml);
    if (xml.print(output).code != scl::xml::OK) {
        Logger::Error("Failed to serialize material: " + material.name);
        return false;
    }
    output.seek(scl::StreamPos::start, 0);
    return true;
}

bool MaterialManager::SerializeNewMaterialForEditor(
    const std::string&            name,
    const std::string&            shaderName,
    const ShaderMaterialMetadata& metadata,
    scl::stream&                  output) {
    Material material(name);
    material._InitMaterialParameters(metadata.parameters, metadata.textures);
    scl::xml::XmlDocument xml;
    material._Serialize(xml, shaderName);
    if (xml.print(output).code != scl::xml::OK) {
        Logger::Error("Failed to serialize new material: " + name);
        return false;
    }
    return true;
}
#endif

Material& MaterialManager::GetDefaultMaterialPBR() {
    const std::string name     = "default_pbr";
    Material*         existing = nullptr;
    if (MaterialManager::MaterialExists(name)) {
        existing = &MaterialManager::GetMaterialByName(name);
    }
    Material& mat =
        existing
            ? *existing
            : MaterialManager::CreateMaterial(name, ShaderManager::Get(name));

    const auto initialize = [](Material& material) {
        material._SetDefault("u_materialParams1",
                             Math::Vector4(0.0f, 0.2f, 0.0f, 0.0f).data(),
                             sizeof(Math::Vector4));
        material._SetDefault("u_materialParams2",
                             Math::Vector4(0.0f, 0.0f, 0.0f, 0.0f).data(),
                             sizeof(Math::Vector4));
        material._SetDefault("u_uvScale",
                             Math::Vector4(1.0f, 1.0f, 1.0f, 0.0f).data(),
                             sizeof(Math::Vector4));
        material._SetDefault("u_baseColor",
                             Math::Vector4(1.0f, 1.0f, 1.0f, 1.0f).data(),
                             sizeof(Math::Vector4));
        material._SetDefaultTexture("s_albedo",
                                    GetFallbackAlbedoTexture(),
                                    BGFX_SAMPLER_MIN_ANISOTROPIC,
                                    0);
        material._SetDefaultTexture("s_normalMap",
                                    GetFallbackNormalTexture(),
                                    BGFX_SAMPLER_MIN_ANISOTROPIC,
                                    2);
    };

    mat._SetDeferredInitialization(initialize);
    return mat;
}

bgfx::TextureHandle MaterialManager::GetFallbackAlbedoTexture() {
    return _CreateFallbackAlbedoTexture();
}

bgfx::TextureHandle MaterialManager::GetFallbackNormalTexture() {
    return _CreateFlatNormalTexture();
}

void MaterialManager::DestroyAllMaterials() {
    // Loop over and destroy each bgfx texture handle in each material
    for (auto& mat : m_materials) {
        for (auto& textureParam : mat->m_textures) {
            if (bgfx::isValid(textureParam.handle)) {
                bgfx::destroy(textureParam.handle);
            }
        }
    }
    m_materials.clear();
}

void Material::_Serialize(scl::xml::XmlDocument& doc) const {
    _Serialize(doc, shader ? shader->shaderName : "default_pbr");
}

void Material::_Serialize(scl::xml::XmlDocument& doc,
                          const std::string&     shaderName) const {
    _SetMaterialAttributes(doc, name, shaderName);

    if (!this->m_parameters.empty()) {
        scl::xml::XmlElem* paramsElem = doc.new_elem("Parameters");
        doc.add_child(paramsElem);
        for (const auto& param : m_parameters) {
            scl::xml::XmlElem* paramElem = doc.new_elem("Parameter");
            paramElem->add_attr(doc.new_attr("name", param.name));
            // gotta convert the std byte array into hex
            std::ostringstream oss;
            for (auto byte : param.storage) {
                oss << std::hex << std::setw(2) << std::setfill('0')
                    << static_cast<int>(byte);
            }
            paramElem->add_attr(doc.new_attr("value", oss.str()));
            paramsElem->add_child(paramElem);
        }
    }

    // textures will be properly serialized Someday:tm:
    if (!m_textures.empty()) {
        scl::xml::XmlElem* texturesElem = doc.new_elem("Textures");
        doc.add_child(texturesElem);
        for (const auto& texture : m_textures) {
            scl::xml::XmlElem* textureElem = doc.new_elem("Texture");
            textureElem->add_attr(doc.new_attr("name", texture.name));
            textureElem->add_attr(doc.new_attr(
                "samplerFlags", std::to_string(texture.samplerFlags)));
            textureElem->add_attr(
                doc.new_attr("stage", std::to_string(texture.stage)));
            texturesElem->add_child(textureElem);
        }
    }
}

} // namespace Syngine
