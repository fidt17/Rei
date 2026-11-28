#include "pch.h"
#include "support/GeometryTestSupport.h"
#include "Modules/Input/Pointer/Colliders/PointerSphereCollider.h"
#include <array>
#include <cmath>

using namespace rei::math;
using namespace rei::tests;

TEST_CASE("PHY-04 Characterization PointerSphereCollider radius is currently independent of model scale", "[native][physics][coverage][coverage-remaining][characterization][isolated]")
{
    Isolated([]
    {
        rei::physics::PointerSphereCollider collider;
        collider.SetRadius(2);
        for (const auto modelScale : std::array<Vector3, 3>{{{3, 3, 3}, {-3, -3, -3}, {3, 2, 0.5f}}})
        {
            const auto model = GetTransformationMatrix({10, 20, 30}, glm::quat(1, 0, 0, 0), modelScale);
            Vector3 point;
            REQUIRE(collider.Intersect(Ray({10, 20, 0}, {0, 0, 1}), model, point));
            CheckVector(point, {10, 20, 28});
            CHECK(collider.GetRadius() == 2);
        }
    });
}

TEST_CASE("PHY-04 Proposed local PointerSphereCollider radius follows absolute uniform model scale", "[native][physics][coverage][coverage-remaining][proposed-contract][isolated]")
{
    Isolated([]
    {
        // Alternative product policy to characterization above, not a claim
        // about a documented existing contract. Decide radius local/world
        // semantics before treating this red test as an approved bug fix.
        rei::physics::PointerSphereCollider collider;
        collider.SetRadius(2);
        for (const f32 scale : {0.5f, 3.0f, -3.0f})
        {
            CAPTURE(scale);
            const auto model = GetTransformationMatrix({10, 20, 30}, glm::quat(1, 0, 0, 0), {scale, scale, scale});
            Vector3 point;
            REQUIRE(collider.Intersect(Ray({10, 20, 0}, {0, 0, 1}), model, point));
            CheckVector(point, {10, 20, 30 - 2 * std::abs(scale)});
            CHECK(collider.GetRadius() == 2); // Local serialized value stays fixed.
        }
    });
}
