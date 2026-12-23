// ╒═══════════════════════ Serializer.h ═╕
// │ Syngine                              │
// │ Created 2026-01-26                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#pragma once

#include <Syngine/Core/Logger.h>
#include <Syngine/Math/Math.hpp>
#include <Syngine/Utils/UUID.h>

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <functional>

#include "../../lib/miniscl.hpp"

#define SYNINT_PREFAB_VERSION "1.0"
#define SYNINT_SCENE_VERSION "1.0"
#define SYNINT_CORESETTINGS_VERSION "1.0"

// Maximum decimal places in serialized floats. Lower values round saved data.
#ifndef SYN_SERIALIZER_FLOAT_DECIMALS
#define SYN_SERIALIZER_FLOAT_DECIMALS 5
#endif

#if SYN_SERIALIZER_FLOAT_DECIMALS < 0
#error SYN_SERIALIZER_FLOAT_DECIMALS must be non-negative
#endif

namespace Syngine {
class GameObject;    // Forward declaration to avoid circular dependency with
                     // GameObject.h
class SceneInstance; // Forward declaration to avoid circular dependency with
                     // Scene.h
namespace Internal {
std::string
ResolvePath(const char* path); // Had issues with FsUtils so added this as a
                               // workaround for now. Will refactor later.
std::string FormatSerializedFloat(float value);
} // namespace Internal

/// @brief Utility class for serializing and deserializing engine and game data
/// to disk.
/// @since v0.0.1
class Serializer {
  public:
    /// @brief A flexible data node that can represent various data types
    /// and hierarchical structures (like JSON or XML).
    /// @since v0.0.1
    class DataNode {
      public:
        using NodeMap   = std::unordered_map<std::string, DataNode>;
        using NodeArray = std::vector<DataNode>;

      private:
        // Internal data representation
        // std::monostate represents a null/empty state
        std::variant<std::monostate,
                     int,
                     uint64_t,
                     float,
                     bool,
                     std::string,
                     NodeMap,
                     NodeArray>
            m_data;

        friend class Serializer; // Allow Serializer to access private members
                                 // for serialization
      public:
        /// @brief The type of data stored in the DataNode
        /// @since v0.0.1
        enum class Type {
            Null,            //* No data
            Integer,         //* Integer number
            UnsignedInteger, //* Unsigned integer number
            Float,           //* Floating-point number
            Boolean,         //* Boolean value
            String,          //* String value
            Object,          //* Key-value map
            Array            //* Ordered list (float4, mat3, component, etc.)
        };

        /// @brief Checks if the DataNode contains a key (for Object type nodes)
        /// @param key The key to check for
        /// @return True if the key exists, false otherwise
        /// @since v0.0.1
        bool Has(const std::string& key) const;

        /// @brief Accesses a child DataNode by key (for Object type nodes)
        /// @param key The key of the child node
        /// @return Reference to the child DataNode
        /// @example playerNode["health"] = 100;
        /// @since v0.0.1
        DataNode& operator[](const std::string& key) {
            if (!std::holds_alternative<NodeMap>(m_data)) {
                m_data = NodeMap{};
            }
            auto& map = std::get<NodeMap>(m_data);
            return map[key]; // This will default-construct a new DataNode if
                             // key doesn't exist
        }

        const DataNode& operator[](const std::string& key) const {
            if (!std::holds_alternative<NodeMap>(m_data)) {
                throw std::runtime_error("DataNode is not an object");
            }
            const auto& map = std::get<NodeMap>(m_data);
            auto        it  = map.find(key);
            if (it == map.end()) {
                throw std::runtime_error("Key not found in DataNode: " + key);
            }
            return it->second;
        }

        /// @brief Assignment operator to copy data from another DataNode
        /// @param other The other DataNode to copy from
        /// @return Reference to this DataNode
        /// @since v0.0.1
        DataNode& operator=(const DataNode& other) {
            if (this != &other) {
                this->m_data = other.m_data;
            }
            return *this;
        }

        /// @brief Assignment operator to set a value directly (int, uint64_t,
        /// float, bool, string, etc.)
        /// @tparam T The type of the value to set (int, uint64_t, float, bool,
        /// std::string, etc.)
        /// @param value The value to set
        /// @return Reference to this DataNode
        /// @since v0.0.1
        template <typename T> DataNode& operator=(const T& value);

        /// @brief Assignment operator for C-style string literals to set a
        /// string value
        /// @param value The C-style string literal to set
        /// @return Reference to this DataNode
        /// @since v0.0.1
        DataNode& operator=(const char* value) {
            m_data = std::string(value);
            return *this;
        }

        /// @brief Accesses a child DataNode by index (for Array type nodes)
        /// @param index The index of the child node
        /// @return Reference to the child DataNode
        /// @example playerNode / "name" / "last" = "Marston";
        /// @since v0.0.1
        DataNode& operator/(const std::string& value) { return (*this)[value]; }

        bool operator!() const {
            return std::holds_alternative<std::monostate>(m_data);
        }

        /// @brief Converts the DataNode to a specific type
        /// @tparam T The type to convert to (int, float, bool, std::string,
        /// etc.)
        /// @param defaultValue The default value to return if conversion fails
        /// @return The converted value or the default value
        /// @since v0.0.1
        template <typename T> T As(const T& defaultValue = T()) const;

        /// @brief Sets the value of the DataNode
        /// @tparam T The type of the value to set (int, float, bool,
        /// std::string, etc.)
        /// @param value The value to set
        /// @since v0.0.1
        template <typename T> void Set(const T& value);

        /// @brief Gets the type of data stored in the DataNode
        /// @return The Type enum value representing the data type
        /// @see Serializer::DataNode::Type
        /// @since v0.0.1
        Type GetType() const;

        /// @brief Checks if the DataNode is of a specific type
        /// @return True if the DataNode is an Object type
        /// @since v0.0.1
        bool IsObject() const;

        /// @brief Checks if the DataNode is of a specific type
        /// @return True if the DataNode is an Array type
        /// @since v0.0.1
        bool IsArray() const;

        /// @brief Checks if the DataNode is null/empty
        /// @return True if the DataNode is null/empty
        /// @since v0.0.1
        bool IsNull() const;

        /// @brief Gets the size of the Array type DataNode
        /// @return The number of elements in the array
        /// @pre IsArray() must be true (DataNode is of Array type)
        /// @since v0.0.1
        size_t Size() const;

        /// @brief Accesses an element of the Array type DataNode by index
        /// @param index The index of the element to access
        /// @return Reference to the child DataNode at the specified index
        /// @pre IsArray() must be true (DataNode is of Array type)
        /// @since v0.0.1
        const DataNode& At(size_t index) const;

        /// @brief Appends a new empty DataNode to the Array type DataNode
        /// @param node The DataNode to append to the array
        /// @pre IsArray() must be true (DataNode is of Array type)
        /// @since v0.0.1
        void Append(DataNode& node);

        NodeMap::const_iterator begin() const; // Iterator for Object type nodes
        NodeMap::const_iterator end() const;   // Iterator for Object type nodes

        /// @brief Gets all keys in the Object type DataNode. For iteration.
        /// @return Vector of keys as strings
        /// @pre IsObject() must be true (DataNode is of Object type)
        /// @since v0.0.1
        std::vector<std::string> GetKeys() const;
    };

    /// @brief Represents core engine settings like video, audio, controls, etc.
    /// @since v0.0.1
    struct CoreSettings {
        struct Video {
            int width      = 1920; //* Default 1080p
            int height     = 1080; //* Default 1080p
            int windowMode = 0; //* 0 = bordered, 1 = borderless fullscreen, 2 =
                                // exclusive fullscreen
            float    brightness = 1.0f; //* Normal brightness
            bool     vSync      = true; //* V-Sync enabled by default
            bool     useShadows = true; //* Shadows enabled by default
            int      shadowDist = 500;  //* Shadow draw distance
            bool     useSSAO    = true; //* SSAO enabled by default
            DataNode customSettings; //* Custom video settings as DataNode tree
        } video;

        /// @brief Audio settings like master volume and channel volumes
        /// @since v0.0.1
        struct Audio {
            float masterVolume = 1.0f; //* Master volume (0.0 to 1.0)
            float channels[8]  = {
                1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f
            }; //* Volume for 8 audio channels
        } audio;

        /// @brief Control settings like mouse sensitivity and key bindings
        /// @since v0.0.1
        struct Controls {
            float    mouseSensitivity = 1.0f; //* Normal sensitivity
            bool     invertY = false;         //* Y-axis not inverted by default
            DataNode binds; //* Key bindings as a map of action -> key

            DataNode Serialize() const; //* Helper to serialize control settings
            void Deserialize(const DataNode& node); //* Helper to deserialize
                                                    // control settings
        } controls;

        DataNode customSettings; //* For game-specific settings as DataNode tree

        DataNode Serialize() const; //* Helper to serialize core settings
        void     Deserialize(
            const DataNode& node); //* Helper to deserialize core settings

        static bool
        SaveToFile(const std::string&  path,
                   const CoreSettings& settings); //* Save settings to file
        static CoreSettings
        LoadFromFile(const std::string& path); //* Load settings from file
    };

    /// @brief Represents a prefab/asset - a reusable GameObject template with
    /// all its components
    /// @since v0.0.1
    struct Prefab {
        std::string name;               //* Human-readable name of the prefab
        std::string guid;               //* Unique identifier for the prefab
        DataNode    rootGameObjectData; //* Serialized GameObject tree (with all
                                        // children and components)
        GameObject* rootGameObject =
            nullptr; //* Pointer to the deserialized root GameObject (not
                     // serialized, used at runtime)

        bool isValid =
            false; //* Indicates if the prefab was successfully loaded/created

        Prefab(GameObject*
                   root); // Construct prefab from a GameObject (serializes it)
        Prefab(
            const std::string& path); // Construct prefab by loading from file

        bool   SaveToFile(const std::string& path);   //* Save prefab to file
        Prefab LoadFromFile(const std::string& path); //* Load prefab from file

        static void WriteGameObject(
            const DataNode&        node,
            scl::xml::XmlDocument& doc,
            scl::xml::XmlElem*     parent); //* Helper to serialize prefab

        static DataNode&
        Deserialize(const scl::xml::XmlElem* elem,
                    DataNode& outNode); //* Helper to deserialize prefab

      private:
        Prefab();
    };

    /// @brief Represents a complete game scene with all GameObjects and scene
    /// settings
    /// @since v0.0.3
    struct Scene {
        std::string   name;               //* Human-readable name of the scene
        Syngine::UUID uuid;               //* Unique identifier for the scene
        bool          persistent = false; //* Survives single-scene loads
        bool isValid = false;   //* Set after successful data deserialization;
                                // does not validate component factories
        DataNode gameObjects;   //* Array of root GameObjects in the scene
        DataNode sceneSettings; //* Scene-specific settings (lighting, fog,
                                // skybox, etc.)

        /// @brief Encodes the scene data in a DataNode.
        /// @return A DataNode containing the scene metadata and content.
        /// @throws std::runtime_error if gameObjects is not an array.
        /// @threadsafety read-only
        /// @since v0.0.3
        DataNode Serialize() const;

        /// @brief Validates and replaces the scene data.
        /// @param node The scene data to decode.
        /// @throws std::runtime_error if required fields have invalid types.
        /// @note Validation does not check GameObject or component contents.
        /// @threadsafety not-safe
        /// @since v0.0.3
        void Deserialize(const DataNode& node);

        /// @brief Writes scene data to a versioned .scene file in XML format.
        /// @param path The destination filesystem path.
        /// @param sceneInstance The scene data to save.
        /// @return True on success, false if validation or writing fails.
        /// @note An existing file is replaced only after the new data is
        /// written.
        /// @threadsafety not-safe
        /// @since v0.0.3
        static bool SaveToFile(const std::string&   path,
                               const SceneInstance& sceneInstance);

#ifdef SYN_IS_EDITOR
        /// @brief Save a scene with additional editor-only XML metadata.
        /// @return True on success.
        /// @threadsafety not-safe
        /// @internal
        /// @since v0.0.3
        static bool SaveToFileForEditor(
            const std::string&                                 path,
            const SceneInstance&                               sceneInstance,
            const std::function<void(scl::xml::XmlDocument&)>& addMetadata);
#endif
        /// @brief Reads scene data from a versioned .scene file in XML format.
        /// @param sceneName The name of the scene to load.
        /// @param bundle Optional. The path to the bundle file, relative to the
        /// game's asset directory.
        /// @return The decoded scene, or an invalid scene if reading fails.
        /// @note A valid result does not imply that component factories exist.
        /// @note If bundle is not supplied, the scene is instead loaded from
        /// the appdata directory.
        /// @since v0.0.3
        static Scene LoadFromFile(const std::string& sceneName,
                                  const std::string& bundle = "");

      private:
        static const Scene
        _FromSceneInstance(const SceneInstance& sceneInstance);
#ifdef SYN_IS_EDITOR
        static bool _SaveToFile(
            const std::string&                                 path,
            const SceneInstance&                               sceneInstance,
            const std::function<void(scl::xml::XmlDocument&)>& addMetadata);
#else
        static bool _SaveToFile(const std::string&   path,
                                const SceneInstance& sceneInstance);
#endif
    };

    /// @brief Represents a complete game save file
    /// @since v0.0.1
    struct SaveData {
        DataNode state; //* Serialized game state (player data, world state,
                        // etc. Game sets this up)

        DataNode Serialize() const; //* Helper to serialize save data
        void
        Deserialize(const DataNode& node); //* Helper to deserialize save data

        static bool
        SaveToFile(const std::string& path,
                   const SaveData&    saveData); //* Save save data to file
        static SaveData
        LoadFromFile(const std::string& path); //* Load save data from file
    };

    // The theory behind this is that we open the bundle, extract the asset as a
    // stream, and then the caller can handle deserializing that stream into
    // whatever type T they want (like an image, model, prefab, etc.)
    /// @brief Internal helper function to read an asset from a bundle file and
    /// return it as a stream
    /// @param bundlePath The path to the bundle file
    /// @param assetPath The path to the asset within the bundle
    /// @param pack Optional Packager instance to use for reading the bundle, in
    /// which case bundlePath is ignored
    /// @return A stream containing the asset data, or an empty stream if there
    /// was an error
    /// @since v0.0.1
    /// @internal
    static inline scl::stream
    _ReadFromBundle(const std::string&   bundlePath,
                    const std::string&   assetPath,
                    scl::pack::Packager& pack = *(new scl::pack::Packager()),
                    bool                 closePackager = true) {
        try {
            // Check if the packager is already open; if not, open the bundle
            // file
            if (pack.index().empty()) {
                scl::path resolvedBundlePath =
                    Internal::ResolvePath(bundlePath.c_str()).c_str();
                if (!resolvedBundlePath.exists()) {
                    Logger::LogF(LogLevel::ERR,
                                 true,
                                 "Bundle file not found: %s",
                                 bundlePath.c_str());
                    return scl::stream();
                }
                if (!pack.open(resolvedBundlePath)) {
                    Logger::LogF(LogLevel::ERR,
                                 true,
                                 "Failed to open bundle: %s",
                                 bundlePath.c_str());
                    return scl::stream();
                }
            }

            // miniscl bug workaround:
            // Calling openFile() for a missing asset creates an "active" index
            // with a null stream; Packager::close()/destructor later
            // dereferences it.
            const auto& index = pack.index();
            if (index.find(assetPath.c_str()) == index.end()) {
                Logger::LogF(LogLevel::ERR,
                             true,
                             "Asset not found in bundle index: %s",
                             assetPath.c_str());
                pack.close();
                return scl::stream();
            }

            scl::pack::PackIndex* wts = pack.openFile(assetPath.c_str());

            if (!wts || !wts->stream()) {
                Logger::LogF(
                    LogLevel::ERR,
                    false,
                    "Failed to open asset in bundle: %s. Does the asset exist?",
                    assetPath.c_str());
                if (closePackager) {
                    pack.close();
                }
                return scl::stream();
            }

            wts->waitable().wait();
            scl::stream ms;
            size_t      dataSize = wts->stream()->size();
            ms.write(wts->stream()->data(), dataSize);
            ms.seek(scl::StreamPos::start, 0);

            if (closePackager) {
                pack.close();
            }
            return ms;
        } catch (const std::exception& e) {
            Logger::LogF(
                LogLevel::ERR, true, "Error reading from bundle: %s", e.what());
            return scl::stream();
        }
    }

    /// @brief Helper to parse float arrays from a delimited string
    /// @param value The string value to parse (expected format: "x,y,z") (or
    /// whatever delimiter is specified)
    /// @param delimiter The character used to separate values in the string
    /// @return A vector of floats with the parsed values, or an empty vector if
    /// parsing fails
    /// @since v0.0.1
    /// @internal
    static inline std::vector<float> SplitFloat(scl::string& value,
                                                const char   delimiter = ',') {
        // See SplitString for explanation of CSV parsing logic
        std::string        delimiterStr(1, delimiter);
        std::vector<float> floats;
        size_t             end = value.ffi(delimiterStr);
// Suppress conversion warning from __int64 to uint and from size_t to uint
#pragma warning(push)
#pragma warning(disable : 4244)
#pragma warning(disable : 4267)
        while (end != std::string::npos) {
            floats.push_back(std::stof(value.substr(0, end).cstr()));
            value = value.substr(end + 1);
            end   = value.ffi(delimiterStr);
        }
        floats.push_back(std::stof(value.cstr()));
#pragma warning(pop)
        return floats;
    }

    /// @brief Helper to parse int arrays from a delimited string
    /// @param value The string value to parse (expected format: "x,y,z") (or
    /// whatever delimiter is specified)
    /// @param delimiter The character used to separate values in the string
    /// @return A vector of ints with the parsed values, or an empty vector if
    /// parsing fails
    /// @since v0.0.1
    /// @internal
    static inline std::vector<int> SplitInt(scl::string& value,
                                            const char   delimiter = ',') {
        std::string delimiterStr(1, delimiter);
        // See SplitString for explanation of CSV parsing logic
        std::vector<int> ints;
        size_t           end = value.ffi(delimiterStr);
        // Suppress conversion warning from size_t to uint
#pragma warning(push)
#pragma warning(disable : 4267)
        while (end != std::string::npos) {
            ints.push_back(std::stoi(value.substr(0, end).cstr()));
            value = value.substr(end + 1);
            end   = value.ffi(delimiterStr);
        }
        ints.push_back(std::stoi(value.cstr()));
#pragma warning(pop)
        return ints;
    }

    /// @brief Helper to parse string arrays from a delimited string
    /// @param value The string value to parse (expected format:
    /// "str1,str2,str3") (or whatever delimiter is specified)
    /// @param delimiter The character used to separate values in the string
    /// @return A vector of strings with the parsed values, or an empty vector
    /// if parsing fails
    /// @since v0.0.1
    /// @internal
    static inline std::vector<std::string>
    SplitString(scl::string value, const char delimiter = ',') {
        std::string delimiterStr(1, delimiter);
        // tags are CSV in XML, convert back to array
        std::vector<std::string> tags;
        long long end = value.ffi(delimiterStr); // Find first comma
        // Suppress conversion warning from __int64 to uint
#pragma warning(push)
#pragma warning(disable : 4244)
        while (end != std::string::npos) {
            tags.push_back(
                value.substr(0, end)
                    .cstr()); // Extract substring up to comma as a tag
            value = value.substr(end + 1); // Remove parsed part from string
            end =
                value.ffi(delimiterStr); // Find next comma in remaining string
        }
        tags.push_back(value.cstr()); // Last tag after final comma
#pragma warning(pop)
        return tags;
    }

  private:
    static CoreSettings
        m_coreSettings; //* Cached core settings in memory for quick access

    /// @brief Load CoreSetting into memory
    /// @param gameName The name of the game (used to determine settings file
    /// path)
    /// @since v0.0.1
    /// @internal
    static void _LoadCoreSettings(const std::string& gameName);

    /// @brief Save the current CoreSettings in memory to disk
    /// @param gameName The name of the game (used to determine settings file)
    /// @since v0.0.1
    /// @internal
    static void _SaveCoreSettings(const std::string& gameName);

    /// @brief Load a section of CoreSettings
    /// @tparam T The type of the section to load (Video, Audio, Controls)
    /// @return The loaded section data
    /// @since v0.0.1
    /// @internal
    template <typename T> static T* _LoadCoreSettingsCategory();

    friend class Core;
    friend class RenderDirector;
    friend class Window;
};

// Template implementations for DataNode
// MARK: As<>() conversions

template <>
inline std::vector<float> Serializer::DataNode::As<std::vector<float>>(
    const std::vector<float>& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto&        arr = std::get<NodeArray>(m_data);
    std::vector<float> out;
    out.reserve(arr.size());
    for (const auto& elem : arr) {
        out.push_back(elem.As<float>(0.0f));
    }
    return out;
}

template <>
inline std::vector<int> Serializer::DataNode::As<std::vector<int>>(
    const std::vector<int>& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto&      arr = std::get<NodeArray>(m_data);
    std::vector<int> out;
    out.reserve(arr.size());
    for (const auto& elem : arr) {
        out.push_back(elem.As<int>(0));
    }
    return out;
}

template <>
inline std::vector<std::string>
Serializer::DataNode::As<std::vector<std::string>>(
    const std::vector<std::string>& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto&              arr = std::get<NodeArray>(m_data);
    std::vector<std::string> out;
    out.reserve(arr.size());
    for (const auto& elem : arr) {
        out.push_back(elem.As<std::string>(""));
    }
    return out;
}

template <>
inline Syngine::Math::Quaternion
Serializer::DataNode::As<Syngine::Math::Quaternion>(
    const Syngine::Math::Quaternion& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto& arr = std::get<NodeArray>(m_data);
    if (arr.size() != 4) return defaultValue;
    return Syngine::Math::Quaternion(arr[0].As<float>(),
                                     arr[1].As<float>(),
                                     arr[2].As<float>(),
                                     arr[3].As<float>());
}

template <>
inline Syngine::Math::Vector3 Serializer::DataNode::As<Syngine::Math::Vector3>(
    const Syngine::Math::Vector3& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto& arr = std::get<NodeArray>(m_data);
    if (arr.size() != 3) {
        return defaultValue;
    }

    return Syngine::Math::Vector3(
        arr[0].As<float>(0.0f), arr[1].As<float>(0.0f), arr[2].As<float>(0.0f));
}

template <>
inline Syngine::Math::Vector4 Serializer::DataNode::As<Syngine::Math::Vector4>(
    const Syngine::Math::Vector4& defaultValue) const {
    if (!std::holds_alternative<NodeArray>(m_data)) {
        return defaultValue;
    }

    const auto& arr = std::get<NodeArray>(m_data);
    if (arr.size() != 4) {
        return defaultValue;
    }

    return Syngine::Math::Vector4(arr[0].As<float>(0.0f),
                                  arr[1].As<float>(0.0f),
                                  arr[2].As<float>(0.0f),
                                  arr[3].As<float>(1.0f));
}

template <>
inline Syngine::UUID Serializer::DataNode::As<Syngine::UUID>(
    const Syngine::UUID& defaultValue) const {
    if (std::holds_alternative<std::string>(m_data)) {
        return Syngine::UUIDFromString(As<std::string>(""));
    }

    if (!std::holds_alternative<NodeArray>(m_data)) return defaultValue;

    const auto& arr = std::get<NodeArray>(m_data);
    if (arr.empty()) {
        return defaultValue;
    }

    return Syngine::UUIDFromString(arr[0].As<std::string>(""));
}

// Generic template for other types that don't have a specific specialization
template <typename T>
inline T Serializer::DataNode::As(const T& defaultValue) const {
    if (std::holds_alternative<T>(m_data)) {
        return std::get<T>(m_data);
    }
    return defaultValue;
}

// MARK: Set() and operator=() for setting values in DataNode
template <typename T> inline void Serializer::DataNode::Set(const T& value) {
    m_data = value;
}

template <>
inline Serializer::DataNode&
    Serializer::DataNode::operator= <int>(const int& value) {
    m_data = value;
    return *this;
}

template <>
inline Serializer::DataNode&
    Serializer::DataNode::operator= <float>(const float& value) {
    m_data = value;
    return *this;
}

template <>
inline Serializer::DataNode&
    Serializer::DataNode::operator= <bool>(const bool& value) {
    m_data = value;
    return *this;
}

template <>
inline Serializer::DataNode&
    Serializer::DataNode::operator= <std::string>(const std::string& value) {
    m_data = value;
    return *this;
}

template <>
inline Serializer::DataNode&
    Serializer::DataNode::operator= <const char*>(const char* const& value) {
    m_data = std::string(value);
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <std::vector<float>>(const std::vector<float>& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    for (const auto& elem : value) {
        arr.emplace_back().Set(elem);
    }
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <std::vector<int>>(const std::vector<int>& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    for (const auto& elem : value) {
        arr.emplace_back().Set(elem);
    }
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <std::vector<std::string>>(const std::vector<std::string>& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    for (const auto& elem : value) {
        arr.emplace_back().Set(elem);
    }
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <Syngine::Math::Vector3>(const Syngine::Math::Vector3& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    arr.emplace_back().Set(value.x());
    arr.emplace_back().Set(value.y());
    arr.emplace_back().Set(value.z());
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <Syngine::Math::Vector4>(const Syngine::Math::Vector4& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    arr.emplace_back().Set(value.x());
    arr.emplace_back().Set(value.y());
    arr.emplace_back().Set(value.z());
    arr.emplace_back().Set(value.w());
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <Syngine::Math::Quaternion>(const Syngine::Math::Quaternion& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    arr.emplace_back().Set(value.x());
    arr.emplace_back().Set(value.y());
    arr.emplace_back().Set(value.z());
    arr.emplace_back().Set(value.w());
    return *this;
}

template <>
inline Serializer::DataNode& Serializer::DataNode::operator=
    <Syngine::UUID>(const Syngine::UUID& value) {
    m_data    = NodeArray{};
    auto& arr = std::get<NodeArray>(m_data);
    arr.emplace_back().Set(value.ToString());
    return *this;
}

// Generic template for other types that don't have a specific specialization
template <typename T>
inline Serializer::DataNode& Serializer::DataNode::operator=(const T& value) {
    m_data = value;
    return *this;
}

// CoreSettings things
template <typename T> inline T* Serializer::_LoadCoreSettingsCategory() {
    if constexpr (std::is_same_v<T, CoreSettings::Video>) {
        return &m_coreSettings.video;
    } else if constexpr (std::is_same_v<T, CoreSettings::Audio>) {
        return &m_coreSettings.audio;
    } else if constexpr (std::is_same_v<T, CoreSettings::Controls>) {
        return &m_coreSettings.controls;
    } else {
        static_assert(false, "Unsupported CoreSettings category");
    }
}

} // namespace Syngine
