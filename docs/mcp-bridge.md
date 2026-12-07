# ReiEditor MCP bridge

Local MCP server embedded in ReiEditor. Tools inspect the current session and use the same services as Editor UI for scene edits, asset operations, build and Play/Stop.

## Connection

ReiEditor must be running. Transport is Streamable HTTP; clients reconnect without owning the Editor process.

| Setting | Value |
| --- | --- |
| MCP endpoint | `http://127.0.0.1:18777/mcp` |
| Health endpoint | `http://127.0.0.1:18777/health` |
| `REI_MCP_ENABLED` | `true` by default; `false` disables server. |
| `REI_MCP_PORT` | `18777` by default; valid range `1..65535`. |

Bind address and paths are fixed. Host headers accept only `127.0.0.1` and `localhost`; CORS is disabled. Loopback access has no client authentication.

```powershell
codex mcp add rei-editor --url http://127.0.0.1:18777/mcp
```

Reconnect client after changing MCP registration. Restart Editor after rebuilding its assemblies or the native DLL.

Optional launch variables: `REI_EDITOR_STORAGE` isolates Editor preferences; `REI_STARTUP_PROJECT` opens an absolute `.rei` path after window initialization.

## Session and errors

Call `rei_editor_get_state` first:

| Status | Meaning |
| --- | --- |
| `project_management` | Server is available; no project session attached. |
| `project_loading` | Project session exists; current scene is not ready. |
| `ready` | Current project, scene, engine and automation state are available. |

Transport is stateless; tools read the current Editor session on each request. Closing the project detaches the session and cancels its active automation operation. Host startup failure is logged; Editor continues without MCP.

Inputs are validated before mutation. Expected failures become MCP errors in `code: message` form, for example `entity_not_found`, `asset_not_found`, `operation_in_progress` or `capture_unavailable`. Internal exception details are not exposed. Runtime inspection also returns explicit availability statuses, described below.

## Tools

Parameter names below match MCP input schema. `—` means no parameters. Results use structured JSON except `capture_frame`, which returns metadata and PNG content.

### Editor commands

| Tool | Parameters | Result / effect |
| --- | --- | --- |
| `rei_editor_get_command_state` | — | Read-only `isBusy`, `canUndo`, `canRedo` from the shared Editor command service. No native runtime inspection. |
| `rei_editor_undo` | — | Undo one applicable recorded command; returns updated command state. No Save. |
| `rei_editor_redo` | — | Redo one applicable recorded command; returns updated command state. No Save. |

Rename from Hierarchy, Inspector and MCP uses the same `EditorCommandService`. Hierarchy confirms with Enter; Inspector's existing ReiTextBox commits on Enter/focus loss. Ctrl+Z / Ctrl+Y use the service outside text editing, including the native Editor viewport; focused text fields retain their own draft Undo. Supported Editor commands and committed native gizmo changes share the same ordered history.

History is scoped to the open Editor project, not to a scene. Each entry decides its own eligibility; changing scenes does not discard unrelated history. Rename rejects Play/startup, replaced/missing entities and conflicting names. Closing the project or restarting Editor releases history. `command_in_progress`, `undo_unavailable`, `redo_unavailable`, `undo_failed`, `redo_failed`, `rename_failed` distinguish failures. Undo/Redo are not idempotent: each call traverses one entry. After an uncertain transport result, inspect Editor/native values before retrying. Save/persistence is separate from in-memory Undo/Redo.

### Scene

| Tool | Parameters | Result / effect |
| --- | --- | --- |
| `rei_editor_get_state` | — | Project, scene, engine, import/build flags and active operation. |
| `rei_editor_open_scene` | `scene` | Scene asset ID or path relative to Project directory. Returns `open_scene` operation ID. Uses current Editor data and native SceneManager; no save, project build, engine/window/DLL restart. Requires running engine without startup/build/save/import. Native loading failure leaves Editor and engine empty; another scene can then be opened. |
| `rei_editor_get_selection_state` | `source` | Independent entity ID set from `editor` or native `runtime`. Status: `ok`, `engine_unavailable`, `read_failed`. Unavailable: `selectedIds=null`; empty selection: `[]`. No loading, save, or Editor fallback. |
| `rei_editor_set_entity_selection` | `entityIds` | Replaces selection through Editor SelectionService; `[]` clears it. Validates all IDs before mutation, removes duplicates, keeps first ID as primary. Returns Editor selection; read runtime separately to verify sync. No scene save. |
| `rei_editor_set_entity_parent` | `entityId`, `parentId`, `order` | Moves through Editor EntityManagementService; `parentId=0` means root. Requires running engine; validates entity IDs, non-negative insertion index and parent cycles. Returns accepted request; runtime result must be read independently. No scene save. |
| `rei_editor_list_entities` | — | Hierarchy in display order: entity/parent ids, order, depth and attached behaviours. |
| `rei_editor_get_entity` | `entityId` | Behaviour property names, types and JSON-compatible values. |
| `rei_editor_rename_entity` | `entityId`, `newName` | Renames entity. Name must be non-empty, at most 128 characters. |
| `rei_editor_add_behaviour` | `entityId`, `behaviourName` | Adds registered type. Already attached: unchanged success. |
| `rei_editor_delete_behaviour` | `entityId`, `behaviourName` | Removes a registered type through the Inspector command. Returns `changed` and updated Editor entity details. An absent component returns unchanged success. Edit mode records Undo/Redo. Play mode changes the running scene until Stop. Does not save. |
| `rei_editor_set_behaviour_property` | `entityId`, `behaviourName`, `propertyName`, `value` | Changes one serialized property. |

Deletion reports `behaviour_required` when another component requires the target, `command_in_progress` when the command service is busy, or `delete_behaviour_failed` when removal fails. Verify native effects independently from the returned Editor state.

### Assets

| Tool | Parameters | Result / effect |
| --- | --- | --- |
| `rei_editor_select_asset` | `assetId` | Selects asset in Project/Monitor; returns `assetId`, `assetName`, `monitorSupported`. Monitor loading may finish asynchronously. |
| `rei_editor_get_asset_state` | `assetId`, `source` | Independent Editor or native runtime snapshot; see inspection rules below. |
| `rei_editor_set_material_property` | `materialAssetId`, `propertyName`, `value` | Changes one supported shader uniform and validates texture references. Confirmed edits use Editor Undo/Redo in Edit mode. |
| `rei_editor_list_data_asset_types` | — | Available types, stable numeric type ids and serialized property schemas. |
| `rei_editor_list_data_assets` | — | Instances with asset ids, native type ids, type names and project-relative paths. |
| `rei_editor_create_data_asset` | `typeName`, `projectPath` | Creates registered type at path relative to Project directory, ending in `.asset`. Existing file: `asset_already_exists`. |
| `rei_editor_get_data_asset` | `assetId` | Type, path, property names/types and JSON-compatible values. |
| `rei_editor_set_data_asset_property` | `assetId`, `propertyName`, `value` | Changes one serialized property and updates the loaded native instance. Top-level booleans, enums, strings, numeric fields, `Vector2`, `Vector3`, `Color`, `AssetRef`, and lists of scalars or references use Editor Undo/Redo in Edit mode. Supply the updated array for a list edit. A one-field patch for a nested number or string also uses Undo/Redo. Clear an asset reference with `{"Id":""}`. |

### Lifecycle and operations

| Tool | Parameters | Result / effect |
| --- | --- | --- |
| `rei_editor_save_project` | — | Synchronizes scene from engine and saves dirty project assets. |
| `rei_editor_refresh_assets` | — | Starts asset reimport, metadata and behaviour/shader registry refresh; returns operation. |
| `rei_editor_start_build` | Build options below | Starts project solution and/or asset build; returns operation. |
| `rei_editor_start_playmode` | — | Saves, performs an incremental build using the active editor configuration and starts Play; returns operation. |
| `rei_editor_stop_playmode` | — | Stops Play and restores Editor mode through existing lifecycle; returns operation. |
| `rei_editor_get_operation` | `operationId` | Status, progress, message, timestamps, log count and safe error. |
| `rei_editor_cancel_operation` | `operationId` | Requests cooperative cancellation. |
| `rei_editor_get_logs` | `operationId=null`, `minimumLevel="debug"`, `limit=100` | Console snapshot or retained operation logs. Levels: `debug`, `info`, `warning`, `error`; limit `1..500`. |
| `rei_editor_send_input` | `events` | 1-128 native viewport events, one per engine frame. Types: `move`, `button_down`, `button_up`, `key_down`, `key_up`, `scroll`, `wait`. Fields: `type`, `x=0`, `y=0`, `code=0`. Pointer coordinates are capture-frame pixels from top-left, converted for DPI; scroll uses offsets. Mouse codes: 0 left, 1 right, 2 middle. Keys: GLFW (W=87, Z=90, Y=89, LeftShift=340, LeftControl=341). Key-down/up support chords. Held inputs are released at sequence end, source replacement, shutdown, and timeout cleanup. |
| `rei_editor_drag_pointer` | `fromX`, `fromY`, `toX`, `toY` | Left-button drag: move, down, eight interpolated moves, up. Same native input service as `send_input`; hit testing and gizmo commit run normally. No direct Transform edits or Save. |
| `rei_editor_capture_frame` | — | Final engine frame after post-processing, UI and debug overlay. Returns `image/png` and `width`, `height`, `capturedAtUtc`, `engineMode`. No disk file is created. |

Viewport input is Editor-mode only and synthetic: it does not move the OS cursor or exercise Windows focus/capture, Avalonia text fields, or Hierarchy drag/drop. Results contain `status=completed` and `eventCount`, meaning delivery through native Input, not proof of a scene change. Inspect independent native state, Editor state, and history. Automatic release may commit a partial drag after failure. Errors: `invalid_input`, `input_unsupported` (rebuild project DLL), `engine_unavailable`, `input_unavailable`, `input_busy`, `input_timeout`, `input_failed`. Calls are non-idempotent; never retry uncertain input blindly. Cancellation waits for the bounded native call to finish cleanup; native timeout is 10 seconds. Coordinates outside the viewport are rejected before applying any events. Do not interleave calls with user input or lifecycle operations.

### CPU profiling

| Tool | Parameters | Result / effect |
| --- | --- | --- |
| `rei_editor_get_profiling_snapshot` | `source="runtime"`, `view="recent"`, `expectedSessionId=null`, `limit=256` | Copies completed-frame native CPU aggregates. Views: `recent`, `last_capture`; limit `1..256`. Does not enable recording. |
| `rei_editor_start_profiling_capture` | `frameCount` | Requests `1..3600` frames; returns status and session/capture ids. No scene/asset edits or save. |

Annotations: read tools are read-only. Mutations are idempotent except `create_data_asset`, `set_entity_parent`, `open_scene`, `start_profiling_capture`, `undo`, `redo`, `send_input` and `drag_pointer`. `capture_frame` is read-only but non-idempotent. `save_project`, `refresh_assets`, `start_build`, and `send_input` (can invoke Delete/Ctrl+D shortcuts) are marked destructive. All tools have `OpenWorld=false`.

## Property writes and persistence

Use entity ids from `list_entities`, registered type names from type lists, and exact property names from inspection. Material properties use supported shader uniform names.

`value` is JSON-compatible. Custom values accept partial objects: omitted fields retain current values. Asset references use `{"Id":"asset-guid"}`; incompatible referenced types are rejected.

Scene and property edits require explicit `save_project` to persist. Loaded DataAssets update in place; unloaded DataAsset edits need save/reimport before initial native loading. Play-mode DataAsset writes are session-only: after Stop, repeat them in Editor mode and save.

Save is rejected during Play, build, another save or an active automation operation.

## Asset inspection

`get_asset_state` requires `source="editor"` or `"runtime"` and returns `assetId`, `source`, `status`, `values`.

- `editor`: supports DataAsset and Material; may populate Editor asset cache.
- `runtime`: reads native memory without loading assets or falling back to Editor values.

Statuses: `loaded`, `unloaded`, `unsupported`, `engine_unavailable`, `read_failed`, `too_large`. Unknown asset ids produce `asset_not_found`; invalid source produces `invalid_source`. Asset selection can additionally fail with `selection_failed`.

Snapshots represent memory, not disk. Native snapshots are limited to 16 MiB. DataAsset values use plain serialized field names; native snapshots also retain `REI_TYPE` metadata. Compare floating-point values with tolerance; runtime values can change between calls.

## Build options

| Parameter | Default | Meaning |
| --- | --- | --- |
| `configuration` | `null` (active editor configuration, EditorRelease by default) | `debug`, `editor_debug`, `release` or `editor_release`. |
| `forceSolutionRebuild` | `false` | Ignore solution build cache. |
| `forceCleanSolutionBuild` | `false` | Clean solution outputs; implies forced rebuild. |
| `forceAssetRebuild` | `false` | Ignore asset build cache. |
| `buildSolution` | `true` | Compile project solution. |
| `buildAssets` | `true` | Build project assets. |

At least one of `buildSolution` / `buildAssets` must be enabled. Clean solution build requires `buildSolution=true`.

## Async operations

Open-scene, refresh, build and Play/Stop return an operation id immediately. Poll `get_operation` until terminal status:

```text
queued -> running -> succeeded | failed | canceled
```

Scene-open, asset-refresh and build progress follows the same procedures as the status bar, as a fraction from 0 to 1. Progress counts completed work/stages, not elapsed time; unknown stages can hold the last value. Procedure updates reserve 1 for the operation result.

Only one conflicting automation operation can run per Editor session. Last 20 completed operations remain available; each retains up to 1000 log records independently of console clearing.

Cancellation is cooperative: non-cancelable import phases finish first; build propagates cancellation to supported phases. Canceled Play startup schedules engine stop if startup already began.

Typical sequence: check `ready` and no active operation → edit/refresh and await completion → set properties and save → start Play and await completion → capture/read logs → stop Play and await completion. Separate build is optional because start Play already builds.

## Profiling results

Read statuses: `ok`, `engine_unavailable`, `disabled`, `no_samples`, `session_changed`, `unsupported`, `read_failed`. Missing export in the loaded project DLL returns `unsupported`. Invalid inputs produce `invalid_source`, `invalid_view`, `invalid_session_id`, `invalid_limit` or `invalid_frame_count`.

`recent` contains up to 120 frames in a tumbling window. Disabled recording can retain earlier data with status `disabled`. Completed `last_capture` remains readable with status `ok`. `limit` truncates returned metrics, not collection.

Capture starts at the next engine frame boundary. Start returns `queued` with `sessionId` / `captureId`; another request during queued/recording returns `busy` and preserves existing capture. Read `last_capture` for `captureState` (`idle`, `queued`, `recording`, `complete`, `cancelled`), `targetFrames` and `completedFrames`. Results publish after the full preceding frame interval is known.

Stop cancels unfinished capture and destroys its session. Editor-mode restart or DLL reload creates a new session; old captures are not retained. Session/capture ids are decimal strings. Pass returned `sessionId` as `expectedSessionId` to detect session changes.

Times measure CPU wall time, including waits, not GPU time. `durationMs`, `averageFrameMs`, `maxFrameMs` and `fps` use full frame-start intervals. Scope inclusive time includes children; exclusive time subtracts direct children. Scope `maxCallMs` measures one call; scope `maxFrameMs` measures its per-frame inclusive sum. Check `sampleFrames`, `invalidFrames`, `completeData`: invalid frames advance capture but contribute no metric samples; averages use valid sample frames.

Draw counters describe engine submissions, excluding ImGui and direct project GL calls outside Rei helpers. Submitted vertices count references multiplied by instances; triangles count submitted topology, not visible pixels. UI glyphs count quads; text draws count batches. Property writes count setter attempts; uniform uploads count actual calls.

Render breakdown adds Outline.Pass, Geometry, Lighting.Apply, ObjectData, Mesh.Submit, Helpers, Output and Outline.Composite scopes under the existing render scopes. Geometry aggregates both sorting-order ranges (or the override-material geometry pass); ObjectData covers world/model matrix preparation and matrix uploads in scene and outline geometry. Helpers aggregates grid, light visualizers, custom modules, gizmos and BVH visualization. Mesh.Submit covers Mesh::Render, not every direct GL submission. Existing UI and Material.Bind scopes remain nested; compare exclusive times or sibling inclusive times without summing parents twice.

Shader.UseCalls counts calls through Shader::Use, including repeated calls with the same program; it does not count actual program changes or direct GL calls outside Shader. UniformUploads.Lighting/Camera/Object/Material/Other partition the existing total by the active upload operation, not ownership or whether values changed. Lighting tags light application; Camera/Object tag projection/view and model in SetViewMatrices; Material tags material binding uploads; Other covers remaining Shader setters. Counters increment after the glUniform call, exclude inactive locations, and phase scopes restore the previous tag on exit. Every completed valid frame's phase sum equals UniformUploads.

Picking.Selection measures the fresh Editor scene-selection query on an eligible left mouse press; its saved candidate is applied on release. Picking.SelectionCandidates counts actual selection-collider intersection checks and also contributes to Picking.Candidates. Continuous Picking.3D and Picking.UI scopes remain separate for generic listeners, UI and gizmo hover. Idle frames and held-button drags do not run the scene-selection query; fewer idle checks do not prove lower click latency.

To compare captures: keep scene/camera/mode/resolution and build settings fixed, warm up, start capture, then poll `last_capture` with expected session id until complete. Validate capture id and `completeData`; avoid builds, frame captures and frequent polling during collection.

## Bridge maintenance

Request path: MCP host → typed tools → `IReiEditorGateway` → UI dispatcher → current session/business services. Long conflicting mutations use the operation coordinator.

When adding a tool:

1. Define narrow contracts and gateway capability; reuse the existing Editor service.
2. Validate inputs, readiness and lifecycle; return safe errors and accurate tool annotations.
3. Add transport/contract tests. Native synchronization requires independent real-engine reads and separate persistence checks.
4. Update this document with parameters, outputs, effects and failures.

Tool definitions: [ReiEditorMcpTools.cs](../ReiEditor.Mcp/Tools/ReiEditorMcpTools.cs). Output schemas: [Contracts](../ReiEditor.Mcp/Contracts). Transport tests run against loopback Kestrel on an ephemeral port:

```powershell
dotnet test ReiEditor.Mcp.Tests/ReiEditor.Mcp.Tests.csproj -c Debug -p:Platform=x64
```

Real-engine prerequisites and commands: [Rei.EngineIntegration.Tests](../Rei.EngineIntegration.Tests/README.md).
