#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "Bodies/BodyHandle.h"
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

        void RegisterCompound(const BodyHandle handle, const ecs::Entity body, const std::vector<ecs::Entity>& children)
        {
            _colliderOwners.insert_or_assign(handle.BodyId, ColliderOwner{body, -1});
            _compoundChildren.insert_or_assign(handle.BodyId, children);
        }

        ecs::Entity GetHitEntity(const BodyHandle handle, const std::optional<u32> subShapeIndex) const
        {
            const auto owner = GetColliderOwner(handle);
            if (owner.Removed) return ecs::NULL_ENTITY;
            const auto entry = _compoundChildren.find(handle.BodyId);
            if (entry == _compoundChildren.end()) return owner.Entity;
            const auto& children = entry->second;
            const auto index = subShapeIndex.value_or(0);
            if (!subShapeIndex && children.size() != 1) return owner.Entity;
            return index < children.size() ? children[index] : ecs::NULL_ENTITY;
        }

        ColliderOwner GetColliderOwner(const BodyHandle handle) const
        {
            const auto entry = _colliderOwners.find(handle.BodyId);
            return entry == _colliderOwners.end() ? ColliderOwner{} : entry->second;
        }

        void RetireCollider(const BodyHandle handle)
        {
            const auto entry = _colliderOwners.find(handle.BodyId);
            if (entry == _colliderOwners.end()) return;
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
        }

    private:
        std::vector<DynamicBody> _dynamicBodies;
        std::unordered_map<ecs::Entity, BodyHandle> _handleByEntity;
        std::unordered_map<u64, ColliderOwner> _colliderOwners;
        std::unordered_map<u64, std::vector<ecs::Entity>> _compoundChildren;
        std::vector<BodyHandle> _retiredColliders;
    };
}
