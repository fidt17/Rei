#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>

#include "Common/Transform/TransformChangedTag.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/Collider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    struct SyncCollidersSystem::CompoundGeometry
    {
        BodyShape Shape;
        PhysicsSyncContext::CompoundOwners Owners;
    };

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

    void SyncCollidersSystem::CollectCompoundMember(const ecs::Entity entity, const bool isTrigger)
    {
        if (HAS(entity, PhysicsBody)) return;
        const auto parent = GET(entity, Transform).GetParent();
        if (IS_DEAD(parent)) return;
        bool dirty = HAS(entity, ColliderChangedTag) || HAS(entity, TransformChangedTag);
        const auto root = FindCompoundRoot(parent, dirty);
        if (root == ecs::NULL_ENTITY) return;
        auto& group = _compoundGroups[root];
        if (isTrigger)
        {
            group.HasTriggers = true;
            return;
        }
        group.Members.push_back(entity);
        group.GeometryDirty |= dirty;
    }

    void SyncCollidersSystem::FinalizeCompoundGroups()
    {
        for (auto it = _compoundGroups.begin(); it != _compoundGroups.end();)
        {
            const auto entity = it->first;
            auto& group = it->second;
            const auto body = _bodies.find(entity);
            const bool hadCompound = body != _bodies.end() && std::holds_alternative<CompoundShape>(body->second.Shape);
            if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag) || !HAS(entity, PhysicsBody) ||
                !GET(entity, PhysicsBody).IsEnabled() || (group.Members.empty() && !group.HasTriggers && !hadCompound))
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
            else if (rootCollider || (group.Members.empty() && !group.HasTriggers))
            {
                it = _compoundGroups.erase(it);
                continue;
            }

            _compoundMembers.insert(group.Members.begin(), group.Members.end());
            ++it;
        }
    }

    void SyncCollidersSystem::SynchronizeCompound(internal::PhysicsSimulation& physics, const ecs::Entity entity, const CompoundGroup& group, Body& body)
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
        const auto* previousShape = std::get_if<CompoundShape>(&body.Shape);
        const auto& transform = GET(entity, Transform);
        const auto scale = !previousShape || replaceBody || poseChanged || membersChanged
            ? transform.GetWorldScale() : body.CompoundScale;
        const bool scaleChanged = glm::any(glm::greaterThan(glm::abs(glm::vec3(scale) - glm::vec3(body.CompoundScale)), glm::vec3(1e-5f)));
        const bool readShape = !previousShape || replaceBody || membersChanged || group.GeometryDirty || scaleChanged ||
            CompoundMaterialsChanged(group, *previousShape);
        auto& context = physics.GetSyncContext();
        const auto pose = readShape || poseChanged
            ? std::optional{BodyTransform{transform.GetWorldPosition(), transform.GetWorldRotation()}} : std::nullopt;
        std::optional<CompoundGeometry> geometry;
        if (readShape)
            BuildCompoundGeometry(physics, group, body.Handle, *pose, geometry.emplace());

        if (replaceBody)
        {
            RemoveBody(physics, body);
            body.Handle = physics.AddBody(*pose, geometry->Shape, motion, {}, 0, mass);
            if (body.Handle != BodyHandle{}) context.RegisterCompound(body.Handle, entity, std::move(geometry->Owners));
            body.Shape = std::move(geometry->Shape);
            body.Motion = motion;
            body.IsTrigger = false;
            body.Mass = mass;
        }
        else
        {
            if (geometry && geometry->Shape != body.Shape)
            {
                if (!physics.SetBodyShape(body.Handle, geometry->Shape))
                {
                    RemoveBody(physics, body);
                    return;
                }
                body.Shape = std::move(geometry->Shape);
                context.RegisterCompound(body.Handle, entity, std::move(geometry->Owners));
            }
            if (body.IsTrigger && physics.SetBodyTrigger(body.Handle, false)) body.IsTrigger = false;
            if (mass && body.Mass != mass && physics.SetBodyMass(body.Handle, *mass)) body.Mass = mass;
            if (poseChanged) ApplyBodyPose(physics, body, *pose);
        }
        SynchronizeMotionProperties(physics, body, settings.GetMotionProperties());
        if (membersChanged) body.CompoundMembers = group.Members;
        if (readShape) body.CompoundScale = scale;
    }

    bool SyncCollidersSystem::CompoundMaterialsChanged(const CompoundGroup& group, const CompoundShape& previous) const
    {
        for (size_t i = 0; i < group.Members.size(); ++i)
        {
            const auto& collider = *FindEnabledCollider(group.Members[i]);
            if (previous.Children[i].Material != ReadMaterialProperties(collider)) return true;
        }
        return false;
    }

    void SyncCollidersSystem::BuildCompoundGeometry(internal::PhysicsSimulation& physics, const CompoundGroup& group,
        const BodyHandle handle, const BodyTransform& pose, CompoundGeometry& geometry) const
    {
        auto& context = physics.GetSyncContext();
        const auto inverseRotation = glm::conjugate(pose.Rotation);
        auto& compound = geometry.Shape.emplace<CompoundShape>();
        auto& owners = geometry.Owners;
        compound.Children.reserve(group.Members.size());
        owners.reserve(group.Members.size());
        std::unordered_map<ecs::Entity, std::pair<u64, i32>> previousIds;
        if (const auto* previous = context.GetCompoundOwners(handle))
        {
            for (const auto& [id, owner] : *previous)
                if (!owner.Removed) previousIds.emplace(owner.Entity, std::pair{id, owner.BehaviourId});
        }
        for (const auto child : group.Members)
        {
            const auto& collider = *FindEnabledCollider(child);
            const auto& transform = GET(child, Transform);
            const auto behaviour = collider.GetBehaviourId();
            const auto old = previousIds.find(child);
            const auto id = old != previousIds.end() && old->second.second == behaviour ? old->second.first : context.AllocateCompoundShapeId();
            owners.emplace(id, PhysicsSyncContext::ColliderOwner{child, behaviour});
            compound.Children.push_back({
                collider.GetBodyShape(transform.GetWorldScale()),
                (transform.GetWorldPosition() - pose.Position).Rotate(inverseRotation),
                glm::normalize(inverseRotation * transform.GetWorldRotation()),
                id,
                physics.ResolveCollisionLayer(collider.GetLayer()),
                ReadMaterialProperties(collider)
            });
        }
    }
}
