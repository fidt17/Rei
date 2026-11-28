#pragma once

#include <memory>

#include "Common/Time/TimeService.h"

namespace rei::window
{
    class WindowManager;
}

namespace rei
{
    namespace physics { class PhysicsService; }
    namespace profiling { class ProfilingService; }

    namespace common::diagnostics
    {
        class DiagnosticsService;
    }

    namespace render
    {
        class Gizmos;
    }

    namespace api
    {
        class EditorEventsRelay;
        class SceneSyncRelay;
    }

    class EntityManager;

    namespace scenes
    {
        class SceneManager;
    }

    namespace internal::engine
    {
        class Engine;
    }

    class Services
    {
    public:
        Services(Services& other) = delete;
        void operator=(const Services&) = delete;

        void SetEngine(internal::engine::Engine* value) { _engine = value; }
        REI_API void ReleaseEngineServices(const internal::engine::Engine* engine);
        REI_API internal::engine::Engine& GetEngine() const { return *_engine; }

        void SetTime(const std::shared_ptr<time::TimeService>& value) { _time = value; }
        REI_API const time::TimeService& GetTime() const { return *_time; }

        void SetPhysics(const std::shared_ptr<physics::PhysicsService>& value) { _physics = value; }
        REI_API physics::PhysicsService& GetPhysics() const;
        const physics::PhysicsService* TryGetPhysics() const { return _engine ? _physics.get() : nullptr; }

        void SetInternalWorld(const std::shared_ptr<ecs::World>& world) { _internalWorld = world; }
        REI_API std::shared_ptr<ecs::World> GetInternalWorld() const { return _internalWorld; }

        void SetEntityManager(const std::shared_ptr<EntityManager>& entityManager) { _entityManager = entityManager; }
        REI_API EntityManager& GetEntityManager() const { return *_entityManager; }

        void SetSceneManager(const std::shared_ptr<scenes::SceneManager>& sceneManager) { _sceneManager = sceneManager; }
        REI_API scenes::SceneManager& GetSceneManager() const { return *_sceneManager; }

        void SetAssetManager(const std::shared_ptr<assets::AssetManager>& assetManager) { _assetManager = assetManager; }
        REI_API assets::AssetManager& GetAssetManager() const { return *_assetManager; }

        void SetWindowManager(const std::shared_ptr<window::WindowManager>& windowManager) { _windowManager = windowManager; }
        REI_API window::WindowManager& GetWindowManager() const { return *_windowManager; }

        void SetEditorEventsRelay(const std::shared_ptr<api::EditorEventsRelay>& relay) { _editorEventsRelay = relay; }
        REI_API api::EditorEventsRelay& GetEditorEventsRelay() const { return *_editorEventsRelay; }
        void SetSceneSyncRelay(const std::shared_ptr<api::SceneSyncRelay>& relay) { _sceneSyncRelay = relay; }
        REI_API api::SceneSyncRelay& GetSceneSyncRelay() const { return *_sceneSyncRelay; }

        void SetProfiler(const std::shared_ptr<profiling::ProfilingService>& profiler) { _profiler = profiler; }
        REI_API profiling::ProfilingService& GetProfiler() const { return *_profiler; }

        void SetDiagnostics(const std::shared_ptr<common::diagnostics::DiagnosticsService>& diagnostics) { _diagnostics = diagnostics; }
        REI_API common::diagnostics::DiagnosticsService& GetDiagnostics() const { return *_diagnostics; }
        
        void SetGizmos(const std::shared_ptr<render::Gizmos>& gizmos) { _gizmos = gizmos; }
        REI_API void ReleaseGizmos(const std::shared_ptr<render::Gizmos>& gizmos);
        REI_API render::Gizmos& GetGizmos() const { return *_gizmos; }

        REI_API static Services* GetInstance();

    private:
        Services() = default;
        static Services* _instance;

        internal::engine::Engine* _engine = nullptr;
        std::shared_ptr<time::TimeService> _time;
        std::shared_ptr<ecs::World> _internalWorld;
        std::shared_ptr<EntityManager> _entityManager;
        std::shared_ptr<scenes::SceneManager> _sceneManager;
        std::shared_ptr<assets::AssetManager> _assetManager;
        std::shared_ptr<window::WindowManager> _windowManager;
        std::shared_ptr<api::EditorEventsRelay> _editorEventsRelay;
        std::shared_ptr<api::SceneSyncRelay> _sceneSyncRelay;
        std::shared_ptr<common::diagnostics::DiagnosticsService> _diagnostics;
        std::shared_ptr<profiling::ProfilingService> _profiler;
        std::shared_ptr<render::Gizmos> _gizmos;
        std::shared_ptr<physics::PhysicsService> _physics;
    };

    inline const time::TimeService& GetTime() { return Services::GetInstance()->GetTime(); }
    inline physics::PhysicsService& GetPhysics() { return Services::GetInstance()->GetPhysics(); }
    inline internal::engine::Engine& GetEngine() { return Services::GetInstance()->GetEngine(); }
    inline std::shared_ptr<ecs::World> GetInternalWorld() { return Services::GetInstance()->GetInternalWorld(); }
    inline EntityManager& GetEntityManager() { return Services::GetInstance()->GetEntityManager(); }
    inline scenes::SceneManager& GetSceneManager() { return Services::GetInstance()->GetSceneManager(); }
    inline assets::AssetManager& GetAssetManager() { return Services::GetInstance()->GetAssetManager(); }
    inline window::WindowManager& GetWindowManager() { return Services::GetInstance()->GetWindowManager(); }
    inline api::EditorEventsRelay& GetEditorEventsRelay() { return Services::GetInstance()->GetEditorEventsRelay(); }
    inline api::SceneSyncRelay& GetSceneSyncRelay() { return Services::GetInstance()->GetSceneSyncRelay(); }
    inline profiling::ProfilingService& GetProfiler() { return Services::GetInstance()->GetProfiler(); }
    inline common::diagnostics::DiagnosticsService& GetDiagnostics() { return Services::GetInstance()->GetDiagnostics(); }
    inline render::Gizmos& GetGizmos() { return Services::GetInstance()->GetGizmos(); }
}
