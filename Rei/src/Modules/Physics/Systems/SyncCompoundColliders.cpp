#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>

#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Engine.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_behaviours/physics/Collider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    ecs::Entity SyncCollidersSystem::FindCompoundRoot(const ecs::Entity entity, bool& geometryDirty) const
    {
        auto remaining = _ecs->GetAllEntities().size();
        for (auto current = entity; IS_ALIVE(current); current = GET(current, Transform).GetParent())
        {
            if (remaining-- == 0 || !HAS(current, Transform)) break;
            if (HAS(current, PhysicsBody))
                return HAS(current, ActiveTag) && GET(current, PhysicsBody).IsEnabled() ? current : ecs::NULL_ENTITY;
            geometryDirty |= HAS(current, TransformChangedTag);
        }
        return ecs::NULL_ENTITY;
    }

    void SyncCollidersSystem::CollectCompoundMember(const ecs::Entity entity, const Collider& collider)
    {
        if (!collider.IsEnabled() || collider.IsTrigger() || HAS(entity, PhysicsBody)) return;
        const auto parent = GET(entity, Transform).GetParent();
        if (IS_DEAD(parent)) return;
        bool dirty = HAS(entity, ColliderChangedTag) || HAS(entity, TransformChangedTag);
        const auto root = FindCompoundRoot(parent, dirty);
        if (root == ecs::NULL_ENTITY) return;
        auto& group = _compoundGroups[root];
        group.Members.push_back(entity);
        group.GeometryDirty |= dirty;
    }

    void SyncCollidersSystem::FinalizeCompoundGroups(PhysicsService& physics)
    {
        for (auto it = _compoundGroups.begin(); it != _compoundGroups.end();)
        {
            const auto entity = it->first;
            auto& group = it->second;
            const auto body = _bodies.find(entity);
            const bool hadCompound = body != _bodies.end() && !body->second.CompoundMembers.empty();
            if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag) || !HAS(entity, PhysicsBody) ||
                !GET(entity, PhysicsBody).IsEnabled() || (group.Members.empty() && !hadCompound))
            {
                it = _compoundGroups.erase(it);
                continue;
            }
            const auto* rootCollider = FindEnabledCollider(entity);
            if (rootCollider && !rootCollider->IsTrigger())
            {
                group.Members.push_back(entity);
                group.GeometryDirty |= HAS(entity, ColliderChangedTag);
            }
            else if (group.Members.empty() || rootCollider)
            {
                it = _compoundGroups.erase(it);
                continue;
            }

            const auto& first = *FindEnabledCollider(group.Members.front());
            group.Layer = physics.ResolveCollisionLayer(first.GetLayer());
            group.Material = ReadMaterialProperties(first);
            if (!std::ranges::all_of(group.Members, [&](const ecs::Entity child)
            {
                const auto& collider = *FindEnabledCollider(child);
                return physics.ResolveCollisionLayer(collider.GetLayer()) == group.Layer && ReadMaterialProperties(collider) == group.Material;
            }))
            {
                it = _compoundGroups.erase(it);
                continue;
            }
            _compoundMembers.insert(group.Members.begin(), group.Members.end());
            ++it;
        }
    }

    void SyncCollidersSystem::SynchronizeCompound(PhysicsService& physics, const ecs::Entity entity, const CompoundGroup& group, Body& body)
    {
        const auto& settings = GET(entity, PhysicsBody);
        const auto motion = settings.GetMotion();
        const auto mass = motion == BodyMotion::Dynamic ? std::optional{settings.GetMass()} : std::nullopt;
        auto root = ecs::NULL_ENTITY;
        bool poseChanged = false;
        if (!ReadHierarchy(entity, motion, root, body.Depth, poseChanged))
        {
            RemoveBody(physics, body);
            return;
        }
        poseChanged |= root != body.Root;
        body.Root = root;

        const bool replaceBody = body.Handle == BodyHandle{} || body.Motion != motion;
        const bool membersChanged = body.CompoundMembers != group.Members;
        const auto& transform = GET(entity, Transform);
        const auto scale = replaceBody || poseChanged || membersChanged ? transform.GetWorldScale() : body.CompoundScale;
        const bool scaleChanged = glm::any(glm::greaterThan(glm::abs(glm::vec3(scale) - glm::vec3(body.CompoundScale)), glm::vec3(1e-5f)));
        const bool readShape = replaceBody || membersChanged || group.GeometryDirty || scaleChanged;

        auto& context = physics.GetSyncContext();
        std::optional<BodyShape> shape;
        PhysicsSyncContext::CompoundOwners owners;
        if (readShape)
        {
            const auto inverseRotation = glm::conjugate(transform.GetWorldRotation());
            const auto bodyPosition = transform.GetWorldPosition();
            CompoundShape compound;
            compound.Children.reserve(group.Members.size());
            owners.reserve(group.Members.size());
            std::unordered_map<ecs::Entity, std::pair<u64, i32>> previousIds;
            if (const auto* previous = context.GetCompoundOwners(body.Handle))
            {
                for (const auto& [id, owner] : *previous)
                    if (!owner.Removed) previousIds.emplace(owner.Entity, std::pair{id, owner.BehaviourId});
            }
            for (const auto child : group.Members)
            {
                const auto& collider = *FindEnabledCollider(child);
                const auto& childTransform = GET(child, Transform);
                const auto behaviour = collider.GetBehaviourId();
                const auto old = previousIds.find(child);
                const auto id = old != previousIds.end() && old->second.second == behaviour ? old->second.first : context.AllocateCompoundShapeId();
                owners.emplace(id, PhysicsSyncContext::ColliderOwner{child, behaviour});
                compound.Children.push_back({
                    collider.GetBodyShape(childTransform.GetWorldScale()),
                    (childTransform.GetWorldPosition() - bodyPosition).Rotate(inverseRotation),
                    glm::normalize(inverseRotation * childTransform.GetWorldRotation()),
                    id
                });
            }
            shape = std::move(compound);
        }

        if (!replaceBody)
        {
            if (shape && *shape != body.Shape)
            {
                if (!physics.SetBodyShape(body.Handle, *shape))
                {
                    RemoveBody(physics, body);
                    return;
                }
                body.Shape = std::move(*shape);
                context.RegisterCompound(body.Handle, entity, std::move(owners));
            }
            if (body.IsTrigger && physics.SetBodyTrigger(body.Handle, false)) body.IsTrigger = false;
            if (body.Layer != group.Layer && physics.SetBodyLayer(body.Handle, group.Layer)) body.Layer = group.Layer;
            if (body.Material != group.Material && physics.SetBodyMaterial(body.Handle, group.Material)) body.Material = group.Material;
            if (mass && body.Mass != mass && physics.SetBodyMass(body.Handle, *mass)) body.Mass = mass;
            if (poseChanged)
            {
                const BodyTransform pose{transform.GetWorldPosition(), transform.GetWorldRotation()};
                if (motion == BodyMotion::Kinematic && GetEngine().IsPlaymode()) physics.SetKinematicTarget(body.Handle, pose);
                else physics.SetBodyTransform(body.Handle, pose);
            }
        }
        else
        {
            RemoveBody(physics, body);
            const BodyTransform pose{transform.GetWorldPosition(), transform.GetWorldRotation()};
            body.Handle = physics.AddBody(pose, *shape, motion, group.Material, group.Layer, mass);
            if (body.Handle != BodyHandle{}) context.RegisterCompound(body.Handle, entity, std::move(owners));
            body.Shape = std::move(*shape);
            body.Motion = motion;
            body.IsTrigger = false;
            body.Layer = group.Layer;
            body.Material = group.Material;
            body.Mass = mass;
        }
        if (membersChanged) body.CompoundMembers = group.Members;
        if (readShape) body.CompoundScale = scale;
    }
}
