#pragma once
#include "ProfilingService.h"

namespace rei::profiling::markers
{
    inline constexpr auto WINDOW = MakeScope("Rei.Window.Input");
    inline constexpr auto UPDATE = MakeScope("Rei.Update");
    inline constexpr auto BEHAVIOURS = MakeScope("Rei.Behaviours.Update");
    inline constexpr auto BEHAVIOUR_CALLBACK = MakeScope("Rei.Behaviours.Update.Callback");
    inline constexpr auto FIXED_BEHAVIOURS = MakeScope("Rei.Behaviours.FixedUpdate");
    inline constexpr auto FIXED_BEHAVIOUR_CALLBACK = MakeScope("Rei.Behaviours.FixedUpdate.Callback");
    inline constexpr auto APP = MakeScope("Rei.App.Update");
    inline constexpr auto DIAGNOSTICS = MakeScope("Rei.Diagnostics.Sample");
    inline constexpr auto PICK_3D = MakeScope("Rei.Picking.3D");
    inline constexpr auto PICK_SELECTION = MakeScope("Rei.Picking.Selection");
    inline constexpr auto PICK_UI = MakeScope("Rei.Picking.UI");
    inline constexpr auto TASKS = MakeScope("Rei.Tasks.Execute");
    inline constexpr auto RENDER = MakeScope("Rei.Render");
    inline constexpr auto PREPARE = MakeScope("Rei.Render.Prepare");
    inline constexpr auto SCENE = MakeScope("Rei.Render.Scene");
    inline constexpr auto SCENE_LOAD = MakeScope("Rei.Scene.Load");
    inline constexpr auto SCENE_SYNC = MakeScope("Rei.Scene.Sync");
    inline constexpr auto PHYSICS_SYNC_COLLIDERS = MakeScope("Rei.Physics.SyncColliders");
    inline constexpr auto PHYSICS_COLLECT_COLLIDERS = MakeScope("Rei.Physics.SyncColliders.Collect");
    inline constexpr auto PHYSICS_RETIRE_BODIES = MakeScope("Rei.Physics.SyncColliders.Retire");
    inline constexpr auto PHYSICS_SYNC_BODIES = MakeScope("Rei.Physics.SyncColliders.Update");
    inline constexpr auto PHYSICS_STEP = MakeScope("Rei.Physics.Step");
    inline constexpr auto PHYSICS_LOADS = MakeScope("Rei.Physics.Step.Loads");
    inline constexpr auto PHYSICS_SIMULATE = MakeScope("Rei.Physics.Step.Simulate");
    inline constexpr auto PHYSICS_CONTACT_CALLBACK = MakeScope("Rei.Physics.Step.Simulate.ContactCallback");
    inline constexpr auto PHYSICS_CONTACTS = MakeScope("Rei.Physics.Step.Contacts");
    inline constexpr auto PHYSICS_TRIGGERS = MakeScope("Rei.Physics.Step.Triggers");
    inline constexpr auto PHYSICS_RECORD_POSES = MakeScope("Rei.Physics.RecordPoses");
    inline constexpr auto PHYSICS_APPLY_TRANSFORMS = MakeScope("Rei.Physics.ApplyTransforms");
    inline constexpr auto PHYSICS_DISPATCH_EVENTS = MakeScope("Rei.Physics.DispatchEvents");
    inline constexpr auto OUTLINE_PASS = MakeScope("Rei.Render.Outline.Pass");
    inline constexpr auto FRAME_MESH_COLLECT = MakeScope("Rei.Render.FrameMeshes.Collect");
    inline constexpr auto GEOMETRY = MakeScope("Rei.Render.Geometry");
    inline constexpr auto GEOMETRY_FRUSTUM_CULL = MakeScope("Rei.Render.Geometry.FrustumCull");
    inline constexpr auto GEOMETRY_MESH_BATCHING = MakeScope("Rei.Render.Geometry.MeshBatching");
    inline constexpr auto OVERLAY_GEOMETRY = MakeScope("Rei.Render.Geometry.Overlay");
    inline constexpr auto DEPTH_PREVIEW_GEOMETRY = MakeScope("Rei.Render.Geometry.DepthPreview");
    inline constexpr auto SSAO = MakeScope("Rei.Render.AmbientOcclusion");
    inline constexpr auto SSAO_BLUR = MakeScope("Rei.Render.AmbientOcclusion.Blur");
    inline constexpr auto SHADOW_MESH_BATCHING = MakeScope("Rei.Render.Shadows.MeshBatching");
    inline constexpr auto SHADOW_MESH_SUBMIT = MakeScope("Rei.Render.Shadows.MeshSubmit");
    inline constexpr auto MESH_INSTANCE_UPLOAD = MakeScope("Rei.Render.Mesh.InstanceUpload");
    inline constexpr auto SHADOWS = MakeScope("Rei.Render.Shadows");
    inline constexpr auto SHADOW_COLLECT_CASTERS = MakeScope("Rei.Render.Shadows.CollectCasters");
    inline constexpr auto DIRECTIONAL_SHADOWS = MakeScope("Rei.Render.Shadows.Directional");
    inline constexpr auto SPOT_SHADOWS = MakeScope("Rei.Render.Shadows.Spot");
    inline constexpr auto CASCADE_1 = MakeScope("Rei.Render.Shadows.Directional.Cascade1");
    inline constexpr auto CASCADE_2 = MakeScope("Rei.Render.Shadows.Directional.Cascade2");
    inline constexpr auto CASCADE_3 = MakeScope("Rei.Render.Shadows.Directional.Cascade3");
    inline constexpr auto CASCADE_4 = MakeScope("Rei.Render.Shadows.Directional.Cascade4");
    inline constexpr auto LIGHTING_APPLY = MakeScope("Rei.Render.Lighting.Apply");
    inline constexpr auto OBJECT_DATA = MakeScope("Rei.Render.ObjectData");
    inline constexpr auto MODEL_MATRIX = MakeScope("Rei.Render.ModelMatrix");
    inline constexpr auto MESH_SUBMIT = MakeScope("Rei.Render.Mesh.Submit");
    inline constexpr auto HELPERS = MakeScope("Rei.Render.Helpers");
    inline constexpr auto GIZMOS_SELECTED = MakeScope("Rei.Render.Gizmos.Selected");
    inline constexpr auto GIZMO_SELECTION_CALLBACK = MakeScope("Rei.Render.Gizmos.Selected.Callback");
    inline constexpr auto OUTPUT = MakeScope("Rei.Render.Output");
    inline constexpr auto FXAA = MakeScope("Rei.Render.Output.FXAA");
    inline constexpr auto MSAA_RESOLVE = MakeScope("Rei.Render.MSAA.Resolve");
    inline constexpr auto OUTLINE_COMPOSITE = MakeScope("Rei.Render.Outline.Composite");
    inline constexpr auto UI = MakeScope("Rei.UI.Render");
    inline constexpr auto UI_COLLECT = MakeScope("Rei.UI.Collect");
    inline constexpr auto UI_IMAGE = MakeScope("Rei.UI.Image");
    inline constexpr auto UI_TEXT = MakeScope("Rei.UI.Text");
    inline constexpr auto UI_TEXT_LAYOUT = MakeScope("Rei.UI.Text.Layout");
    inline constexpr auto UI_TEXT_MEASURE = MakeScope("Rei.UI.Text.Measure");
    inline constexpr auto UI_TEXT_GEOMETRY = MakeScope("Rei.UI.Text.Geometry");
    inline constexpr auto UI_TEXT_SUBMIT = MakeScope("Rei.UI.Text.Submit");
    inline constexpr auto MATERIAL = MakeScope("Rei.Material.Bind");
    inline constexpr auto MATERIAL_TEXTURES = MakeScope("Rei.Material.Bind.Textures");
    inline constexpr auto MATERIAL_PROPERTIES = MakeScope("Rei.Material.Bind.Properties");
    inline constexpr auto MATERIAL_FALLBACK_TEXTURES = MakeScope("Rei.Material.Bind.FallbackTextures");
    inline constexpr auto OVERLAY = MakeScope("Rei.Diagnostics.Overlay");
    inline constexpr auto CAPTURE = MakeScope("Rei.Render.Readback");
    inline constexpr auto SWAP = MakeScope("Rei.Render.Swap");
    inline constexpr auto PHYSICS_BODIES = MakeCounter("Rei.Physics.Step.Bodies");
    inline constexpr auto PHYSICS_ACTIVE_BODIES = MakeCounter("Rei.Physics.Step.ActiveBodies");
    inline constexpr auto LIGHTING_TESTED = MakeCounter("Rei.Lighting.Tested");
    inline constexpr auto LIGHTING_SELECTED = MakeCounter("Rei.Lighting.Selected");
    inline constexpr auto LIGHTING_OBJECTS = MakeCounter("Rei.Lighting.Objects");
    inline constexpr auto GPU_SCENE_NS = MakeCounter("Rei.Gpu.Scene.Nanoseconds");
    inline constexpr auto GPU_SCENE_SAMPLES = MakeCounter("Rei.Gpu.Scene.Samples");
    inline constexpr auto GPU_GEOMETRY_NS = MakeCounter("Rei.Gpu.Geometry.Nanoseconds");
    inline constexpr auto GPU_GEOMETRY_SAMPLES = MakeCounter("Rei.Gpu.Geometry.Samples");
    inline constexpr auto GPU_OVERLAY_GEOMETRY_NS = MakeCounter("Rei.Gpu.Geometry.Overlay.Nanoseconds");
    inline constexpr auto GPU_OVERLAY_GEOMETRY_SAMPLES = MakeCounter("Rei.Gpu.Geometry.Overlay.Samples");
    inline constexpr auto GPU_OUTPUT_NS = MakeCounter("Rei.Gpu.Output.Nanoseconds");
    inline constexpr auto GPU_OUTPUT_SAMPLES = MakeCounter("Rei.Gpu.Output.Samples");
    inline constexpr auto GPU_FXAA_NS = MakeCounter("Rei.Gpu.FXAA.Nanoseconds");
    inline constexpr auto GPU_FXAA_SAMPLES = MakeCounter("Rei.Gpu.FXAA.Samples");
    inline constexpr auto GPU_MSAA_RESOLVE_NS = MakeCounter("Rei.Gpu.MSAA.Resolve.Nanoseconds");
    inline constexpr auto GPU_MSAA_RESOLVE_SAMPLES = MakeCounter("Rei.Gpu.MSAA.Resolve.Samples");
    inline constexpr auto MSAA_SAMPLE_COUNT = MakeCounter("Rei.Render.MSAA.SampleCount");
    inline constexpr auto GPU_DIRECTIONAL_SHADOWS_NS = MakeCounter("Rei.Gpu.Shadows.Directional.Nanoseconds");
    inline constexpr auto GPU_DIRECTIONAL_SHADOWS_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Directional.Samples");
    inline constexpr auto GPU_SPOT_SHADOWS_NS = MakeCounter("Rei.Gpu.Shadows.Spot.Nanoseconds");
    inline constexpr auto GPU_SPOT_SHADOWS_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Spot.Samples");
    inline constexpr auto GPU_CASCADE_1_NS = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade1.Nanoseconds");
    inline constexpr auto GPU_CASCADE_1_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade1.Samples");
    inline constexpr auto GPU_CASCADE_2_NS = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade2.Nanoseconds");
    inline constexpr auto GPU_CASCADE_2_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade2.Samples");
    inline constexpr auto GPU_CASCADE_3_NS = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade3.Nanoseconds");
    inline constexpr auto GPU_CASCADE_3_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade3.Samples");
    inline constexpr auto GPU_CASCADE_4_NS = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade4.Nanoseconds");
    inline constexpr auto GPU_CASCADE_4_SAMPLES = MakeCounter("Rei.Gpu.Shadows.Directional.Cascade4.Samples");
    inline constexpr auto GPU_UNSUPPORTED = MakeCounter("Rei.Gpu.Unsupported");
    inline constexpr auto GPU_SKIPPED = MakeCounter("Rei.Gpu.Skipped");
    inline constexpr auto FRAME_MESH_VISITED = MakeCounter("Rei.Render.FrameMeshes.Visited");
    inline constexpr auto FRAME_MESH_COLLECTED = MakeCounter("Rei.Render.FrameMeshes.Collected");
    inline constexpr auto GEOMETRY_VISIBLE_MESHES = MakeCounter("Rei.Render.Geometry.VisibleMeshes");
    inline constexpr auto GEOMETRY_CULLED_MESHES = MakeCounter("Rei.Render.Geometry.CulledMeshes");
    inline constexpr auto GEOMETRY_MESH_INSTANCES = MakeCounter("Rei.Render.Geometry.MeshInstances");
    inline constexpr auto GEOMETRY_MESH_DRAWS = MakeCounter("Rei.Render.Geometry.MeshDraws");
    inline constexpr auto GEOMETRY_INSTANCED_DRAWS = MakeCounter("Rei.Render.Geometry.InstancedDraws");
    inline constexpr auto GEOMETRY_INSTANCED_MESHES = MakeCounter("Rei.Render.Geometry.InstancedMeshes");
    inline constexpr auto SHADOW_MESH_INSTANCES = MakeCounter("Rei.Render.Shadows.MeshInstances");
    inline constexpr auto SHADOW_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.MeshDraws");
    inline constexpr auto SPOT_SHADOW_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.Spot.MeshDraws");
    inline constexpr auto SPOT_SHADOW_MAPS = MakeCounter("Rei.Render.Shadows.Spot.Maps");
    inline constexpr auto SPOT_SHADOW_CULLED_LIGHTS = MakeCounter("Rei.Render.Shadows.Spot.CulledLights");
    inline constexpr auto CASCADE_1_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.Directional.Cascade1.MeshDraws");
    inline constexpr auto CASCADE_2_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.Directional.Cascade2.MeshDraws");
    inline constexpr auto CASCADE_3_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.Directional.Cascade3.MeshDraws");
    inline constexpr auto CASCADE_4_MESH_DRAWS = MakeCounter("Rei.Render.Shadows.Directional.Cascade4.MeshDraws");
    inline constexpr auto SHADOW_CASTERS = MakeCounter("Rei.Render.Shadows.Casters");
    inline constexpr auto SHADOW_CULLED_CASTERS = MakeCounter("Rei.Render.Shadows.CulledCasters");
    inline constexpr auto SHADOW_CASTER_SUBMISSIONS = MakeCounter("Rei.Render.Shadows.CasterSubmissions");
    inline constexpr auto CASCADE_1_CASTER_SUBMISSIONS = MakeCounter("Rei.Render.Shadows.Directional.Cascade1.CasterSubmissions");
    inline constexpr auto CASCADE_2_CASTER_SUBMISSIONS = MakeCounter("Rei.Render.Shadows.Directional.Cascade2.CasterSubmissions");
    inline constexpr auto CASCADE_3_CASTER_SUBMISSIONS = MakeCounter("Rei.Render.Shadows.Directional.Cascade3.CasterSubmissions");
    inline constexpr auto CASCADE_4_CASTER_SUBMISSIONS = MakeCounter("Rei.Render.Shadows.Directional.Cascade4.CasterSubmissions");
    inline constexpr auto WORLD_MATRIX_BUILDS = MakeCounter("Rei.Transform.WorldMatrix.Builds");
    inline constexpr auto DRAW_CALLS = MakeCounter("Rei.Draw.Calls");
    inline constexpr auto VERTICES = MakeCounter("Rei.Draw.SubmittedVertices");
    inline constexpr auto TRIANGLES = MakeCounter("Rei.Draw.Triangles");
    inline constexpr auto MATERIAL_BINDS = MakeCounter("Rei.Material.Bindings");
    inline constexpr auto PROPERTY_WRITES = MakeCounter("Rei.Material.PropertyWrites");
    inline constexpr auto UNIFORMS = MakeCounter("Rei.Shader.UniformUploads");
    inline constexpr auto SHADER_USE_CALLS = MakeCounter("Rei.Shader.UseCalls");
    inline constexpr auto UNIFORMS_LIGHTING = MakeCounter("Rei.Shader.UniformUploads.Lighting");
    inline constexpr auto UNIFORMS_CAMERA = MakeCounter("Rei.Shader.UniformUploads.Camera");
    inline constexpr auto UNIFORMS_OBJECT = MakeCounter("Rei.Shader.UniformUploads.Object");
    inline constexpr auto UNIFORMS_MATERIAL = MakeCounter("Rei.Shader.UniformUploads.Material");
    inline constexpr auto UNIFORMS_OTHER = MakeCounter("Rei.Shader.UniformUploads.Other");
    inline constexpr auto TEXTURES = MakeCounter("Rei.Texture.Bindings");
    inline constexpr auto GLYPHS = MakeCounter("Rei.UI.Glyphs");
    inline constexpr auto UI_TEXT_DRAWS = MakeCounter("Rei.UI.TextDraws");
    inline constexpr auto UI_ITEMS = MakeCounter("Rei.UI.Items");
    inline constexpr auto PICK_CANDIDATES = MakeCounter("Rei.Picking.Candidates");
    inline constexpr auto PICK_SELECTION_CANDIDATES = MakeCounter("Rei.Picking.SelectionCandidates");
    inline constexpr auto TASK_COUNT = MakeCounter("Rei.Tasks.Count");

    inline constexpr std::array ALL = {WINDOW, UPDATE, BEHAVIOURS, BEHAVIOUR_CALLBACK, FIXED_BEHAVIOURS, FIXED_BEHAVIOUR_CALLBACK,
        APP, DIAGNOSTICS, PICK_3D, PICK_SELECTION, PICK_UI, TASKS,
        RENDER, PREPARE, SCENE, OUTLINE_PASS, FRAME_MESH_COLLECT, GEOMETRY, GEOMETRY_FRUSTUM_CULL, GEOMETRY_MESH_BATCHING, OVERLAY_GEOMETRY, DEPTH_PREVIEW_GEOMETRY, SSAO, SSAO_BLUR,
        SHADOWS, SHADOW_COLLECT_CASTERS, SHADOW_MESH_BATCHING, SHADOW_MESH_SUBMIT, MESH_INSTANCE_UPLOAD, DIRECTIONAL_SHADOWS, SPOT_SHADOWS, CASCADE_1, CASCADE_2, CASCADE_3, CASCADE_4,
        LIGHTING_APPLY, OBJECT_DATA, MODEL_MATRIX, MESH_SUBMIT,
        HELPERS, GIZMOS_SELECTED, GIZMO_SELECTION_CALLBACK, OUTPUT, FXAA, MSAA_RESOLVE, OUTLINE_COMPOSITE,
        UI, UI_COLLECT, UI_IMAGE, UI_TEXT, UI_TEXT_LAYOUT, UI_TEXT_MEASURE, UI_TEXT_GEOMETRY, UI_TEXT_SUBMIT,
        MATERIAL, MATERIAL_TEXTURES, MATERIAL_PROPERTIES, MATERIAL_FALLBACK_TEXTURES, OVERLAY, CAPTURE, SWAP, SCENE_LOAD, SCENE_SYNC,
        PHYSICS_SYNC_COLLIDERS, PHYSICS_COLLECT_COLLIDERS, PHYSICS_RETIRE_BODIES, PHYSICS_SYNC_BODIES,
        PHYSICS_STEP, PHYSICS_LOADS, PHYSICS_SIMULATE, PHYSICS_CONTACT_CALLBACK, PHYSICS_CONTACTS, PHYSICS_TRIGGERS,
        PHYSICS_RECORD_POSES, PHYSICS_APPLY_TRANSFORMS, PHYSICS_DISPATCH_EVENTS, PHYSICS_BODIES, PHYSICS_ACTIVE_BODIES,
        LIGHTING_TESTED, LIGHTING_SELECTED, LIGHTING_OBJECTS, GPU_SCENE_NS, GPU_SCENE_SAMPLES, GPU_GEOMETRY_NS, GPU_GEOMETRY_SAMPLES, GPU_UNSUPPORTED, GPU_SKIPPED,
        GPU_OVERLAY_GEOMETRY_NS, GPU_OVERLAY_GEOMETRY_SAMPLES, GPU_OUTPUT_NS, GPU_OUTPUT_SAMPLES, GPU_FXAA_NS, GPU_FXAA_SAMPLES,
        GPU_MSAA_RESOLVE_NS, GPU_MSAA_RESOLVE_SAMPLES, MSAA_SAMPLE_COUNT,
        GPU_DIRECTIONAL_SHADOWS_NS, GPU_DIRECTIONAL_SHADOWS_SAMPLES, GPU_SPOT_SHADOWS_NS, GPU_SPOT_SHADOWS_SAMPLES,
        GPU_CASCADE_1_NS, GPU_CASCADE_1_SAMPLES, GPU_CASCADE_2_NS, GPU_CASCADE_2_SAMPLES,
        GPU_CASCADE_3_NS, GPU_CASCADE_3_SAMPLES, GPU_CASCADE_4_NS, GPU_CASCADE_4_SAMPLES,
        FRAME_MESH_VISITED, FRAME_MESH_COLLECTED, GEOMETRY_VISIBLE_MESHES, GEOMETRY_CULLED_MESHES, GEOMETRY_MESH_INSTANCES, GEOMETRY_MESH_DRAWS, SHADOW_MESH_INSTANCES, SHADOW_MESH_DRAWS,
        GEOMETRY_INSTANCED_DRAWS, GEOMETRY_INSTANCED_MESHES,
        SPOT_SHADOW_MESH_DRAWS, SPOT_SHADOW_MAPS, SPOT_SHADOW_CULLED_LIGHTS, CASCADE_1_MESH_DRAWS, CASCADE_2_MESH_DRAWS, CASCADE_3_MESH_DRAWS, CASCADE_4_MESH_DRAWS,
        SHADOW_CASTERS, SHADOW_CULLED_CASTERS, SHADOW_CASTER_SUBMISSIONS,
        CASCADE_1_CASTER_SUBMISSIONS, CASCADE_2_CASTER_SUBMISSIONS, CASCADE_3_CASTER_SUBMISSIONS, CASCADE_4_CASTER_SUBMISSIONS,
        WORLD_MATRIX_BUILDS, DRAW_CALLS, VERTICES, TRIANGLES, MATERIAL_BINDS, PROPERTY_WRITES, UNIFORMS, SHADER_USE_CALLS,
        UNIFORMS_LIGHTING, UNIFORMS_CAMERA, UNIFORMS_OBJECT, UNIFORMS_MATERIAL, UNIFORMS_OTHER, TEXTURES, GLYPHS,
        UI_TEXT_DRAWS, UI_ITEMS, PICK_CANDIDATES, PICK_SELECTION_CANDIDATES, TASK_COUNT};
    static_assert(ALL.size() <= MAX_METRICS, "Built-in markers must fit the profiler registry.");
}
