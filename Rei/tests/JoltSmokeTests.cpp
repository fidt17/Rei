#include "pch.h"
#include "catch_amalgamated.hpp"

#include "ReiJoltConfig.h"
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

namespace
{
    struct JoltRegistration
    {
        JoltRegistration()
        {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = new JPH::Factory();
            JPH::RegisterTypes();
        }

        ~JoltRegistration()
        {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }
    };
}

TEST_CASE("Jolt simulates a sphere falling onto a static floor after repeated startup", "[native][jolt]")
{
    REQUIRE(JPH::VerifyJoltVersionID());

    constexpr JPH::ObjectLayer STATIC_LAYER = 0;
    constexpr JPH::ObjectLayer DYNAMIC_LAYER = 1;
    constexpr f32 STEP_SECONDS = 1.0f / 60.0f;
    constexpr f32 START_HEIGHT = 4.0f;
    constexpr f32 RADIUS = 0.5f;

    for (i32 session = 0; session < 2; ++session)
    {
        CAPTURE(session);
        REQUIRE(JPH::Factory::sInstance == nullptr);
        JoltRegistration registration;

        JPH::BroadPhaseLayerInterfaceTable layers(2, 2);
        layers.MapObjectToBroadPhaseLayer(STATIC_LAYER, JPH::BroadPhaseLayer(0));
        layers.MapObjectToBroadPhaseLayer(DYNAMIC_LAYER, JPH::BroadPhaseLayer(1));
        JPH::ObjectLayerPairFilterTable pairs(2);
        pairs.EnableCollision(STATIC_LAYER, DYNAMIC_LAYER);
        JPH::ObjectVsBroadPhaseLayerFilterTable broadPhaseFilter(layers, 2, pairs, 2);

        JPH::TempAllocatorImpl temporaryStorage(1024 * 1024);
        JPH::JobSystemSingleThreaded jobs(JPH::cMaxPhysicsJobs);
        JPH::PhysicsSystem world;
        world.Init(64, 0, 64, 64, layers, broadPhaseFilter, pairs);
        world.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));
        auto& bodies = world.GetBodyInterface();

        const JPH::BodyCreationSettings floorSettings(new JPH::BoxShape(JPH::Vec3(5.0f, 0.5f, 5.0f)),
            JPH::RVec3(0.0f, -0.5f, 0.0f), JPH::Quat::sIdentity(), JPH::EMotionType::Static, STATIC_LAYER);
        const auto floor = bodies.CreateAndAddBody(floorSettings, JPH::EActivation::DontActivate);
        REQUIRE_FALSE(floor.IsInvalid());

        const JPH::BodyCreationSettings sphereSettings(new JPH::SphereShape(RADIUS),
            JPH::RVec3(0.0f, START_HEIGHT, 0.0f), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, DYNAMIC_LAYER);
        const auto sphere = bodies.CreateAndAddBody(sphereSettings, JPH::EActivation::Activate);
        REQUIRE_FALSE(sphere.IsInvalid());

        for (i32 tick = 0; tick < 180; ++tick)
        {
            const auto result = world.Update(STEP_SECONDS, 1, &temporaryStorage, &jobs);
            REQUIRE(result == JPH::EPhysicsUpdateError::None);
            if (tick == 14)
            {
                CHECK(bodies.GetPosition(sphere).GetY() < START_HEIGHT);
                CHECK(bodies.GetLinearVelocity(sphere).GetY() < -1.0f);
            }
        }

        CHECK(bodies.GetPosition(sphere).GetY() == Catch::Approx(RADIUS).margin(0.025));
        CHECK(bodies.GetLinearVelocity(sphere).Length() < 0.05f);

        bodies.RemoveBody(sphere);
        bodies.DestroyBody(sphere);
        bodies.RemoveBody(floor);
        bodies.DestroyBody(floor);
    }
    CHECK(JPH::Factory::sInstance == nullptr);
}
