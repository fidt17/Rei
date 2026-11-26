#include "Startup/AppEntryPoint.h"
#include "rei_behaviours/physics/BoxCollider.h"

#include <fstream>

class TestApplication final : public rei::App
{
public:
    void OnStart() override
    {
        rei::GetInternalWorld()->AddSystem([this]
        {
            ECS_WORLD(rei::GetInternalWorld());
            nlohmann::json materials = nlohmann::json::object();
            for (const auto id : {1, 2})
            {
                const auto entity = rei::GetEntityManager().GetBySceneId(id);
                if (IS_DEAD(entity) || !HAS(entity, rei::physics::BoxCollider)) continue;
                const auto& material = GET(entity, rei::physics::BoxCollider).GetMaterial();
                if (!material.IsLoaded()) continue;
                materials[std::to_string(id)] = {{"id", material.Id}, {"friction", material->GetFriction()}, {"bounciness", material->GetBounciness()}};
            }
            if (_last == materials) return;
            std::ofstream file(R"(__STATE__)");
            file << materials.dump();
            _last = std::move(materials);
        });
    }

private:
    nlohmann::json _last;
};

std::shared_ptr<rei::App> CreateApp() { return std::make_shared<TestApplication>(); }
