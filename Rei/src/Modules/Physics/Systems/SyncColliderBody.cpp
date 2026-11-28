#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Engine.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_behaviours/physics/Collider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    PhysicsMaterialProperties SyncCollidersSystem::ReadMaterialProperties(const Collider& collider)
    {
        PhysicsMaterialProperties material;
        const auto* asset = collider.GetMaterial().Get();
        if (asset == nullptr) return material;

        const auto friction = asset->GetFriction();
        const auto bounciness = asset->GetBounciness();
        if (std::isfinite(friction)) material.Friction = (std::max)(0.0f, friction);
        if (std::isfinite(bounciness)) material.Bounciness = std::clamp(bounciness, 0.0f, 1.0f);
        return material;
    }

    void SyncCollidersSystem::Synchronize(PhysicsService& physics, const ecs::Entity entity, const Collider& collider, Body& body, bool changed)
    {
        if (!collider.IsEnabled())
        {
            RemoveBody(physics, body);
            return;
        }

        auto motion = BodyMotion::Static;
        std::optional<f32> mass;
        BodyMotionProperties motionProperties;
        if (HAS(entity, PhysicsBody))
        {
            const auto& settings = GET(entity, PhysicsBody);
            if (settings.IsEnabled())
            {
                motion = settings.GetMotion();
                if (motion == BodyMotion::Dynamic)
                {
                    mass = settings.GetMass();
                    motionProperties = settings.GetMotionProperties();
                }
            }
        }
        const bool replaceBody = body.Motion != motion || body.ColliderId != collider.GetBehaviourId();
        const bool isTrigger = collider.IsTrigger();
        const auto layer = physics.ResolveCollisionLayer(collider.GetLayer());
        if (!replaceBody && body.Handle != BodyHandle{} && body.Layer != layer && physics.SetBodyLayer(body.Handle, layer))
            body.Layer = layer;
        if (!replaceBody && body.Handle != BodyHandle{} && body.IsTrigger != isTrigger &&
            physics.SetBodyTrigger(body.Handle, isTrigger))
        {
            body.IsTrigger = isTrigger;
        }
        const auto& transform = GET(entity, Transform);
        auto triggerRoot = ecs::NULL_ENTITY;
        BodyHandle triggerParent;
        if (isTrigger && !HAS(entity, PhysicsBody) && IS_ALIVE(transform.GetParent()))
        {
            triggerRoot = FindCompoundRoot(transform.GetParent(), changed);
            const auto parent = _bodies.find(triggerRoot);
            if (parent != _bodies.end() && !parent->second.IsTrigger) triggerParent = parent->second.Handle;
        }

        changed = changed || replaceBody || HAS(entity, ColliderChangedTag) || body.TriggerParent != triggerParent;
        auto root = ecs::NULL_ENTITY;
        const auto hierarchyMotion = triggerParent != BodyHandle{} ? BodyMotion::Dynamic : motion;
        if (!ReadHierarchy(entity, hierarchyMotion, root, body.Depth, changed))
        {
            RemoveBody(physics, body);
            body.Root = ecs::NULL_ENTITY;
            return;
        }

        const auto material = ReadMaterialProperties(collider);
        if (!replaceBody && body.Handle != BodyHandle{} && body.Material != material && physics.SetBodyMaterial(body.Handle, material))
        {
            body.Material = material;
        }
        if (!replaceBody && body.Handle != BodyHandle{} && mass && body.Mass != mass && physics.SetBodyMass(body.Handle, *mass))
        {
            body.Mass = mass;
        }
        if (!replaceBody) SynchronizeMotionProperties(physics, body, motionProperties);
        if (!changed && body.Root == root) return;

        const auto shape = std::visit([](const auto& primitive) -> BodyShape { return primitive; },
            collider.GetBodyShape(transform.GetWorldScale()));
        const BodyTransform pose{.Position = transform.GetWorldPosition(), .Rotation = transform.GetWorldRotation()};
        const auto updateAttachment = [&]
        {
            if (triggerParent == BodyHandle{})
            {
                if (body.IsTrigger && body.TriggerParent != BodyHandle{}) physics.SetTriggerAttachment(body.Handle, {});
                body.TriggerParent = {};
                return true;
            }

            const auto& parent = GET(triggerRoot, Transform);
            const auto inverseRotation = glm::conjugate(parent.GetWorldRotation());
            const BodyTransform localPose{
                (pose.Position - parent.GetWorldPosition()).Rotate(inverseRotation),
                glm::normalize(inverseRotation * pose.Rotation)
            };
            if (!physics.SetTriggerAttachment(body.Handle, triggerParent, localPose)) return false;
            body.TriggerParent = triggerParent;
            return true;
        };
        body.Root = root;
        if (!replaceBody && body.Handle != BodyHandle{} &&
            (body.Shape == shape || physics.SetBodyShape(body.Handle, shape)))
        {
            const bool driveKinematic = motion == BodyMotion::Kinematic && GetEngine().IsPlaymode();
            const bool attached = triggerParent != BodyHandle{};
            const bool updated = updateAttachment() && (attached || (driveKinematic
                ? physics.SetKinematicTarget(body.Handle, pose) : physics.SetBodyTransform(body.Handle, pose)));
            if (updated)
            {
                body.Shape = shape;
                return;
            }
        }

        RemoveBody(physics, body);
        body.Handle = physics.AddBody(pose, shape, motion, material, layer, mass, isTrigger);
        body.ColliderId = collider.GetBehaviourId();
        body.IsTrigger = isTrigger;
        if (body.Handle != BodyHandle{})
        {
            physics.GetSyncContext().RegisterCollider(body.Handle, entity, body.ColliderId);
            updateAttachment();
        }
        body.Layer = layer;
        body.Motion = motion;
        SynchronizeMotionProperties(physics, body, motionProperties);
        body.Mass = mass;
        body.Shape = shape;
        body.Material = material;
    }

    bool SyncCollidersSystem::ReadHierarchy(const ecs::Entity entity, const BodyMotion motion, ecs::Entity& root, size_t& depth, bool& changed) const
    {
        auto remaining = _ecs->GetAllEntities().size();
        depth = 0;
        for (auto ancestor = entity; IS_ALIVE(ancestor); ancestor = GET(ancestor, Transform).GetParent())
        {
            if (remaining-- == 0 || !HAS(ancestor, Transform)) return false;
            root = ancestor;
            ++depth;
            if (!changed && HAS(ancestor, TransformChangedTag))
                changed = motion != BodyMotion::Dynamic || !GET(ancestor, TransformChangedTag).FromPhysics;
        }
        return true;
    }

    void SyncCollidersSystem::RemoveBody(PhysicsService& physics, Body& body)
    {
        if (body.Handle == BodyHandle{}) return;
        physics.RemoveBody(body.Handle);
        body.Handle = {};
        body.TriggerParent = {};
        body.MotionProperties = {};
    }

    void SyncCollidersSystem::SynchronizeMotionProperties(PhysicsService& physics, Body& body, const BodyMotionProperties& properties)
    {
        if (body.Motion != BodyMotion::Dynamic || body.Handle == BodyHandle{} || body.MotionProperties == properties) return;
        if (physics.SetBodyMotionProperties(body.Handle, properties)) body.MotionProperties = properties;
    }
}
