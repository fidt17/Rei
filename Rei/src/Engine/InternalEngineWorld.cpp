#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include <optional>
#include "InternalEngineWorld.h"

#include "Engine.h"
#include "Api/SceneSyncRelay.h"
#include "Engine/Services.h"
#include "Common/Diagnostics/Systems/DiagnosticsRunnerSystem.h"
#include "Common/Time/Stopwatch.h"
#include "Common/Transform/TransformChangedTag.h"
#include "Ecs/Systems/DeleteHere.h"
#include "Modules/Behaviour/Components/StartBehavioursEvent.h"
#include "Modules/Behaviour/Systems/StartBehavioursSystem.h"
#include "Modules/Behaviour/Systems/UpdateBehavioursSystem.h"
#include "Modules/Editor/Systems/FlyCameraSystem.h"
#include "Modules/Editor/Systems/PointerEntitySelectionSystem.h"
#include "Modules/Editor/TransformationControls/Systems/Core/TransformationControlsModule.h"
#include "Modules/Input/Pointer/PointerCollisionSystem.h"
#include "Modules/Input/Pointer/UIPointerCollisionSystem.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/Systems/ApplyPhysicsTransformsSystem.h"
#include "Modules/Physics/Systems/DispatchColliderEventsSystem.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"
#include "Modules/Physics/Systems/SyncCollidersSystem.h"
#include "Modules/Render/Camera/AssignMainCameraSystem.h"
#include "Modules/Render/Modules/Overlay/DebugOverlayToggleSystem.h"
#include "Modules/Window/WindowManager.h"

namespace rei::internal::engine
{
    void InternalEngineWorld::Configure(const std::shared_ptr<App>& app, const std::shared_ptr<render::Renderer>& renderer,
                                        const std::shared_ptr<TaskExecutor>& mainThread,
                                        const std::shared_ptr<EntityManager>& entityManager) const
    {
        struct FrameTimings
        {
            f32 WindowTimeMs = 0.0f;
            f32 UpdateTimeMs = 0.0f;
        };

        const auto frameTimings = std::make_shared<FrameTimings>();
        auto updateStopwatch = std::make_shared<time::Stopwatch>();
        const auto updateScope = std::make_shared<std::optional<profiling::Scope>>();

        _world->AddSystem([frameTimings, updateStopwatch, updateScope]
        {
            time::Stopwatch windowStopwatch;
            windowStopwatch.Start();
            {
                REI_PROFILE_SCOPE(profiling::markers::WINDOW.Id);
                GetWindowManager().OnUpdate();
            }
            windowStopwatch.Stop();
            frameTimings->WindowTimeMs = windowStopwatch.ElapsedMs();
            updateStopwatch->Start();
            updateScope->emplace(profiling::markers::UPDATE.Id);
        });

        _world->AddSystem<common::diagnostics::DiagnosticsRunnerSystem>();

        if (GetEngine().IsPlaymode())
        {
            _world->AddSystem<behaviour::StartBehavioursSystem>(entityManager);
            _world->AddSystem<ecs::DeleteHere<StartBehavioursEvent>>();
        }

        _world->AddSystem<render::DebugOverlayToggleSystem>();

        _world->AddSystem<render::AssignMainCameraSystem>(renderer);

        if (GetEngine().IsEditorMode()) _world->AddSystem<editor::FlyCameraSystem>();

        _world->AddSystem<input::PointerCollisionSystem>();
        _world->AddSystem<input::UIPointerCollisionSystem>();

        if (GetEngine().IsPlaymode())
        {
            _world->AddSystem<behaviour::UpdateBehavioursSystem>(entityManager);
            _world->AddSystem([&] { REI_PROFILE_SCOPE(profiling::markers::APP.Id); app->OnUpdate(); });
        }

        if (GetEngine().IsEditorMode())
        {
            _world->AddSystem<editor::PointerEntitySelectionSystem>();

            _editorActions->ActionRecorded.append([](const u64 id) { GetEditorEventsRelay().EditorActionRecordedEvent(id); });
            _world->AddModule(editor::TransformationControlsModule(_editorActions));
        }

        _world->AddSystem([updateStopwatch, updateScope]
        {
            updateScope->reset();
            updateStopwatch->Stop();
        });

        const bool previewAssets = GetEngine().IsEditor();
        const auto renderFrame = [renderer, previewAssets]
        {
            if (previewAssets) GetAssetManager().ApplyDataPreviews();
            const auto& profile = GetEngine().GetProjectRendererSettings();
            renderer->Render(profile.IsLoaded() ? *profile.Get() : render::RendererSettings::Fallback());
        };
        if (!GetEngine().IsPlaymode()) _world->AddSystem(renderFrame);

        _world->AddSystem([mainThread, frameTimings, updateStopwatch]
        {
            updateStopwatch->Stop();
            mainThread->CompleteTasks();

            common::diagnostics::DiagnosticsService::ExecutionTimes executionTimes = {};
            executionTimes.WindowTimeMs = frameTimings->WindowTimeMs;
            executionTimes.UpdateTimeMs = updateStopwatch->ElapsedMs();
            GetDiagnostics().SetExecutionTimes(executionTimes);
        });

        if (GetEngine().IsEditorMode() || GetEngine().IsEditor())
        {
            _world->AddSystem([]
            {
                if (GetEngine().IsRunning()) GetSceneSyncRelay().Capture(GetInternalWorld());
            });
        }
        _world->AddSystem<physics::SyncCollidersSystem>();
        if (GetEngine().IsPlaymode()) _world->AddSystem<physics::PhysicsStepSystem>();

        _world->AddSystem<ecs::DeleteHere<TransformChangedTag>>();
        _world->AddSystem<ecs::DeleteHere<physics::ColliderChangedTag>>();

        if (GetEngine().IsPlaymode())
        {
            _world->AddSystem<physics::ApplyPhysicsTransformsSystem>();
            _world->AddSystem(renderFrame);
            _world->AddSystem<physics::DispatchColliderEventsSystem>();
        }

        LOG_DEBUG("Configured internal world")
    }

    void InternalEngineWorld::Run() const
    {
        _world->Run();
    }

    std::shared_ptr<ecs::World> InternalEngineWorld::GetWorld()
    {
        return _world;
    }
}
