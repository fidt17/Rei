#pragma once
#include <concepts>
#include <typeindex>
#include <vector>

#include "Engine/Services.h"
#include "Modules/Assets/Core/AssetDependency.h"
#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Behaviour/Components/BehaviourCollection.h"
#include "Modules/Scenes/SceneEntity.h"

namespace rei
{
    class BehaviourRegistry
    {
    public:
        using GetBehaviourDataMethod = std::function<nlohmann::json(ecs::Entity)>;
        using SetBehaviourDataMethod = std::function<void(ecs::Entity, const nlohmann::json&)>;
        using ResolveBehaviourDependenciesMethod = std::function<void(ecs::Entity)>;
        using CollectAssetDependenciesMethod = std::function<void(const nlohmann::json&, std::vector<assets::AssetDependency>&)>;

        template <typename T>
        void RegisterComponent(i32 id, GetBehaviourDataMethod getJsonFunc,
                               SetBehaviourDataMethod setFromJsonFunc,
                               CollectAssetDependenciesMethod collectAssetDependenciesMethod = nullptr,
                               std::vector<i32> requiredBehaviourIds = {})
        {
            _addMethods.insert({
                id, [=](const ecs::Entity e, const nlohmann::json& data) -> T& {
                    ECS_WORLD(GetInternalWorld());

                    if (HAS(e, T))
                    {
                        REI_THROW("Entity " + std::string(e) + " already has a component " + STRING(id))
                    }

                    T& t = GET(e, T);

                    t.Behaviour::Initialize(id, e);

                    if (!data.empty())
                    {
                        setFromJsonFunc(e, data);
                    }

                    auto& behaviours = GET(e, BehaviourCollection);
                    behaviours.Behaviours.push_back(id);
                    ForEachCallback<T>(behaviours, [id](auto& ids) { ids.push_back(id); });

                    return t;
                }
            });

            _deleteMethods.insert({
                id, [=](const ecs::Entity e)
                {
                    ECS_WORLD(GetInternalWorld());
                    DEL(e, T);

                    auto& behavioursCollection = GET(e, BehaviourCollection);
                    behavioursCollection.Behaviours.erase(
                        std::remove(behavioursCollection.Behaviours.begin(), behavioursCollection.Behaviours.end(), id),
                        behavioursCollection.Behaviours.end());
                    ForEachCallback<T>(behavioursCollection, [id](auto& ids) { std::erase(ids, id); });
                }
            });

            _getMethods.insert({
                id, [](const ecs::Entity e) -> T& {
                    ECS_WORLD(GetInternalWorld());
                    return GET(e, T);
                }
            });

            _getJsonMethods.insert({
                id, getJsonFunc
            });

            _setFromJsonMethods.insert({
                id, setFromJsonFunc
            });

            _resolveDependenciesMethods.insert({
                id, [](const ecs::Entity e)
                {
                    ECS_WORLD(GetInternalWorld());
                    GET(e, T).ResolveDependencies();
                }
            });

            if (collectAssetDependenciesMethod != nullptr)
            {
                _collectAssetDependenciesMethods.insert({
                    id, collectAssetDependenciesMethod
                });
            }

            _requiredBehaviourIds[id] = std::move(requiredBehaviourIds);
            _behaviourIdMap[std::type_index(typeid(T))] = id;
        }

        Behaviour& AddBehaviour(const ecs::Entity e, const i32 id, const nlohmann::json& data) const
        {
            if (_addMethods.count(id) == 0)
                REI_THROW("Missing add behaviour method. Component ID: " + STRING(id))

            return _addMethods.at(id)(e, data);
        }

        Behaviour& GetBehaviour(const ecs::Entity e, const i32 id) const
        {
            if (_getMethods.count(id) == 0)
                REI_THROW("Missing get behaviour method. Component ID: " + STRING(id))

            return _getMethods.at(id)(e);
        }

        void DeleteBehaviour(const ecs::Entity e, const i32 id) const
        {
            if (_deleteMethods.count(id) == 0)
                REI_THROW("Missing delete behaviour method. Component ID: " + STRING(id))

            return _deleteMethods.at(id)(e);
        }

        nlohmann::json GetBehaviourData(const ecs::Entity e, const i32 id) const
        {
            if (_getJsonMethods.count(id) == 0)
                REI_THROW("Missing get behaviour data method. Component ID: " + STRING(id))

            return _getJsonMethods.at(id)(e);
        }

        void SetBehaviourData(const ecs::Entity e, const i32 id, const nlohmann::json& data) const
        {
            if (_setFromJsonMethods.count(id) == 0)
                REI_THROW("Missing set behaviour data method. Component ID: " + STRING(id))

            return _setFromJsonMethods.at(id)(e, data);
        }

        void ResolveBehaviourDependencies(const ecs::Entity e, const i32 id) const
        {
            if (!_resolveDependenciesMethods.contains(id))
                REI_THROW("Missing resolve dependencies method. Component ID: " + STRING(id))

            _resolveDependenciesMethods.at(id)(e);
        }

        void CollectAssetDependencies(const i32 id, const nlohmann::json& data, std::vector<assets::AssetDependency>& outDependencies) const
        {
            if (!_collectAssetDependenciesMethods.contains(id)) return;

            _collectAssetDependenciesMethods.at(id)(data, outDependencies);
        }

        const std::vector<i32>& GetRequiredBehaviourIds(const i32 id) const
        {
            static const std::vector<i32> empty;
            if (!_requiredBehaviourIds.contains(id)) return empty;

            return _requiredBehaviourIds.at(id);
        }

        template <typename R>
        i32 GetId() const
        {
            return _behaviourIdMap.at(std::type_index(typeid(R)));
        }

    private:
        template <typename T, typename Action>
        static void ForEachCallback(BehaviourCollection& collection, Action action)
        {
            // Keep callbacks whose declaration is overloaded or inaccessible to the registry.
            if constexpr (!requires { { &T::Update } -> std::same_as<decltype(&Behaviour::Update)>; })
                action(collection.Updates);
            if constexpr (!requires { { &T::FixedUpdate } -> std::same_as<decltype(&Behaviour::FixedUpdate)>; })
                action(collection.FixedUpdates);
            if constexpr (!requires { { &T::OnGizmosSelected } -> std::same_as<decltype(&Behaviour::OnGizmosSelected)>; })
                action(collection.SelectedGizmos);
        }

        std::unordered_map<i32, std::function<Behaviour&(ecs::Entity, const nlohmann::json&)>> _addMethods{};
        std::unordered_map<i32, std::function<void(ecs::Entity)>> _deleteMethods{};
        std::unordered_map<i32, std::function<Behaviour&(ecs::Entity)>> _getMethods{};
        std::unordered_map<i32, GetBehaviourDataMethod> _getJsonMethods{};
        std::unordered_map<i32, SetBehaviourDataMethod> _setFromJsonMethods{};
        std::unordered_map<i32, ResolveBehaviourDependenciesMethod> _resolveDependenciesMethods{};
        std::unordered_map<i32, CollectAssetDependenciesMethod> _collectAssetDependenciesMethods{};
        std::unordered_map<i32, std::vector<i32>> _requiredBehaviourIds{};
        std::map<std::type_index, i32> _behaviourIdMap;
    };

    class EntityManager
    {
    public:
        REI_API explicit EntityManager(const std::shared_ptr<ecs::World>& world);

        REI_API ecs::Entity GetBySceneId(i32 id) const;

        REI_API ecs::Entity CreateNewEntity(const std::string& name);
        REI_API ecs::Entity Create(const SceneEntity& sceneEntity) const;
        REI_API SceneEntity CaptureSceneEntity(ecs::Entity entity) const;

        REI_API Behaviour& GetBehaviour(ecs::Entity e, i32 behaviourId) const;
        bool HasBehaviour(ecs::Entity e, i32 behaviourId) const;
        REI_API Behaviour& AddBehaviour(ecs::Entity e, i32 behaviourId, const nlohmann::json& data, bool init = true) const;

        template <typename T>
        REI_API T& AddBehaviour(const ecs::Entity e) const
        {
            const i32 id = _behaviourRegistry.GetId<T>();
            return static_cast<T&>(AddBehaviour(e, id, nlohmann::json()));
        }

        REI_API void DeleteBehaviour(ecs::Entity e, i32 behaviourId);

        REI_API std::vector<ecs::Entity> GetRootEntities() const;

        REI_API ecs::Entity Instantiate(ecs::Entity source, const std::string& requestedName = "", bool includeChildren = true) const;

        REI_API void Destroy(ecs::Entity e) const;
        REI_API void DestroySceneEntities() const;
        REI_API void ResolveDependencies() const;
        REI_API void ResolveTransformParents() const;

        void InitBehaviour(ecs::Entity e, Behaviour& b) const;

        BehaviourRegistry& GetBehaviourRegistry() { return _behaviourRegistry; }

    private:
        BehaviourRegistry _behaviourRegistry;

        std::shared_ptr<ecs::EcsRegistry> _ecs;
        std::shared_ptr<ecs::Filter> _entityInfoFilter;

        // An editor action can restore an ID; new entities never take an old ID in the same scene.
        mutable i32 _lastAllocatedSceneEntityId = 0;

        i32 GenerateNewSceneEntityId() const;
    };
}

#define ADD_BEHAVIOUR(e, T) rei::GetEntityManager().AddBehaviour<T>(e)
