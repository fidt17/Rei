#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Bodies/BodyHandle.h"
#include "Bodies/BodyPoseInterpolation.h"
#include "Scene/ColliderBindings.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    class PhysicsSyncContext
    {
    public:
        using ColliderOwner = ColliderBindings::ColliderOwner;
        using CompoundOwners = ColliderBindings::CompoundOwners;

        BodyPoseInterpolation& GetPoseInterpolation() { return _poseInterpolation; }
        const BodyPoseInterpolation& GetPoseInterpolation() const { return _poseInterpolation; }

        struct DynamicBody
        {
            ecs::Entity Entity;
            BodyHandle Handle;
            std::size_t Depth;
        };

        void ClearDynamicBodies()
        {
            _dynamicBodies.clear();
            _handleByEntity.clear();
        }

        void AddDynamicBody(const ecs::Entity entity, const BodyHandle handle, const std::size_t depth)
        {
            _dynamicBodies.push_back({entity, handle, depth});
            _handleByEntity.emplace(entity, handle);
        }

        BodyHandle GetDynamicHandle(const ecs::Entity entity) const
        {
            const auto entry = _handleByEntity.find(entity);
            return entry == _handleByEntity.end() ? BodyHandle{} : entry->second;
        }

        void SortDynamicBodies()
        {
            std::ranges::sort(_dynamicBodies, {}, &DynamicBody::Depth);
        }

        std::span<const DynamicBody> GetDynamicBodiesInHierarchyOrder() const { return _dynamicBodies; }

        void RegisterCollider(BodyHandle handle, ecs::Entity entity, i32 behaviourId)
        {
            _colliderBindings.RegisterCollider(handle, entity, behaviourId);
        }

        u64 AllocateCompoundShapeId() { return _colliderBindings.AllocateCompoundShapeId(); }

        const CompoundOwners* GetCompoundOwners(BodyHandle handle) const { return _colliderBindings.GetCompoundOwners(handle); }

        void RegisterCompound(BodyHandle handle, ecs::Entity entity, CompoundOwners owners)
        {
            _colliderBindings.RegisterCompound(handle, entity, std::move(owners));
        }

        ecs::Entity GetHitEntity(BodyHandle handle, u64 shapeId) const { return _colliderBindings.GetHitEntity(handle, shapeId); }

        ColliderOwner GetColliderOwner(BodyHandle handle, u64 shapeId = 0) const
        {
            return _colliderBindings.GetColliderOwner(handle, shapeId);
        }

        void ResetInterpolatedPose(BodyHandle handle, const BodyTransform& pose)
        {
            if (_poseInterpolation.Empty()) return;
            const auto entity = _colliderBindings.GetColliderOwner(handle).Entity;
            if (_poseInterpolation.Tracks(entity, handle)) _poseInterpolation.Track(entity, handle, pose);
        }

        void RetireCollider(BodyHandle handle)
        {
            const auto entity = _colliderBindings.RetireCollider(handle);
            if (!_poseInterpolation.Empty() && entity && _poseInterpolation.Tracks(*entity, handle))
                _poseInterpolation.Untrack(*entity);
        }

        void ClearRetiredColliders() { _colliderBindings.ClearRetiredColliders(); }

    private:
        BodyPoseInterpolation _poseInterpolation;
        std::vector<DynamicBody> _dynamicBodies;
        std::unordered_map<ecs::Entity, BodyHandle> _handleByEntity;
        ColliderBindings _colliderBindings;
    };
}
