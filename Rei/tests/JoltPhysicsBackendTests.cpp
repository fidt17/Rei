#include "pch.h"
#include "catch_amalgamated.hpp"

#include "Modules/Physics/Backend/IPhysicsBackend.h"
#include "Modules/Physics/Backend/Jolt/JoltPhysicsBackend.h"

namespace
{
    using namespace rei::physics;
    using namespace rei::physics::internal;

    const rei::math::Vector3 BOX_HALF_EXTENTS{0.5f, 1.0f, 1.5f};
}

TEST_CASE("Jolt backend creates moves and removes a static body", "[native][jolt]")
{
    const auto backend = CreateJoltPhysicsBackend({});
    const BodyHandle body{1};
    const BodyTransform destination{.Position = {4.0f, 2.0f, -3.0f}, .Rotation = {0.0f, 0.0f, 1.0f, 0.0f}};

    CHECK(backend->AddBody({}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::InvalidHandle);
    REQUIRE(backend->AddBody(body, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::Success);
    CHECK(backend->AddBody(body, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::InvalidHandle);
    CHECK(backend->SetBodyTransform(body, destination) == BodyOperationStatus::Success);
    REQUIRE(backend->RemoveBody(body) == BodyOperationStatus::Success);
    CHECK(backend->SetBodyTransform(body, destination) == BodyOperationStatus::InvalidHandle);
    CHECK(backend->RemoveBody(body) == BodyOperationStatus::InvalidHandle);
}

TEST_CASE("Jolt backend enforces the configured body capacity and reuses freed slots", "[native][jolt]")
{
    const auto backend = CreateJoltPhysicsBackend({.MaxBodies = 2});
    REQUIRE(backend->AddBody({1}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::Success);
    REQUIRE(backend->AddBody({2}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::Success);
    CHECK(backend->AddBody({3}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::CapacityExceeded);
    CHECK(backend->SetBodyTransform({3}, {}) == BodyOperationStatus::InvalidHandle);
    REQUIRE(backend->RemoveBody({1}) == BodyOperationStatus::Success);
    CHECK(backend->AddBody({3}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 0, {}, std::nullopt, false) == BodyOperationStatus::Success);
}

TEST_CASE("Jolt backend rejects body layers outside the configured range", "[native][jolt]")
{
    const auto backend = CreateJoltPhysicsBackend({.ObjectLayerCount = 2});
    CHECK(backend->AddBody({1}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 2, {}, std::nullopt, false) == BodyOperationStatus::InvalidLayer);
    CHECK(backend->AddBody({1}, {}, BoxShape{BOX_HALF_EXTENTS, {}}, BodyMotion::Static, 1, {}, std::nullopt, false) == BodyOperationStatus::Success);
}

TEST_CASE("Jolt backend rejects invalid physics settings", "[native][jolt]")
{
    CHECK_THROWS(CreateJoltPhysicsBackend({.MaxBodies = 0}));
    CHECK_THROWS(CreateJoltPhysicsBackend({.ObjectLayerCount = 0}));
    CHECK_THROWS(CreateJoltPhysicsBackend({.ObjectLayerCount = 257}));
}
