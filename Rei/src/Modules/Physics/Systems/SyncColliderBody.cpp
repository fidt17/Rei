#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Engine.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsSimulation.h"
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

    void SyncCollidersSystem::SynchronizeStandalone(internal::PhysicsSimulation& physics, const ecs::Entity entity,
        const Collider& collider, Body& body, bool changed)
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
        const auto attachment = isTrigger ? FindTriggerAttachment(entity, transform.GetParent(), changed) : TriggerAttachment{};

        changed = changed || replaceBody || HAS(entity, ColliderChangedTag) || body.TriggerParent != attachment.Parent;
        auto root = ecs::NULL_ENTITY;
        const auto hierarchyMotion = attachment.Parent != BodyHandle{} ? BodyMotion::Dynamic : motion;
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
        body.Root = root;
        if (!replaceBody && body.Handle != BodyHandle{} &&
            (body.Shape == shape || physics.SetBodyShape(body.Handle, shape)))
        {
            const bool updated = SynchronizeAttachment(physics, body, attachment, pose) &&
                (attachment.Parent != BodyHandle{} || ApplyBodyPose(physics, body, pose));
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
            SynchronizeAttachment(physics, body, attachment, pose);
        }
        body.Layer = layer;
        body.Motion = motion;
        SynchronizeMotionProperties(physics, body, motionProperties);
        body.Mass = mass;
        body.Shape = shape;
        body.Material = material;
    }

    SyncCollidersSystem::TriggerAttachment SyncCollidersSystem::FindTriggerAttachment(const ecs::Entity entity,
        const ecs::Entity parent, bool& changed) const
    {
        if (HAS(entity, PhysicsBody) || IS_DEAD(parent)) return {};

        const auto root = FindCompoundRoot(parent, changed);
        const auto entry = _bodies.find(root);
        if (entry == _bodies.end() || entry->second.IsTrigger) return {};
        return {root, entry->second.Handle};
    }

    bool SyncCollidersSystem::SynchronizeAttachment(internal::PhysicsSimulation& physics, Body& body,
        const TriggerAttachment& attachment, const BodyTransform& pose) const
    {
        if (attachment.Parent == BodyHandle{})
        {
            if (body.IsTrigger && body.TriggerParent != BodyHandle{}) physics.SetTriggerAttachment(body.Handle, {});
            body.TriggerParent = {};
            return true;
        }

        const auto& parent = GET(attachment.Root, Transform);
        const auto inverseRotation = glm::conjugate(parent.GetWorldRotation());
        const BodyTransform localPose{
            (pose.Position - parent.GetWorldPosition()).Rotate(inverseRotation),
            glm::normalize(inverseRotation * pose.Rotation)
        };
        if (!physics.SetTriggerAttachment(body.Handle, attachment.Parent, localPose)) return false;
        body.TriggerParent = attachment.Parent;
        return true;
    }

    bool SyncCollidersSystem::ApplyBodyPose(internal::PhysicsSimulation& physics, const Body& body, const BodyTransform& pose)
    {
        if (body.Motion == BodyMotion::Kinematic && GetEngine().IsPlaymode()) return physics.SetKinematicTarget(body.Handle, pose);
        return physics.SetBodyTransform(body.Handle, pose);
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

    void SyncCollidersSystem::RemoveBody(internal::PhysicsSimulation& physics, Body& body)
    {
        if (body.Handle == BodyHandle{}) return;
        physics.RemoveBody(body.Handle);
        body.Handle = {};
        body.TriggerParent = {};
        body.MotionProperties = {};
    }

    void SyncCollidersSystem::SynchronizeMotionProperties(internal::PhysicsSimulation& physics, Body& body, const BodyMotionProperties& properties)
    {
        if (body.Motion != BodyMotion::Dynamic || body.Handle == BodyHandle{} || body.MotionProperties == properties) return;
        if (physics.SetBodyMotionProperties(body.Handle, properties)) body.MotionProperties = properties;
    }
}
