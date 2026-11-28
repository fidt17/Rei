#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Bodies/BodyHandle.h"
#include "Bodies/BodyPoseInterpolation.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    class PhysicsSyncContext
    {
    public:
        struct ColliderOwner
        {
            ecs::Entity Entity = ecs::NULL_ENTITY;
            i32 BehaviourId = -1;
            bool Removed = false;
        };

        using CompoundOwners = std::unordered_map<u64, ColliderOwner>;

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

        void RegisterCollider(const BodyHandle handle, const ecs::Entity entity, const i32 behaviourId)
        {
            _colliderOwners.emplace(handle.BodyId, ColliderOwner{entity, behaviourId});
        }

        u64 AllocateCompoundShapeId() { return _nextShapeId++; }

        const CompoundOwners* GetCompoundOwners(const BodyHandle handle) const
        {
            const auto entry = _compoundChildren.find(handle.BodyId);
            return entry == _compoundChildren.end() ? nullptr : &entry->second;
        }

        void RegisterCompound(const BodyHandle handle, const ecs::Entity body, CompoundOwners owners)
        {
            _colliderOwners.insert_or_assign(handle.BodyId, ColliderOwner{body, -1});
            auto& previous = _compoundChildren[handle.BodyId];
            for (const auto& [id, owner] : previous)
            {
                if (owners.contains(id)) continue;
                owners.emplace(id, ColliderOwner{owner.Entity, owner.BehaviourId, true});
                if (!owner.Removed) _retiredShapes.emplace_back(handle, id);
            }
            previous = std::move(owners);
        }

        ecs::Entity GetHitEntity(const BodyHandle handle, const u64 shapeId) const
        {
            const auto owner = GetColliderOwner(handle, shapeId);
            return owner.Removed ? ecs::NULL_ENTITY : owner.Entity;
        }

        ColliderOwner GetColliderOwner(const BodyHandle handle, const u64 shapeId = 0) const
        {
            const auto entry = _colliderOwners.find(handle.BodyId);
            if (entry == _colliderOwners.end()) return {};
            if (shapeId == 0) return entry->second;

            const auto* owners = GetCompoundOwners(handle);
            if (!owners) return {};
            const auto child = owners->find(shapeId);
            if (child == owners->end()) return {};
            auto owner = child->second;
            owner.Removed |= entry->second.Removed;
            return owner;
        }

        void RetireCollider(const BodyHandle handle)
        {
            const auto entry = _colliderOwners.find(handle.BodyId);
            if (entry == _colliderOwners.end()) return;
            if (_poseInterpolation.Tracks(entry->second.Entity, handle)) _poseInterpolation.Untrack(entry->second.Entity);
            entry->second.Removed = true;
            _retiredColliders.push_back(handle);
        }

        void ClearRetiredColliders()
        {
            for (const auto handle : _retiredColliders)
            {
                _colliderOwners.erase(handle.BodyId);
                _compoundChildren.erase(handle.BodyId);
            }
            _retiredColliders.clear();
            for (const auto& [handle, id] : _retiredShapes)
            {
                const auto entry = _compoundChildren.find(handle.BodyId);
                if (entry != _compoundChildren.end()) entry->second.erase(id);
            }
            _retiredShapes.clear();
        }

    private:
        BodyPoseInterpolation _poseInterpolation;
        std::vector<DynamicBody> _dynamicBodies;
        std::unordered_map<ecs::Entity, BodyHandle> _handleByEntity;
        std::unordered_map<u64, ColliderOwner> _colliderOwners;
        std::unordered_map<u64, CompoundOwners> _compoundChildren;
        std::vector<std::pair<BodyHandle, u64>> _retiredShapes;
        u64 _nextShapeId = 1;
        std::vector<BodyHandle> _retiredColliders;
    };
}
