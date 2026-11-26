#include "pch.h"
#include "JoltPhysicsBackend.h"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <vector>

#include "JoltConversions.h"
#include "JoltRegistration.h"
#include "../IPhysicsBackend.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

namespace rei::physics::internal
{
    namespace
    {
        class JoltPhysicsBackend final : public IPhysicsBackend
        {
            struct Body
            {
                JPH::BodyID Id;
                std::optional<f32> Mass;
            };

            struct ScheduledForce
            {
                JPH::BodyID Body;
                JPH::Vec3 Force;
                f64 RemainingSeconds;
                std::optional<JPH::RVec3> LocalPoint;
            };

            struct ScheduledTorque
            {
                JPH::BodyID Body;
                JPH::Vec3 Torque;
                f64 RemainingSeconds;
            };

            static constexpr u32 BROAD_PHASE_LAYER_COUNT = 1;
            static constexpr u32 TEMP_STORAGE_BYTES = 1024 * 1024;

        public:
            explicit JoltPhysicsBackend(const PhysicsSettings& settings) :
                _objectLayerCount(settings.ObjectLayerCount),
                _broadPhaseLayers(_objectLayerCount, BROAD_PHASE_LAYER_COUNT)
            {
                // The table maps every object layer to broad-phase layer 0 by default.
                _world.Init(settings.MaxBodies, 0, settings.MaxBodies, settings.MaxBodies,
                    _broadPhaseLayers, _broadPhaseFilter, _layerPairs);
            }

            BodyOperationStatus AddBox(const BodyHandle body, const BodyTransform& transform, const math::Vector3& halfExtents,
                const math::Vector3& center, const BodyMotion motion, const u8 layer, const PhysicsMaterialProperties& material,
                const std::optional<f32> mass) override
            {
                if (body.BodyId == 0) return BodyOperationStatus::InvalidHandle;
                if (layer >= _objectLayerCount) return BodyOperationStatus::InvalidLayer;
                const auto [entry, inserted] = _bodies.try_emplace(body.BodyId);
                if (!inserted) return BodyOperationStatus::InvalidHandle;

                const auto shape = CreateBoxShape(halfExtents, JPH::Vec3(center.x, center.y, center.z));
                if (shape.HasError())
                {
                    _bodies.erase(entry);
                    return BodyOperationStatus::BackendFailure;
                }

                const bool dynamic = motion == BodyMotion::Dynamic;
                JPH::BodyCreationSettings settings(shape.Get().GetPtr(), ToJoltPosition(transform.Position),
                    ToJoltRotation(transform.Rotation), dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static, layer);
                settings.mUserData = body.BodyId;
                settings.mFriction = material.Friction;
                settings.mRestitution = material.Bounciness;
                if (dynamic && mass)
                {
                    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                    settings.mMassPropertiesOverride.mMass = *mass;
                }
                const auto activation = dynamic ? JPH::EActivation::Activate : JPH::EActivation::DontActivate;
                const auto id = _world.GetBodyInterface().CreateAndAddBody(settings, activation);
                if (id.IsInvalid())
                {
                    _bodies.erase(entry);
                    return BodyOperationStatus::CapacityExceeded;
                }
                entry->second = {id, dynamic ? mass : std::nullopt};
                return BodyOperationStatus::Success;
            }

            std::optional<BodyTransform> GetBodyTransform(const BodyHandle body) const override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return std::nullopt;

                JPH::RVec3 position;
                JPH::Quat rotation;
                _world.GetBodyInterface().GetPositionAndRotation(entry->second.Id, position, rotation);
                return BodyTransform{FromJoltPosition(position), FromJoltRotation(rotation)};
            }

            std::optional<BodyVelocity> GetBodyVelocity(const BodyHandle body) const override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return std::nullopt;

                const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), entry->second.Id);
                if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return std::nullopt;

                const auto& native = lock.GetBody();
                return BodyVelocity{FromJoltVector(native.GetLinearVelocity()), FromJoltVector(native.GetAngularVelocity())};
            }

            BodyOperationStatus SetBodyVelocity(const BodyHandle body, const BodyVelocity& velocity) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                const auto id = entry->second.Id;
                if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

                bodies.SetLinearAndAngularVelocity(id, ToJoltVector(velocity.Linear), ToJoltVector(velocity.Angular));
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBodyTransform(const BodyHandle body, const BodyTransform& transform) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                _world.GetBodyInterface().SetPositionAndRotation(entry->second.Id, ToJoltPosition(transform.Position),
                    ToJoltRotation(transform.Rotation), JPH::EActivation::Activate);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents,
                const std::optional<math::Vector3>& center) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                auto& native = entry->second;
                // These boxes are symmetric, so their local center of mass is the shape offset.
                const auto offset = center ? JPH::Vec3(center->x, center->y, center->z) : bodies.GetShape(native.Id)->GetCenterOfMass();
                const auto shape = CreateBoxShape(halfExtents, offset);
                if (shape.HasError()) return BodyOperationStatus::BackendFailure;
                bodies.SetShape(native.Id, shape.Get().GetPtr(), true, JPH::EActivation::Activate);
                if (native.Mass) return ApplyMass(native, *native.Mass);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBodyMaterial(const BodyHandle body, const PhysicsMaterialProperties& material) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), entry->second.Id);
                if (!lock.Succeeded()) return BodyOperationStatus::BackendFailure;

                auto& nativeBody = lock.GetBody();
                nativeBody.SetFriction(material.Friction);
                nativeBody.SetRestitution(material.Bounciness);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBodyMass(const BodyHandle body, const f32 mass) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                return ApplyMass(entry->second, mass);
            }

            BodyOperationStatus ApplyImpulse(const BodyHandle body, const math::Vector3& impulse,
                const std::optional<math::Vector3>& worldPoint) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                const auto id = entry->second.Id;
                if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

                const auto nativeImpulse = ToJoltVector(impulse);
                if (worldPoint) bodies.AddImpulse(id, nativeImpulse, ToJoltPosition(*worldPoint));
                else bodies.AddImpulse(id, nativeImpulse);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus ApplyAngularImpulse(const BodyHandle body, const math::Vector3& impulse) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                const auto id = entry->second.Id;
                if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

                bodies.AddAngularImpulse(id, ToJoltVector(impulse));
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus ApplyForce(const BodyHandle body, const math::Vector3& force, const f32 durationSeconds,
                const std::optional<math::Vector3>& worldPoint) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                const auto id = entry->second.Id;
                const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), id);
                if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

                std::optional<JPH::RVec3> localPoint;
                if (worldPoint)
                {
                    const auto inverse = lock.GetBody().GetWorldTransform().InversedRotationTranslation();
                    localPoint = inverse * ToJoltPosition(*worldPoint);
                }
                _forces.push_back({id, ToJoltVector(force), durationSeconds, localPoint});
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus ApplyTorque(const BodyHandle body, const math::Vector3& torque, const f32 durationSeconds) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                const auto id = entry->second.Id;
                if (_world.GetBodyInterface().GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

                _torques.push_back({id, ToJoltVector(torque), durationSeconds});
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus ResetBodyMotion(const BodyHandle body) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), entry->second.Id);
                if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

                lock.GetBody().GetMotionProperties()->ResetMotion();
                RemoveScheduledLoads(entry->second.Id);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus RemoveBody(const BodyHandle body) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                RemoveScheduledLoads(entry->second.Id);
                bodies.RemoveBody(entry->second.Id);
                bodies.DestroyBody(entry->second.Id);
                _bodies.erase(entry);
                return BodyOperationStatus::Success;
            }

            bool Step(const f32 deltaSeconds) override
            {
                auto& bodies = _world.GetBodyInterface();
                for (auto& force : _forces)
                {
                    const auto value = force.Force * ConsumeStepFraction(force.RemainingSeconds, deltaSeconds);
                    if (force.LocalPoint)
                    {
                        const auto point = bodies.GetWorldTransform(force.Body) * *force.LocalPoint;
                        bodies.AddForce(force.Body, value, point, JPH::EActivation::Activate);
                    }
                    else bodies.AddForce(force.Body, value, JPH::EActivation::Activate);
                }
                std::erase_if(_forces, [](const ScheduledForce& force) { return force.RemainingSeconds <= 0.0; });

                for (auto& torque : _torques)
                {
                    const auto value = torque.Torque * ConsumeStepFraction(torque.RemainingSeconds, deltaSeconds);
                    bodies.AddTorque(torque.Body, value, JPH::EActivation::Activate);
                }
                std::erase_if(_torques, [](const ScheduledTorque& torque) { return torque.RemainingSeconds <= 0.0; });

                const auto result = _world.Update(deltaSeconds, 1, &_tempStorage, &_jobs);
                if (result == JPH::EPhysicsUpdateError::None) return true;
                LOG_ERROR("Jolt physics step failed ({})", static_cast<u32>(result))
                return false;
            }

            std::optional<RaycastHit> Raycast(const math::Ray& ray, const f32 maxDistance) const override
            {
                const auto joltRay = ToJoltRay(ray, maxDistance);
                JPH::RayCastResult hit;
                if (!_world.GetNarrowPhaseQuery().CastRay(joltRay, hit)) return std::nullopt;

                const BodyHandle body{_world.GetBodyInterface().GetUserData(hit.mBodyID)};
                if (body.BodyId == 0) return std::nullopt;

                return RaycastHit{
                    .Body = body,
                    .Position = FromJoltPosition(joltRay.GetPointOnRay(hit.mFraction)),
                    .Distance = hit.mFraction * maxDistance
                };
            }

        private:
            static f32 ConsumeStepFraction(f64& remainingSeconds, const f32 deltaSeconds)
            {
                const auto activeSeconds = (std::min)(remainingSeconds, static_cast<f64>(deltaSeconds));
                remainingSeconds -= activeSeconds;
                return static_cast<f32>(activeSeconds / deltaSeconds);
            }

            void RemoveScheduledLoads(const JPH::BodyID id)
            {
                std::erase_if(_forces, [id](const ScheduledForce& force) { return force.Body == id; });
                std::erase_if(_torques, [id](const ScheduledTorque& torque) { return torque.Body == id; });
            }

            BodyOperationStatus ApplyMass(Body& body, const f32 mass)
            {
                const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), body.Id);
                if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

                lock.GetBody().GetMotionProperties()->ScaleToMass(mass);
                body.Mass = mass;
                return BodyOperationStatus::Success;
            }

            static JPH::ShapeSettings::ShapeResult CreateBoxShape(const math::Vector3& halfExtents, JPH::Vec3Arg center)
            {
                const JPH::BoxShapeSettings settings(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z), 0.0f);
                auto box = settings.Create();
                if (box.HasError() || center == JPH::Vec3::sZero()) return box;
                return JPH::RotatedTranslatedShapeSettings(center, JPH::Quat::sIdentity(), box.Get().GetPtr()).Create();
            }

            const u32 _objectLayerCount;
            JPH::BroadPhaseLayerInterfaceTable _broadPhaseLayers;
            JPH::ObjectLayerPairFilter _layerPairs;
            JPH::ObjectVsBroadPhaseLayerFilter _broadPhaseFilter;
            JPH::TempAllocatorImplWithMallocFallback _tempStorage{TEMP_STORAGE_BYTES};
            JPH::JobSystemSingleThreaded _jobs{JPH::cMaxPhysicsJobs};
            JPH::PhysicsSystem _world;
            std::unordered_map<u64, Body> _bodies;
            std::vector<ScheduledForce> _forces;
            std::vector<ScheduledTorque> _torques;
        };
    }

    std::unique_ptr<IPhysicsBackend> CreateJoltPhysicsBackend(const PhysicsSettings& settings)
    {
        REI_THROW_IF(settings.MaxBodies == 0 || settings.MaxBodies > JPH::PhysicsSystem::cMaxBodiesLimit,
            "MaxBodies is outside the supported Jolt range")
        REI_THROW_IF(settings.ObjectLayerCount == 0 || settings.ObjectLayerCount > std::numeric_limits<u8>::max() + 1u,
            "ObjectLayerCount is outside the range supported by body layers")

        InitializeJolt();
        return std::make_unique<JoltPhysicsBackend>(settings);
    }
}
