#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include <algorithm>
#include "DebugOverlayModule.h"

#include "Engine/Services.h"
#include "Common/Diagnostics/DiagnosticsService.h"
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "glad/glad.h"
#include "GLFW/glfw3.h"

namespace rei::render
{
    namespace
    {
        void RenderCounter(const profiling::Snapshot& snapshot, const char* label, u64 id)
        {
            const auto metrics = std::span(snapshot.Metrics).first(snapshot.MetricCount);
            const auto metric = std::ranges::find(metrics, id, &profiling::Metric::Id);
            if (snapshot.SampleFrames == 0 || metric == metrics.end())
            {
                ImGui::Text("%s: -", label);
                return;
            }

            ImGui::Text("%s: %.2f", label, static_cast<f64>(metric->Value) / snapshot.SampleFrames);
        }

        void RenderRenderingStats(const profiling::Snapshot& snapshot)
        {
            ImGui::SeparatorText("Rendering");
            ImGui::TextDisabled("Average per valid frame");
            ImGui::SetItemTooltip("Engine submissions exclude ImGui and direct project OpenGL calls.");
            RenderCounter(snapshot, "Draw calls", profiling::markers::DRAW_CALLS.Id);
            RenderCounter(snapshot, "Triangles", profiling::markers::TRIANGLES.Id);
            RenderCounter(snapshot, "Vertices", profiling::markers::VERTICES.Id);
            RenderCounter(snapshot, "Scene draws", profiling::markers::GEOMETRY_MESH_DRAWS.Id);
            RenderCounter(snapshot, "Culled meshes", profiling::markers::GEOMETRY_CULLED_MESHES.Id);
            RenderCounter(snapshot, "Shadow draws", profiling::markers::SHADOW_MESH_DRAWS.Id);
            if (snapshot.SampleFrames == 0) ImGui::TextDisabled("Start a capture or enable Continuous in CPU profiling.");
        }
    }

    void DebugOverlayModule::RenderProfiler() const
    {
        auto& profiler = GetProfiler();
        const auto capture = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
        const bool capturing = capture.State == profiling::CaptureState::Queued || capture.State == profiling::CaptureState::Recording;
        const bool showCapture = capture.CaptureId && (capturing || !capture.ContinuousEnabled);
        const auto snapshot = showCapture ? capture : profiler.CopySnapshot();
        RenderRenderingStats(snapshot);

        if (!ImGui::CollapsingHeader("CPU profiling")) return;
        bool continuous = snapshot.ContinuousEnabled;
        if (ImGui::Checkbox("Continuous (120-frame windows)", &continuous)) profiler.SetEnabled(continuous);
        if (ImGui::Button("Capture 120 frames")) profiler.RequestCapture(120);
        ImGui::SameLine();
        if (ImGui::Button("Dump to log")) profiler.RequestLogDump();
        const char* state = "idle";
        switch (capture.State)
        {
            case profiling::CaptureState::Queued: state = "queued"; break;
            case profiling::CaptureState::Recording: state = "recording"; break;
            case profiling::CaptureState::Complete: state = "complete"; break;
            case profiling::CaptureState::Cancelled: state = "cancelled"; break;
            default: break;
        }
        ImGui::Text("Capture: %s | %u/%u frames", state, capture.FrameCount, capture.TargetFrames);
        ImGui::Text("Showing: %s", showCapture ? "capture" : "continuous window");
        ImGui::Text("CPU wall: %.2f ms avg, %.2f ms max", snapshot.FrameCount ? snapshot.DurationNs / 1e6 / snapshot.FrameCount : 0, snapshot.MaxFrameNs / 1e6);
        if (snapshot.InvalidFrames) ImGui::Text("Incomplete: %u invalid frames", snapshot.InvalidFrames);
        std::array<const profiling::Metric*, profiling::MAX_METRICS> scopes = {};
        u32 count = 0;
        const auto frames = snapshot.SampleFrames;
        for (u32 index = 0; index < snapshot.MetricCount; ++index)
        {
            const auto& metric = snapshot.Metrics[index];
            if (metric.Kind == profiling::MetricKind::Scope && metric.Calls) scopes[count++] = &metric;
        }
        std::sort(scopes.begin(), scopes.begin() + count, [](const auto* left, const auto* right) { return left->ExclusiveNs > right->ExclusiveNs; });
        if (ImGui::BeginTable("Profile scopes", 4))
        {
            ImGui::TableSetupColumn("Scope");
            ImGui::TableSetupColumn("Calls/frame");
            ImGui::TableSetupColumn("Incl ms/frame");
            ImGui::TableSetupColumn("Excl ms/frame");
            ImGui::TableHeadersRow();
            for (u32 index = 0; index < (std::min)(count, 8u); ++index)
            {
                const auto& metric = *scopes[index];
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(metric.Name.data());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", frames ? static_cast<f64>(metric.Calls) / frames : 0);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", frames ? metric.InclusiveNs / 1e6 / frames : 0);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", frames ? metric.ExclusiveNs / 1e6 / frames : 0);
            }
            ImGui::EndTable();
        }
    }

    void DebugOverlayModule::Setup(GLFWwindow* target)
    {
        _target = target;
        if (_target == nullptr) return;
        if (_isInitialized) return;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();

        // Chain Rei input callbacks; backend restores them during Dispose.
        ImGui_ImplGlfw_InitForOpenGL(_target, true);
        ImGui_ImplOpenGL3_Init("#version 330");
        _isInitialized = true;
    }

    void DebugOverlayModule::Dispose()
    {
        if (!_isInitialized) return;

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        _isInitialized = false;
        _target = nullptr;
    }

    void DebugOverlayModule::Render()
    {
        auto& diagnosticsService = GetDiagnostics();
        diagnosticsService.SetDiagnosticsTime(0);
        if (!_isInitialized || !diagnosticsService.IsDebugOverlayEnabled()) return;
        REI_PROFILE_SCOPE(profiling::markers::OVERLAY.Id, [](f32 ms) noexcept { GetDiagnostics().SetDiagnosticsTime(ms); });

        const auto& diagnostics = diagnosticsService.GetSnapshot();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Once);
        ImGui::SetNextWindowBgAlpha(0.85f);
        constexpr ImGuiWindowFlags WINDOW_FLAGS = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize;
        ImGui::Begin("Diagnostics", nullptr, WINDOW_FLAGS);
        
        ImGui::Text("FPS: %d", static_cast<i32>(diagnostics.Fps + 0.5f));
        ImGui::Text("Frame wall: %.2f ms", diagnostics.FrameTimeMs);
        ImGui::Text("Measured sections: %.2f ms", diagnostics.MeasuredSectionsTimeMs);
        ImGui::Text("Core: %.2f ms", diagnostics.CoreTimeMs);
        ImGui::Text("Physics: %.2f ms", diagnostics.PhysicsTimeMs);
        ImGui::Text("Render: %.2f ms", diagnostics.RenderTimeMs);
        ImGui::Text("Swap Buffers: %.2f ms", diagnostics.PresentTimeMs);
        ImGui::Text("Diagnostics: %.2f ms", diagnostics.DiagnosticsTimeMs);
        ImGui::NewLine();
        ImGui::Text("Working Set: %.2f MB", diagnostics.WorkingSetMemoryMb);
        ImGui::Text("Private Memory: %.2f MB", diagnostics.PrivateMemoryMb);
        ImGui::Text("Loaded Asset Memory: %.2f MB", diagnostics.LoadedAssetsMemoryMb);
        ImGui::Text("Loaded Assets: %d", diagnostics.LoadedAssetCount);
        
        RenderProfiler();
        ImGui::End();

        ImGui::Render();
        // Dear ImGui's stock shader outputs display-encoded colors.
        const bool framebufferSrgb = glIsEnabled(GL_FRAMEBUFFER_SRGB) == GL_TRUE;
        if (framebufferSrgb) glDisable(GL_FRAMEBUFFER_SRGB);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (framebufferSrgb) glEnable(GL_FRAMEBUFFER_SRGB);
    }
}
