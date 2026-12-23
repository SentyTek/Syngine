// ╒══════════════ ComponentRegistry.cpp ═╕
// │ Syngine                              │
// │ Created 2026-03-21                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include "Syngine/GameObjects/ComponentRegistry.h"
#include "Syngine/Core/Logger.h"
#include "Syngine/GameObjects/Component.h"

namespace Syngine {

void RegisterDirectionalLightComponent();

static void EnsureBuiltinsRegistered() {
    static std::once_flag once;
    std::call_once(once, []() { RegisterDirectionalLightComponent(); });
}

std::unordered_map<Syngine::ComponentTypeID, ComponentRegistry::Entry>&
ComponentRegistry::m_registry() {
    static std::unordered_map<Syngine::ComponentTypeID, Entry>
        s_map; // initialized once, avoids static-init-order issues
    return s_map;
}

void ComponentRegistry::Register(Syngine::ComponentTypeID type,
                                 ParseXmlFn               parseXml,
                                 InstantiateFn            instantiate,
                                 RegisterLuaFn            registerLua) {
    // Prevent duplicates
    if (m_registry().find(type) != m_registry().end()) {
        Logger::Error("ComponentRegistry: Component type " +
                      std::to_string(type) + " is already registered");
        return;
    }
    m_registry()[type] = { type,
                           std::move(parseXml),
                           std::move(instantiate),
                           std::move(registerLua) };
}

Serializer::DataNode
ComponentRegistry::ParseXml(Syngine::ComponentTypeID type,
                            const scl::xml::XmlElem* elem) {
    EnsureBuiltinsRegistered();
    auto it = m_registry().find(type);
    if (it == m_registry().end()) {
        Logger::Error("ComponentRegistry: No parser for component type " +
                      std::to_string(type));
        return {};
    }
    return it->second.parseXml(elem);
}

std::unique_ptr<IComponent>
ComponentRegistry::Instantiate(Syngine::ComponentTypeID    type,
                               GameObject*                 owner,
                               const Serializer::DataNode& data) {
    EnsureBuiltinsRegistered();
    auto it = m_registry().find(type);
    if (it == m_registry().end()) {
        Logger::Error("ComponentRegistry: No factory for component type " +
                      std::to_string(type));
        return nullptr;
    }
    auto component = it->second.instantiate(owner, data);
    if (!component)
        Logger::Error("ComponentRegistry: Factory failed for component type " +
                      std::to_string(type));
    return component;
}

bool ComponentRegistry::IsRegistered(Syngine::ComponentTypeID type) {
    EnsureBuiltinsRegistered();
    return m_registry().contains(type);
}

void ComponentRegistry::_RegisterAllLuaBindings(sol::state& lua) {
    EnsureBuiltinsRegistered();
    for (const auto& [type, entry] : m_registry()) {
        if (entry.registerLua) {
            entry.registerLua(lua);
        }
    }
}

} // namespace Syngine
