#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Modules/Physics/PhysicsSimulation.h"
#include <glm/gtc/constants.hpp>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;
using rei::physics::internal::SimulationOverlapHit;

namespace
{
    constexpr glm::quat UPRIGHT{1, 0, 0, 0};
    using ColliderHit = std::pair<ecs::Entity, u64>;

    void CheckHits(const std::vector<SimulationOverlapHit>& hits, const std::vector<ColliderHit>& expected)
    {
        std::vector<ColliderHit> colliders;
        for (const auto& hit : hits) colliders.emplace_back(hit.Entity, hit.Body.BodyId);
        CHECK_THAT(colliders, Catch::Matchers::UnorderedEquals(expected));
    }
}

TEST_CASE("Overlap queries report each overlapping compound child once", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics;
    const BoxShape box{{0.20f, 0.20f, 0.20f}, {}};
    const auto compound = physics.AddBody({}, CompoundShape{{{box, {-1.2f, 0, 0}, UPRIGHT, 1},
        {box, {1.2f, 0, 0}, UPRIGHT, 2}}}, BodyMotion::Static);
    const auto single = physics.AddBody({}, box, BodyMotion::Static);
    const auto ignored = physics.AddBody({.Position = {0.6f, 0, 0}}, CompoundShape{{{box, {}, UPRIGHT, 1}}},
        BodyMotion::Static, {}, 2);
    REQUIRE(compound != BodyHandle{});
    REQUIRE(single != BodyHandle{});
    REQUIRE(ignored != BodyHandle{});

    const ecs::Entity root{20, 1}, left{21, 1}, right{22, 1}, standalone{23, 1}, otherRoot{24, 1}, otherChild{25, 1};
    auto& context = physics.GetSyncContext();
    context.RegisterCompound(compound, root, {{1, {left}}, {2, {right}}});
    context.RegisterCollider(single, standalone, 7312);
    context.RegisterCompound(ignored, otherRoot, {{1, {otherChild}}});

    const std::vector<ColliderHit> defaults{{left, compound.BodyId}, {right, compound.BodyId}, {standalone, single.BodyId}};
    auto all = defaults;
    all.emplace_back(otherChild, ignored.BodyId);
    const auto sideways = glm::angleAxis(-glm::half_pi<f32>(), glm::vec3(0, 0, 1));
    CheckHits(physics.OverlapSphere({}, 1.6f), all);
    CheckHits(physics.OverlapCapsule({}, 0.3f, 3.3f, sideways), all);
    CheckHits(physics.OverlapBox({}, {1.6f, 0.3f, 0.3f}, UPRIGHT), all);

    CheckHits(physics.OverlapSphere({}, 1.6f, {"Default"}), defaults);
    CheckHits(physics.OverlapCapsule({}, 0.3f, 3.3f, sideways, {"Default"}), defaults);
    CheckHits(physics.OverlapBox({}, {1.6f, 0.3f, 0.3f}, UPRIGHT, {"Default"}), defaults);
    CheckHits(physics.OverlapBox({}, {1.6f, 0.3f, 0.3f}, UPRIGHT, {"Ignore Raycast"}), {{otherChild, ignored.BodyId}});

    CheckHits(physics.OverlapSphere({-1.2f, 0, 0}, 0.25f), {{left, compound.BodyId}});
    CheckHits(physics.OverlapCapsule({1.2f, 0, 0}, 0.25f, 0.75f, UPRIGHT), {{right, compound.BodyId}});
    CHECK(physics.OverlapBox({-0.6f, 0, 0}, {0.15f, 0.15f, 0.15f}, UPRIGHT).empty());

    REQUIRE(physics.RemoveBody(compound));
    CheckHits(physics.OverlapSphere({}, 1.6f, {"Default"}), {{standalone, single.BodyId}});
}
