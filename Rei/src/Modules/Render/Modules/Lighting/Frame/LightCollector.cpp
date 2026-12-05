#include "pch.h"
#include "LightCollector.h"

#include "Ecs/Ecs.h"
#include "LightSnapshot.h"
#include "Modules/Render/Modules/Lighting/LightUtility.h"
#include "Modules/Components/ActiveTag.h"
#include "rei_behaviours/render/camera/Camera.h"
#include "rei_behaviours/render/light/AmbientLight.h"
#include "rei_behaviours/render/light/DirectionalLight.h"
#include "rei_behaviours/render/light/PointLight.h"
#include "rei_behaviours/render/light/SpotLight.h"

namespace rei::render
{
    namespace
    {
        template <typename TLight, typename TVisitor>
        void VisitEnabledLights(TVisitor visit)
        {
            ECS_WORLD(GetInternalWorld());
            const auto lights = FILTER(TLight, ActiveTag);
            FOR(entity, lights)
            {
                const auto light = GET_REF(entity, TLight);
                if (light.Get().IsEnabled() && !visit(light)) break;
            }
        }

        LightSnapshot::LightingSettings ReadCameraSettings(const ecs::ComponentRef<Camera>& camera)
        {
            static const RendererSettings defaults;
            const auto* asset = camera.IsNull() ? nullptr : camera.Get().GetRendererSettings().Get();
            const auto& settings = asset ? *asset : defaults;
            return {settings.GetMaxPointLights(), settings.GetMaxSpotLights(), settings.GetDirectionalShadows(), settings.GetSpotShadows()};
        }

        LightSnapshot::AmbientLightData CollectAmbientLight()
        {
            LightSnapshot::AmbientLightData ambient;
            VisitEnabledLights<AmbientLight>([&](const auto& reference)
            {
                const auto& light = reference.Get();
                ambient = {light.GetColor().ToLinear(), light.GetStrength()};
                return false;
            });
            return ambient;
        }

        LightSnapshot::DirectionalLightData CollectDirectionalLight()
        {
            ecs::ComponentRef<DirectionalLight> first;
            VisitEnabledLights<DirectionalLight>([&](const auto& reference)
            {
                if (first.IsNull() || (reference.SceneEntityId > 0
                    && (first.SceneEntityId == 0 || reference.SceneEntityId < first.SceneEntityId)))
                {
                    first = reference;
                }
                return true;
            });
            if (first.IsNull()) return {};

            const auto& light = first.Get();
            const auto strength = light.GetStrength();
            return {light.GetWorldDirection(), light.GetColor().ToLinear(), strength, strength > 0 && light.GetCastShadows()};
        }

        template <typename TLight>
        LightSnapshot::PointLightData ReadLocalLight(const TLight& light)
        {
            return {light.GetEntity(), light.GetTransform().GetWorldPosition(), light.GetStrength(), light.GetRange(), light.GetColor().ToLinear()};
        }

        LightSnapshot::PointLightData ReadLight(const PointLight& light)
        {
            return ReadLocalLight(light);
        }

        LightSnapshot::SpotLightData ReadLight(const SpotLight& light)
        {
            const auto rotation = light_utility::WorldRotation(light.GetTransform());
            const auto outerAngle = light.GetOuterAngle();
            return {ReadLocalLight(light), rotation * glm::vec3(0, 0, 1), rotation * glm::vec3(0, 1, 0),
                light_utility::ConeCosine(light.GetInnerAngle()), light_utility::ConeCosine(outerAngle), outerAngle, light.GetCastShadows()};
        }

        bool SameSelectionGeometry(const LightSnapshot::PointLightData& left, const LightSnapshot::PointLightData& right)
        {
            return left.Entity == right.Entity && static_cast<glm::vec3>(left.Position) == static_cast<glm::vec3>(right.Position)
                && left.Range == right.Range;
        }

        bool SameSelectionGeometry(const LightSnapshot::SpotLightData& left, const LightSnapshot::SpotLightData& right)
        {
            return SameSelectionGeometry(static_cast<const LightSnapshot::PointLightData&>(left), right)
                && static_cast<glm::vec3>(left.Direction) == static_cast<glm::vec3>(right.Direction)
                && left.OuterCosine == right.OuterCosine;
        }

        template <typename TLight, typename TData>
        void CollectLocalLights(std::vector<TData>& lights, u64& selectionRevision)
        {
            bool changed = false;
            size_t index = 0;
            VisitEnabledLights<TLight>([&](const auto& reference)
            {
                const auto next = ReadLight(reference.Get());
                if (index < lights.size())
                {
                    changed |= !SameSelectionGeometry(lights[index], next);
                    lights[index] = next;
                }
                else
                {
                    changed = true;
                    lights.push_back(next);
                }
                ++index;
                return true;
            });

            changed |= lights.size() != index;
            lights.resize(index);
            if (changed) ++selectionRevision;
        }
    }

    void LightCollector::Collect(const ecs::ComponentRef<Camera>& camera, LightSnapshot& snapshot)
    {
        snapshot.Settings = ReadCameraSettings(camera);
        snapshot.Ambient = CollectAmbientLight();
        snapshot.Directional = CollectDirectionalLight();
        CollectLocalLights<PointLight>(snapshot.PointLights, snapshot.PointSelectionRevision);
        CollectLocalLights<SpotLight>(snapshot.SpotLights, snapshot.SpotSelectionRevision);
    }
}
