#include "pch.h"
#include "JoltPhysicsBackend.h"

#include <algorithm>
#include <limits>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "JoltConversions.h"
#include "JoltCollisionListener.h"
#include "JoltRegistration.h"
#include "../IPhysicsBackend.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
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
                _world.SetContactListener(&_collisionListener);
            }

            BodyOperationStatus AddBody(const BodyHandle body, const BodyTransform& transform, const BodyShape& geometry,
                const BodyMotion motion, const u8 layer, const PhysicsMaterialProperties& material,
                const std::optional<f32> mass, const bool isTrigger) override
            {
                if (body.BodyId == 0) return BodyOperationStatus::InvalidHandle;
                if (layer >= _objectLayerCount) return BodyOperationStatus::InvalidLayer;
                const auto [entry, inserted] = _bodies.try_emplace(body.BodyId);
                if (!inserted) return BodyOperationStatus::InvalidHandle;

                const auto shape = CreateShape(geometry);
                if (shape.HasError())
                {
                    _bodies.erase(entry);
                    return BodyOperationStatus::BackendFailure;
                }

                const bool dynamic = motion == BodyMotion::Dynamic;
                JPH::BodyCreationSettings settings(shape.Get().GetPtr(), ToJoltPosition(transform.Position),
                    ToJoltRotation(transform.Rotation), dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static, layer);
                settings.mUserData = body.BodyId;
                settings.mIsSensor = isTrigger;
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
                if (isTrigger) _triggers.emplace(body.BodyId, id);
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

            BodyOperationStatus SetBodyTrigger(const BodyHandle body, const bool isTrigger) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                auto& bodies = _world.GetBodyInterface();
                const auto id = entry->second.Id;
                bodies.SetIsSensor(id, isTrigger);
                bodies.InvalidateContactCache(id);
                if (isTrigger) _triggers.emplace(body.BodyId, id);
                else _triggers.erase(body.BodyId);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBodyTransform(const BodyHandle body, const BodyTransform& transform) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                _world.GetBodyInterface().SetPositionAndRotation(entry->second.Id, ToJoltPosition(transform.Position),
                    ToJoltRotation(transform.Rotation), JPH::EActivation::Activate);
                _movedBodies.insert(body.BodyId);
                return BodyOperationStatus::Success;
            }

            BodyOperationStatus SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents,
                const std::optional<math::Vector3>& center) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

                const auto offset = center.value_or(FromJoltVector(
                    _world.GetBodyInterface().GetShape(entry->second.Id)->GetCenterOfMass()));
                return ReplaceShape(body, entry->second, BoxShape{halfExtents, offset});
            }

            BodyOperationStatus SetBodyShape(const BodyHandle body, const BodyShape& geometry) override
            {
                const auto entry = _bodies.find(body.BodyId);
                if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;
                return ReplaceShape(body, entry->second, geometry);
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
                _triggers.erase(body.BodyId);
                _movedBodies.erase(body.BodyId);
                RemovePairs(_triggerPairs, body, ColliderEventKind::Trigger);
                RemovePairs(_collisionPairs, body, ColliderEventKind::Collision);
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
                auto collisions = _collisionListener.TakePairs();
                if (result == JPH::EPhysicsUpdateError::None)
                {
                    RetainSleepingCollisions(collisions);
                    UpdatePairs(_collisionPairs, collisions, ColliderEventKind::Collision);
                    _movedBodies.clear();
                    if (!_triggers.empty() || !_triggerPairs.empty()) CollectTriggerEvents();
                    return true;
                }
                LOG_ERROR("Jolt physics step failed ({})", static_cast<u32>(result))
                return false;
            }

            std::vector<ColliderEvent> DrainColliderEvents() override
            {
                return std::exchange(_colliderEvents, {});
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
            void RemovePairs(std::set<ColliderPair>& pairs, const BodyHandle body, const ColliderEventKind kind)
            {
                std::erase_if(pairs, [&](const ColliderPair& pair)
                {
                    if (pair.first != body.BodyId && pair.second != body.BodyId) return false;
                    _colliderEvents.push_back({{pair.first}, {pair.second}, false, kind});
                    return true;
                });
            }

            void UpdatePairs(std::set<ColliderPair>& previous, std::set<ColliderPair>& current, const ColliderEventKind kind)
            {
                for (const auto& [first, second] : previous)
                {
                    if (!current.contains({first, second})) _colliderEvents.push_back({{first}, {second}, false, kind});
                }
                for (const auto& [first, second] : current)
                {
                    if (!previous.contains({first, second})) _colliderEvents.push_back({{first}, {second}, true, kind});
                }
                previous.swap(current);
            }

            void CollectOverlaps(const JPH::BodyID id, JPH::CollideShapeCollector& hits, const f32 separation = 0.0f) const
            {
                const auto& bodies = _world.GetBodyInterface();
                const auto layer = bodies.GetObjectLayer(id);
                JPH::CollideShapeSettings settings;
                settings.mMaxSeparationDistance = separation;
                _world.GetNarrowPhaseQuery().CollideShape(bodies.GetShape(id).GetPtr(), JPH::Vec3::sReplicate(1.0f),
                    bodies.GetCenterOfMassTransform(id), settings, JPH::RVec3::sZero(), hits,
                    _world.GetDefaultBroadPhaseLayerFilter(layer), _world.GetDefaultLayerFilter(layer),
                    JPH::IgnoreSingleBodyFilter(id));
            }

            void RetainSleepingCollisions(std::set<ColliderPair>& current) const
            {
                const auto& bodies = _world.GetBodyInterface();
                for (const auto& [first, second] : _collisionPairs)
                {
                    if (current.contains({first, second}) || _triggers.contains(first) || _triggers.contains(second)) continue;
                    const auto a = _bodies.at(first).Id;
                    const auto b = _bodies.at(second).Id;
                    if (bodies.IsActive(a) || bodies.IsActive(b)) continue;

                    // Sleeping bodies stop reporting contacts. Check geometry only if a pose or shape was edited.
                    if (_movedBodies.contains(first) || _movedBodies.contains(second))
                    {
                        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
                        CollectOverlaps(a, hits, _world.GetPhysicsSettings().mSpeculativeContactDistance);
                        if (!std::ranges::any_of(hits.mHits, [b](const auto& hit) { return hit.mBodyID2 == b; })) continue;
                    }
                    current.emplace(first, second);
                }
            }

            void CollectTriggerEvents()
            {
                auto& bodies = _world.GetBodyInterface();
                std::set<ColliderPair> current;
                for (const auto& [handle, id] : _triggers)
                {
                    const bool dynamic = bodies.GetMotionType(id) == JPH::EMotionType::Dynamic;
                    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
                    // A shape overlap also sees sleeping bodies, unlike contact callbacks.
                    CollectOverlaps(id, hits);
                    for (const auto& hit : hits.mHits)
                    {
                        if (!dynamic && bodies.GetMotionType(hit.mBodyID2) != JPH::EMotionType::Dynamic) continue;
                        const auto other = bodies.GetUserData(hit.mBodyID2);
                        if (other != 0) current.emplace((std::min)(handle, other), (std::max)(handle, other));
                    }
                }
                UpdatePairs(_triggerPairs, current, ColliderEventKind::Trigger);
            }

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

            BodyOperationStatus ReplaceShape(const BodyHandle body, Body& native, const BodyShape& geometry)
            {
                const auto shape = CreateShape(geometry);
                if (shape.HasError()) return BodyOperationStatus::BackendFailure;
                _world.GetBodyInterface().SetShape(native.Id, shape.Get().GetPtr(), true, JPH::EActivation::Activate);
                _movedBodies.insert(body.BodyId);
                if (native.Mass) return ApplyMass(native, *native.Mass);
                return BodyOperationStatus::Success;
            }

            static JPH::ShapeSettings::ShapeResult CreateShape(const BodyShape& geometry)
            {
                return std::visit([](const auto& shape)
                {
                    auto result = CreateCenteredShape(shape);
                    const auto center = ToJoltVector(shape.Center);
                    if (result.HasError() || center == JPH::Vec3::sZero()) return result;
                    return JPH::RotatedTranslatedShapeSettings(center, JPH::Quat::sIdentity(), result.Get().GetPtr()).Create();
                }, geometry);
            }

            static JPH::ShapeSettings::ShapeResult CreateCenteredShape(const BoxShape& shape)
            {
                return JPH::BoxShapeSettings(ToJoltVector(shape.HalfExtents), 0.0f).Create();
            }

            static JPH::ShapeSettings::ShapeResult CreateCenteredShape(const SphereShape& shape)
            {
                return JPH::SphereShapeSettings(shape.Radius).Create();
            }

            const u32 _objectLayerCount;
            JPH::BroadPhaseLayerInterfaceTable _broadPhaseLayers;
            JPH::ObjectLayerPairFilter _layerPairs;
            JPH::ObjectVsBroadPhaseLayerFilter _broadPhaseFilter;
            JPH::TempAllocatorImplWithMallocFallback _tempStorage{TEMP_STORAGE_BYTES};
            JPH::JobSystemSingleThreaded _jobs{JPH::cMaxPhysicsJobs};
            JoltCollisionListener _collisionListener;
            JPH::PhysicsSystem _world;
            std::unordered_map<u64, Body> _bodies;
            std::unordered_map<u64, JPH::BodyID> _triggers;
            std::set<ColliderPair> _triggerPairs;
            std::set<ColliderPair> _collisionPairs;
            std::unordered_set<u64> _movedBodies;
            std::vector<ColliderEvent> _colliderEvents;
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
