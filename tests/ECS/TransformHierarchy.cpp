// ╒═════════════ TransformHierarchy.cpp ═╕
// │ Syngine                              │
// │ Created 2026-06-13                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "../defines.h"
#include "Syngine/Scene/GameObjectRegistry.h"
#include <Syngine/Syngine.h>

#include <cstdint>

using namespace Syngine;
using namespace Syngine::Math;
using namespace Catch::Matchers;

// Collection of tests for Transform component hierarchy management

// Tests that movement of a parent GameObject propagates correctly to its
// children
TEST_CASE("Parent Movement Propagation in children", "[ECS]") {
    GameObjectRegistry::Clear();

    auto& parent = GameObjectRegistry::CreateGameObject(
        "Parent", "default", std::vector<std::string>{});
    auto& child = GameObjectRegistry::CreateGameObject(
        "Child", "default", std::vector<std::string>{});

    auto* parentTransform = parent.AddComponent<TransformComponent>();
    auto* childTransform  = child.AddComponent<TransformComponent>();
    child.SetParent(&parent);

    REQUIRE(parentTransform != nullptr);
    REQUIRE(childTransform != nullptr);

    const uint64_t childVersion = childTransform->GetVersion();
    parentTransform->SetPosition(SVec3(10.0f, 0.0f, 0.0f));
    REQUIRE(childTransform->GetVersion() > childVersion);
    REQUIRE_THAT(childTransform->GetWorldPosition().x(),
                 WithinAbs(10.0f, FLOAT_MARGIN));

    GameObjectRegistry::Clear();
    REQUIRE(GameObjectRegistry::GetAllGameObjects().empty());
}

// Tests that local and world getters work for child GameObjects
TEST_CASE("Local and World Getters in children", "[ECS]") {
    // Logic behind this is if a child is spawned at (0, 5, 0) (parent at
    // origin), and parent is moved down 5 meters, child should be at origin
    GameObjectRegistry::Clear();

    auto& parent = GameObjectRegistry::CreateGameObject(
        "Parent", "default", std::vector<std::string>{});
    auto& child = GameObjectRegistry::CreateGameObject(
        "Child", "default", std::vector<std::string>{});

    auto* parentTransform = parent.AddComponent<TransformComponent>();
    auto* childTransform  = child.AddComponent<TransformComponent>();
    childTransform->SetPosition(SVec3(0.f, 5.f, 0.f));
    child.SetParent(&parent);

    REQUIRE_THAT(childTransform->GetWorldPosition().y(),
                 WithinAbs(5.0f, FLOAT_MARGIN));
    REQUIRE_THAT(childTransform->GetPosition().y(),
                 WithinAbs(5.0f, FLOAT_MARGIN));

    parent.GetComponent<TransformComponent>()->SetPosition(
        SVec3(0.f, -5.f, 0.f));

    REQUIRE_THAT(childTransform->GetWorldPosition().y(),
                 WithinAbs(0.0f, FLOAT_MARGIN));
    REQUIRE_THAT(childTransform->GetPosition().y(),
                 WithinAbs(5.0f, FLOAT_MARGIN));

    GameObjectRegistry::Clear();
}

TEST_CASE("Parent rotation orbits children around the parent", "[ECS]") {
    GameObjectRegistry::Clear();

    auto& parent = GameObjectRegistry::CreateGameObject(
        "Parent", "default", std::vector<std::string>{});
    auto& child = GameObjectRegistry::CreateGameObject(
        "Child", "default", std::vector<std::string>{});

    auto* parentTransform = parent.AddComponent<TransformComponent>();
    auto* childTransform  = child.AddComponent<TransformComponent>();
    childTransform->SetPosition(SVec3(1.0f, 0.0f, 0.0f));
    child.SetParent(&parent);

    parentTransform->SetRotationQuat(
        Quaternion(SVec3(0.0f, 0.0f, 1.0f), DEG2RAD(90.0f)));

    const SVec3 childWorldPosition = childTransform->GetWorldPosition();
    REQUIRE_THAT(childWorldPosition.x(), WithinAbs(0.0f, FLOAT_MARGIN));
    REQUIRE_THAT(childWorldPosition.y(), WithinAbs(1.0f, FLOAT_MARGIN));
    REQUIRE_THAT(childWorldPosition.z(), WithinAbs(0.0f, FLOAT_MARGIN));

    GameObjectRegistry::Clear();
}
