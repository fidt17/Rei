using ReiEditor.Utils.Common.Procedures;
using ReiEditor.Models.ProjectManagement.Active;
using ReiEditor.Models.Services.Assets.Meta;
using ReiEditor.Models.EditorApp.EditorProcedures;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Build;
using ReiEditor.Models.Services.Build.Assets;
using ReiEditor.Models.Services.Build.Solution;
using ReiEditor.Models.Services.Engine.Settings;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.TestDoubles;

namespace ReiEditor.Tests.Models.Services.Build;

/// <summary>Verifies build orchestration, stage selection, failures and cancellation using controlled managed dependencies.</summary>
[Trait("Category", "FileSystem")]
[Trait("Area", "Build")]
public sealed class BuildServiceTests
{
    private sealed class TestEngineSettingsProvider(string root) : IEngineSettingsProvider
    {
        public string GetEnginePath() => root;
        public Task InitializeAsync() => throw new NotSupportedException();
        public string GetEngineDebugIncludeDir() => root;
        public string GetEngineReleaseIncludeDir() => root;
        public string GetEngineSourceIncludes() => root;
        public string GetEngineResourcesDir() => throw new NotSupportedException();
        public string GetEngineBehavioursDir() => throw new NotSupportedException();
        public string GetEngineVersion() => "test";
    }

    // One recorder captures ordering across the pipeline interfaces; each interface has only its test-required members enabled.
    private sealed class TestPipeline : IBuildPreparationService, ISolutionBuilder, IAssetBuilder, IProjectBuildStateService
    {
        public List<string> Calls { get; } = new();
        public Func<string, Task> OnStage { get; set; } = _ => Task.CompletedTask;
        public ProjectBuildState Evaluation { get; set; } = new(true, true, "changed");
        public (BuildConfigurationEnum Configuration, bool Clean, string? Output, CancellationToken Cancellation)? SolutionRequest { get; private set; }
        public (BuildExecutionContext Context, bool Force, Action<AssetBuildProgressInfo>? Progress)? AssetRequest { get; private set; }
        public List<(BuildConfigurationEnum Configuration, BuildExecutionContext Context, bool Solution, bool Assets)> Evaluations { get; } = new();
        public List<(BuildConfigurationEnum Configuration, BuildExecutionContext Context, bool Solution, bool Assets)> Saves { get; } = new();
        public List<(BuildConfigurationEnum Configuration, BuildExecutionContext Context)> Failures { get; } = new();
        public Task Stage(string stage) { Calls.Add(stage); return OnStage(stage); }
        public Task Prepare(CancellationToken cancellationToken) => Stage("prepare");
        public Task Build(BuildConfigurationEnum configuration, bool cleanBuild = false, string? outputDirectory = null, CancellationToken cancellationToken = default)
        {
            SolutionRequest = (configuration, cleanBuild, outputDirectory, cancellationToken);
            return Stage("solution");
        }
        public Task BuildAssets(BuildExecutionContext buildContext, bool forceRebuild = false, Action<AssetBuildProgressInfo>? onAssetBuilding = null)
        {
            AssetRequest = (buildContext, forceRebuild, onAssetBuilding);
            return Stage("assets");
        }
        public async Task<ProjectBuildState> CalculateState(BuildConfigurationEnum configuration, BuildExecutionContext buildContext, bool buildSolution, bool buildAssets)
        {
            Evaluations.Add((configuration, buildContext, buildSolution, buildAssets));
            await Stage("evaluate");
            return Evaluation;
        }
        public void MarkBuildStarted(BuildConfigurationEnum configuration, BuildExecutionContext buildContext) => Calls.Add("started");
        public void MarkBuildFailed(BuildConfigurationEnum configuration, BuildExecutionContext buildContext)
        {
            Calls.Add("failed");
            Failures.Add((configuration, buildContext));
        }
        public Task SaveSuccessfulBuild(BuildConfigurationEnum configuration, BuildExecutionContext buildContext, bool buildSolution, bool buildAssets)
        {
            Saves.Add((configuration, buildContext, buildSolution, buildAssets));
            return Stage("persist");
        }
    }

    private sealed class TestContext : IAsyncDisposable
    {
        public TemporaryProjectFixture Project { get; } = new();
        public TestPipeline Pipeline { get; } = new();
        public EditorProceduresService Procedures { get; } = new();
        public TestLogger<BuildService> Logger { get; } = new();
        public BuildService Service { get; }

        public TestContext(bool validSources = true, bool persistBuildState = false)
        {
            var engine = Project.Directory.GetPath("EngineSources");
            Directory.CreateDirectory(engine);
            Directory.CreateDirectory(Project.Resources.GetScriptsPath());
            var sources = new SourceFilesUtility(Project.Resources, new TestEngineSettingsProvider(engine), new TestLogger<SourceFilesUtility>());
            if (validSources) sources.ProcessFiles();
            var importer = new TestAssetImporter
            {
                OnImport = async () => { await Pipeline.Stage("import"); return new List<AssetInfo>(); }
            };
            IProjectBuildStateService stateService = Pipeline;
            var active = new ActiveProjectService(new TestLogger<ActiveProjectService>());
            active.OpenProject(Project.Project);
            var output = new EditorBuildOutputService(active);
            if (persistBuildState)
            {
                var live = output.GetLiveOutput();
                Directory.CreateDirectory(live.ClientOutputDirectoryPath);
                Directory.CreateDirectory(live.ResourcesDirectoryPath);
                File.WriteAllText(live.ClientDllPath, "client");
                foreach (var name in new[] { "Rei.dll", "Rei.lib", "assimp-vc143-mt.dll" })
                    File.WriteAllText(Path.Combine(engine, name), name);
                foreach (var name in new[] { "Rei.dll", "assimp-vc143-mt.dll" })
                    File.WriteAllText(Path.Combine(live.ClientOutputDirectoryPath, name), name);
                foreach (var name in new[] { "assets.bin", "map.bin" })
                    File.WriteAllText(Path.Combine(live.ResourcesDirectoryPath, name), name);
                File.WriteAllText(Project.Resources.GetScriptsPath("State.cpp"), "AAAA");
                var assetPath = Project.Resources.GetProjectPath("tracked.mat");
                File.WriteAllText(assetPath, "AAAA");
                var assets = new AssetRegistry(new TestLogger<AssetRegistry>());
                assets.RegisterNewAssets(new[] { new AssetInfo(new AssetMeta("tracked"), assetPath) });
                stateService = new ProjectBuildStateService(Project.Resources, assets, new TestEngineSettingsProvider(engine), output, new TestLogger<ProjectBuildStateService>());
            }
            Service = new(Project.Resources, Pipeline, Pipeline, Pipeline, stateService, output, Logger, importer, sources, Procedures);
        }

        public async ValueTask DisposeAsync()
        {
            await Service.DisposeAsync();
            Project.Dispose();
        }
    }

    /// <summary>Real persisted input snapshots drive orchestration and become clean after selected stages finish.</summary>
    [Theory]
    [InlineData(false, false)]
    [InlineData(true, false)]
    [InlineData(false, true)]
    [InlineData(true, true)]
    public async Task PersistedInputsSelectActualStages(bool changeSource, bool changeAsset)
    {
        await using var context = new TestContext(persistBuildState: true);
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        if (changeSource) await File.WriteAllTextAsync(context.Project.Resources.GetScriptsPath("State.cpp"), "BBBB");
        if (changeAsset) await File.WriteAllTextAsync(context.Project.Resources.GetProjectPath("tracked.mat"), "BBBB");
        context.Pipeline.Calls.Clear();

        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        Assert.Equal(changeSource, context.Pipeline.Calls.Contains("solution"));
        Assert.Equal(changeAsset, context.Pipeline.Calls.Contains("assets"));
        context.Pipeline.Calls.Clear();
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        Assert.DoesNotContain("solution", context.Pipeline.Calls);
        Assert.DoesNotContain("assets", context.Pipeline.Calls);
    }

    /// <summary>A source-only build must not mark an asset edit made during compilation as already built.</summary>
    [Fact]
    public async Task SourceOnlyBuildPreservesPendingAssetChange()
    {
        await using var context = new TestContext(persistBuildState: true);
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        await File.WriteAllTextAsync(context.Project.Resources.GetScriptsPath("State.cpp"), "BBBB");
        context.Pipeline.OnStage = stage => stage == "solution"
            ? File.WriteAllTextAsync(context.Project.Resources.GetProjectPath("tracked.mat"), "BBBB")
            : Task.CompletedTask;
        context.Pipeline.Calls.Clear();
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        Assert.Contains("solution", context.Pipeline.Calls);
        Assert.DoesNotContain("assets", context.Pipeline.Calls);

        context.Pipeline.Calls.Clear();
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        Assert.DoesNotContain("solution", context.Pipeline.Calls);
        Assert.Contains("assets", context.Pipeline.Calls);
    }

    /// <summary>Successful build forwards context and flags, awaits each stage, persists success and resets procedure state.</summary>
    [Fact]
    public async Task SuccessfulBuildForwardsInputsAndPublishesReadyState()
    {
        await using var context = new TestContext();
        var execution = new BuildExecutionContext(context.Project.Directory.GetPath("Output"), context.Project.Directory.GetPath("Client"));
        using var cancellation = new CancellationTokenSource();
        Action<AssetBuildProgressInfo> progress = _ => { };
        var changes = new List<bool>();
        context.Service.BuildInProgress.Subscribe(changes.Add, invoke: false);

        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, true, true, true, execution, true, true, progress, cancellation.Token));

        Assert.Equal(new[] { "import", "prepare", "evaluate", "started", "solution", "assets", "persist" }, context.Pipeline.Calls);
        var solution = context.Pipeline.SolutionRequest!.Value;
        Assert.Equal((BuildConfigurationEnum.EditorRelease, true, execution.SolutionOutputDirectory, cancellation.Token), solution);
        var assets = context.Pipeline.AssetRequest!.Value;
        Assert.Same(execution, assets.Context);
        Assert.True(assets.Force);
        Assert.Equal((BuildConfigurationEnum.EditorRelease, execution, true, true), Assert.Single(context.Pipeline.Saves));
        Assert.True(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
        Assert.Equal(new[] { true, false }, changes);
    }

    /// <summary>Stage masks and evaluated changes select only required work; force cannot override disabled stages.</summary>
    [Theory]
    [InlineData(true, true, true, false, false, true, false)]
    [InlineData(true, true, false, true, false, false, true)]
    [InlineData(true, true, false, false, true, true, true)]
    [InlineData(false, true, true, true, true, false, true)]
    [InlineData(true, false, true, true, true, true, false)]
    [InlineData(false, false, true, true, true, false, false)]
    public async Task SelectsRequiredStages(bool buildSolution, bool buildAssets, bool dirtySolution, bool dirtyAssets, bool force, bool expectedSolution, bool expectedAssets)
    {
        await using var context = new TestContext();
        context.Pipeline.Evaluation = new(dirtySolution, dirtyAssets, "test selection");

        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, forceSolutionRebuild: force, forceAssetRebuild: force, buildSolution: buildSolution, buildAssets: buildAssets));

        Assert.Equal(expectedSolution, context.Pipeline.Calls.Contains("solution"));
        Assert.Equal(expectedAssets, context.Pipeline.Calls.Contains("assets"));
        var evaluation = Assert.Single(context.Pipeline.Evaluations);
        Assert.Equal(buildSolution, evaluation.Solution);
        Assert.Equal(buildAssets, evaluation.Assets);
        Assert.Equal(Path.Combine(context.Project.Directory.RootPath, "bin"), evaluation.Context.BuildFolder);
        Assert.Equal(expectedSolution || expectedAssets, context.Pipeline.Calls.Contains("persist"));
        if (expectedSolution || expectedAssets)
        {
            var saved = Assert.Single(context.Pipeline.Saves);
            Assert.Equal((expectedSolution, expectedAssets), (saved.Solution, saved.Assets));
        }
        else
        {
            Assert.Empty(context.Pipeline.Saves);
        }
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>An up-to-date build prepares and evaluates but invokes no compiler, asset builder or success persistence.</summary>
    [Fact]
    public async Task UpToDateBuildSkipsWorkAndBecomesReady()
    {
        await using var context = new TestContext();
        context.Pipeline.Evaluation = new(false, false, "unchanged");

        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));

        Assert.Equal(new[] { "import", "prepare", "evaluate" }, context.Pipeline.Calls);
        Assert.True(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>Invalid source definitions prevent preparation and compilation and mark the build failed.</summary>
    [Fact]
    public async Task InvalidSourcesStopBeforePreparation()
    {
        await using var context = new TestContext(validSources: false);

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));

        Assert.Equal(new[] { "import", "failed" }, context.Pipeline.Calls);
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>Every asynchronous stage failure stops subsequent work, releases state and permits a successful retry.</summary>
    [Theory]
    [InlineData("import")]
    [InlineData("prepare")]
    [InlineData("evaluate")]
    [InlineData("solution")]
    [InlineData("assets")]
    [InlineData("persist")]
    public async Task FailedStageResetsStateAndAllowsRetry(string failedStage)
    {
        await using var context = new TestContext();
        var failure = new IOException("controlled " + failedStage + " failure");
        context.Pipeline.OnStage = stage => stage == failedStage ? Task.FromException(failure) : Task.CompletedTask;

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));

        Assert.Equal(failedStage, context.Pipeline.Calls[^2]);
        Assert.Equal("failed", context.Pipeline.Calls[^1]);
        Assert.Single(context.Pipeline.Failures);
        Assert.Contains(context.Logger.Entries, entry => ReferenceEquals(entry.Exception, failure));
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
        context.Pipeline.OnStage = _ => Task.CompletedTask;
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
    }

    /// <summary>A pre-canceled build does not import assets or invoke build stages and releases its procedure.</summary>
    [Fact]
    public async Task PreCanceledBuildDoesNoWork()
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        cancellation.Cancel();

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, cancellationToken: cancellation.Token));

        Assert.Equal(new[] { "failed" }, context.Pipeline.Calls);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>Cancellation at a stage boundary stops later work, prevents success persistence and releases build state.</summary>
    [Theory]
    [InlineData("import")]
    [InlineData("prepare")]
    [InlineData("evaluate")]
    [InlineData("solution")]
    [InlineData("assets")]
    public async Task CancellationDuringStagePreventsSuccess(string canceledStage)
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        context.Pipeline.OnStage = stage => { if (stage == canceledStage) cancellation.Cancel(); return Task.CompletedTask; };
        var finishes = 0;
        context.Procedures.ProcedureFinishedEvent += _ => finishes++;

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, cancellationToken: cancellation.Token));

        Assert.Empty(context.Pipeline.Saves);
        Assert.Equal(canceledStage, context.Pipeline.Calls[^2]);
        Assert.Equal("failed", context.Pipeline.Calls[^1]);
        Assert.Single(context.Pipeline.Failures);
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
        Assert.Equal(1, finishes);
    }

    /// <summary>An unchanged build canceled during preparation or evaluation cannot report a successful skip.</summary>
    [Theory]
    [InlineData("prepare")]
    [InlineData("evaluate")]
    public async Task CanceledUpToDateBuildDoesNotBecomeReady(string canceledStage)
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        context.Pipeline.Evaluation = new(false, false, "unchanged");
        context.Pipeline.OnStage = stage => { if (stage == canceledStage) cancellation.Cancel(); return Task.CompletedTask; };

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, cancellationToken: cancellation.Token));

        Assert.Equal(canceledStage, context.Pipeline.Calls[^2]);
        Assert.Equal("failed", context.Pipeline.Calls[^1]);
        Assert.DoesNotContain("started", context.Pipeline.Calls);
        Assert.Empty(context.Pipeline.Saves);
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>Solution-only cancellation is observed before persistence even when the assets stage is disabled.</summary>
    [Fact]
    public async Task CanceledSolutionOnlyBuildDoesNotPersistSuccess()
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        context.Pipeline.OnStage = stage => { if (stage == "solution") cancellation.Cancel(); return Task.CompletedTask; };

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, buildAssets: false, cancellationToken: cancellation.Token));

        Assert.DoesNotContain("assets", context.Pipeline.Calls);
        Assert.Empty(context.Pipeline.Saves);
        Assert.Single(context.Pipeline.Failures);
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>Cancellation during success persistence marks the result failed and permits a fresh successful retry.</summary>
    [Fact]
    public async Task CancellationDuringPersistenceInvalidatesResultAndAllowsRetry()
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        context.Pipeline.OnStage = stage => { if (stage == "persist") cancellation.Cancel(); return Task.CompletedTask; };

        Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, cancellationToken: cancellation.Token));

        var save = Assert.Single(context.Pipeline.Saves);
        var failure = Assert.Single(context.Pipeline.Failures);
        Assert.Equal(save.Configuration, failure.Configuration);
        Assert.Same(save.Context, failure.Context);
        Assert.Equal(new[] { "persist", "failed" }, context.Pipeline.Calls.TakeLast(2));
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);

        context.Pipeline.OnStage = _ => Task.CompletedTask;
        Assert.True(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
        Assert.True(context.Service.IsBuildReady.Value);
        Assert.Equal(2, context.Pipeline.Saves.Count);
        Assert.Single(context.Pipeline.Failures);
    }

    /// <summary>Cancellation waits for the non-cancellable asset task to finish before releasing the procedure and reporting failure.</summary>
    [Fact]
    public async Task CancellationDuringPendingAssetsAwaitsCleanup()
    {
        await using var context = new TestContext();
        using var cancellation = new CancellationTokenSource();
        var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        context.Pipeline.OnStage = stage => stage == "assets" ? gate.Task : Task.CompletedTask;
        var pending = context.Service.BuildProject(BuildConfigurationEnum.EditorRelease, cancellationToken: cancellation.Token);
        try
        {
            Assert.Equal("assets", context.Pipeline.Calls.Last());
            cancellation.Cancel();
            Assert.False(pending.IsCompleted);
            Assert.True(context.Service.BuildInProgress.Value);
            Assert.Single(context.Procedures.ActiveProcedures);
            Assert.Empty(context.Pipeline.Saves);
        }
        finally
        {
            gate.TrySetResult();
            await pending.WaitAsync(TimeSpan.FromSeconds(5));
        }

        Assert.False(await pending);
        Assert.Empty(context.Pipeline.Saves);
        Assert.Single(context.Pipeline.Failures);
        Assert.False(context.Service.IsBuildReady.Value);
        Assert.False(context.Service.BuildInProgress.Value);
        Assert.Empty(context.Procedures.ActiveProcedures);
    }

    /// <summary>An in-flight build rejects reentry and keeps its procedure active until controlled work finishes.</summary>
    [Fact]
    public async Task RejectsConcurrentBuildWithoutStartingAnotherPipeline()
    {
        await using var context = new TestContext();
        var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        context.Pipeline.OnStage = stage => stage == "solution" ? gate.Task : Task.CompletedTask;
        var build = context.Service.BuildProject(BuildConfigurationEnum.EditorRelease);
        try
        {
            Assert.False(build.IsCompleted);
            Assert.True(context.Service.BuildInProgress.Value);
            Assert.Equal(ProcedureTags.BUILD_PROJECT, Assert.Single(context.Procedures.ActiveProcedures).Name);
            var calls = context.Pipeline.Calls.ToArray();
            Assert.False(await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease));
            Assert.Equal(calls, context.Pipeline.Calls);
            gate.SetResult();
            Assert.True(await build.WaitAsync(TimeSpan.FromSeconds(5)));
        }
        finally
        {
            gate.TrySetResult();
            await build.WaitAsync(TimeSpan.FromSeconds(5));
        }
    }

    /// <summary>Disposal waits for controlled build completion and discards the result instead of exposing it as ready.</summary>
    [Fact]
    public async Task DisposalDiscardsInFlightBuild()
    {
        await using var context = new TestContext();
        var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        context.Pipeline.OnStage = stage => stage == "solution" ? gate.Task : Task.CompletedTask;
        var build = context.Service.BuildProject(BuildConfigurationEnum.EditorRelease);
        var disposal = context.Service.DisposeAsync().AsTask();
        try
        {
            Assert.False(disposal.IsCompleted);
            gate.SetResult();
            Assert.False(await build.WaitAsync(TimeSpan.FromSeconds(5)));
            await disposal.WaitAsync(TimeSpan.FromSeconds(5));
            Assert.False(context.Service.IsBuildReady.Value);
            Assert.Empty(context.Procedures.ActiveProcedures);
        }
        finally
        {
            gate.TrySetResult();
            await build.WaitAsync(TimeSpan.FromSeconds(5));
            await disposal.WaitAsync(TimeSpan.FromSeconds(5));
        }
    }

    /// <summary>Asset counts advance one build procedure; persistence failure never reports successful completion.</summary>
    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task BuildProgressCoversAssetsAndStopsBelowOneOnFailure(bool failPersistence)
    {
        await using var context = new TestContext();
        var values = new List<double>();
        var callers = new List<int>();
        IProcedure? tracked = null;
        context.Procedures.ProcedureStartedEvent += procedure => tracked = procedure;
        context.Procedures.ProcedureProgressChangedEvent += procedure => values.Add(procedure.Progress!.Value);
        context.Pipeline.OnStage = stage =>
        {
            if (stage == "assets")
            {
                Assert.Single(context.Procedures.ActiveProcedures);
                var callback = context.Pipeline.AssetRequest!.Value.Progress!;
                callback(new AssetBuildProgressInfo(1, 4, "a"));
                var before = tracked!.Progress;
                callback(new AssetBuildProgressInfo(3, 4, "b"));
                Assert.True(tracked.Progress > before);
                Assert.True(tracked.Progress < 1);
            }
            if (stage == "persist" && failPersistence) throw new InvalidOperationException("persist failed");
            return Task.CompletedTask;
        };
        var success = await context.Service.BuildProject(BuildConfigurationEnum.EditorRelease,
            onAssetBuilding: progress => callers.Add(progress.CurrentAssetIndex));
        Assert.Equal(!failPersistence, success);
        Assert.Equal(new[] { 1, 3 }, callers);
        Assert.NotNull(tracked);
        Assert.True(tracked.Finished);
        Assert.Empty(context.Procedures.ActiveProcedures);
        Assert.Equal(values.OrderBy(value => value), values);
        Assert.Equal(!failPersistence, tracked.Progress == 1);
    }
}
