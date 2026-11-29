#include "Startup/AppEntryPoint.h"
#include "Rei.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/physics/SphereCollider.h"

#include <fstream>

class TestApplication final : public rei::App
{
public:
    void OnStart() override
    {
        rei::GetInternalWorld()->AddSystem([this]
        {
            ECS_WORLD(rei::GetInternalWorld());
            const auto entity = rei::GetEntityManager().GetBySceneId(2);
            if (IS_DEAD(entity) || !HAS(entity, rei::Transform)) return;

            const auto position = GET(entity, rei::Transform).GetWorldPosition();
            const auto hit = rei::GetPhysics().Raycast({position - rei::math::Vector3{0, 0, 4}, {0, 0, 1}}, 8);
            nlohmann::json state{
                {"x", position.x},
                {"distance", hit && hit->Entity == entity ? hit->Distance : -1.0f},
                {"hasBox", HAS(entity, rei::physics::BoxCollider)},
                {"hasBody", HAS(entity, rei::physics::PhysicsBody)},
                {"hasSphere", HAS(entity, rei::physics::SphereCollider)},
                {"probeVersion", __VERSION__}
            };

            if (state["hasBox"].get<bool>())
                state["boxDepth"] = GET(entity, rei::physics::BoxCollider).GetSize().z;
            if (state["hasBody"].get<bool>())
            {
                const auto& body = GET(entity, rei::physics::PhysicsBody);
                state["mass"] = body.GetMass();
                state["dynamic"] = body.GetVelocity().has_value();
            }
            if (state == _last) return;
            std::ofstream file(R"(__STATE__)");
            if (!file) return;
            file << state.dump();
            if (file) _last = std::move(state);
        });
    }

private:
    nlohmann::json _last;
};

std::shared_ptr<rei::App> CreateApp() { return std::make_shared<TestApplication>(); }
