using System;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using ReiEditor.Models.EditorApp.EditorProcedures;
using ReiEditor.Models.Resources.Client;
using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Build.Assets;
using ReiEditor.Models.Services.Build.Solution;
using ReiEditor.Models.Services.Logging.Loggers;
using ReiEditor.Models.Services.Assets.Import;
using ReiEditor.Utils.Common;
using ReiEditor.Utils.Common.Procedures;

namespace ReiEditor.Models.Services.Build;

public class BuildService : IBuildService, IAsyncDisposable
{
    public Utils.Common.IObservable<bool> BuildInProgress => _buildInProgress;
    public Utils.Common.IObservable<bool> IsBuildReady => _isBuildReady;

    private bool _discardBuild;

    private readonly Observable<bool> _buildInProgress = new(false);
    private readonly Observable<bool> _isBuildReady = new(false);

    private readonly IResourceService _resourceService;
    private readonly IAssetImporter _assetImporter;
    private readonly IAssetBuilder _assetBuilder;
    private readonly IBuildPreparationService _buildPreparationService;
    private readonly IEditorBuildOutputService _editorBuildOutputService;
    private readonly ISolutionBuilder _solutionBuilder;
    private readonly IProjectBuildStateService _projectBuildStateService;
    private readonly SourceFilesUtility _sourceFilesUtility;
    private readonly ILogger<BuildService> _logger;
    private readonly IEditorProceduresService _editorProceduresService;

    public BuildService(
        IResourceService resourceService,
        IAssetBuilder assetBuilder,
        IBuildPreparationService buildPreparationService,
        ISolutionBuilder solutionBuilder,
        IProjectBuildStateService projectBuildStateService,
        IEditorBuildOutputService editorBuildOutputService,
        ILogger<BuildService> logger,
        IAssetImporter assetImporter,
        SourceFilesUtility sourceFilesUtility,
        IEditorProceduresService editorProceduresService)
    {
        _resourceService = resourceService;
        _assetBuilder = assetBuilder;
        _buildPreparationService = buildPreparationService;
        _solutionBuilder = solutionBuilder;
        _projectBuildStateService = projectBuildStateService;
        _editorBuildOutputService = editorBuildOutputService;
        _logger = logger;
        _assetImporter = assetImporter;
        _sourceFilesUtility = sourceFilesUtility;
        _editorProceduresService = editorProceduresService;
    }

    public async ValueTask DisposeAsync()
    {
        if (!_buildInProgress.Value) return;
        
        _logger.LogWarning("Waiting for build to finish before disposing");
        _discardBuild = true;
        while (_buildInProgress.Value)
        {
            await Task.Delay(10);
        }
    }

    public async Task<bool> BuildProject(
        BuildConfigurationEnum configuration,
        bool forceSolutionRebuild = false,
        bool forceCleanSolutionBuild = false,
        bool forceAssetRebuild = false,
        BuildExecutionContext? buildContext = null,
        bool buildSolution = true,
        bool buildAssets = true,
        Action<AssetBuildProgressInfo>? onAssetBuilding = null,
        CancellationToken cancellationToken = default)
    {
        if (_buildInProgress)
        {
            _logger.LogError("Another build in progress");
            return false;
        }

        Procedure buildProcedure = new(ProcedureTags.BUILD_PROJECT);
        _editorProceduresService.TrackProcedure(buildProcedure);

        var stopwatch = new Stopwatch();
        stopwatch.Start();
        
        var executionContext = buildContext ?? CreateLiveBuildContext(configuration);
        _discardBuild = false;
        _buildInProgress.Value = true;
        _isBuildReady.Value = false;

        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            await _assetImporter.EnsureImported();
            cancellationToken.ThrowIfCancellationRequested();
            if (!_sourceFilesUtility.AreSourceFilesValid) throw new Exception("Cannot build project with source files validation errors");

            await _buildPreparationService.Prepare(cancellationToken);
            cancellationToken.ThrowIfCancellationRequested();

            var buildStateEvaluation = await _projectBuildStateService.CalculateState(configuration, executionContext, buildSolution, buildAssets);
            cancellationToken.ThrowIfCancellationRequested();
            var shouldBuildSolution = buildSolution && (forceSolutionRebuild || buildStateEvaluation.ShouldBuildSolution);
            var shouldBuildAssets = buildAssets && (forceAssetRebuild || buildStateEvaluation.ShouldBuildAssets);

            if (!shouldBuildSolution && !shouldBuildAssets)
            {
                _logger.Log($"Build skipped. {buildStateEvaluation.Reason}");
                _isBuildReady.Value = true;
                buildProcedure.ReportProgress(1);
                return true;
            }

            var totalSteps = 2 + (shouldBuildSolution ? 1 : 0) + (shouldBuildAssets ? 1 : 0);
            var completedSteps = 1;
            buildProcedure.ReportProgress((double)completedSteps / totalSteps);
            _projectBuildStateService.MarkBuildStarted(configuration, executionContext);

            if (shouldBuildSolution)
            {
                await _solutionBuilder.Build(configuration, forceCleanSolutionBuild, executionContext.SolutionOutputDirectory, cancellationToken);
                buildProcedure.ReportProgress((double)++completedSteps / totalSteps);
            }

            if (shouldBuildAssets)
            {
                cancellationToken.ThrowIfCancellationRequested();
                await _assetBuilder.BuildAssets(executionContext, forceAssetRebuild, progress =>
                {
                    var fraction = progress.TotalAssets <= 0 ? 0 : Math.Clamp((double)progress.CurrentAssetIndex / progress.TotalAssets, 0, 1);
                    buildProcedure.ReportProgress((completedSteps + fraction) / totalSteps);
                    onAssetBuilding?.Invoke(progress);
                });
                buildProcedure.ReportProgress((double)++completedSteps / totalSteps);
            }
            cancellationToken.ThrowIfCancellationRequested();
            stopwatch.Stop();

            await _projectBuildStateService.SaveSuccessfulBuild(configuration, executionContext, shouldBuildSolution, shouldBuildAssets);
            cancellationToken.ThrowIfCancellationRequested();

            if (_discardBuild)
            {
                throw new Exception("Build was discarded");
            }
            buildProcedure.ReportProgress(1);
        }
        catch (OperationCanceledException)
        {
            _logger.LogWarning("Build canceled.");
            _projectBuildStateService.MarkBuildFailed(configuration, executionContext);
            _isBuildReady.Value = false;
            _buildInProgress.Value = false;
            return false;
        }
        catch (Exception e)
        {
            _logger.LogError($"Build Failed in {stopwatch.Elapsed.TotalSeconds:.00} seconds.");
            _logger.LogException(e);
            _projectBuildStateService.MarkBuildFailed(configuration, executionContext);
            _isBuildReady.Value = false;
            return false;
        }
        finally
        {
            _buildInProgress.Value = false;
            buildProcedure.Complete();
        }

        _logger.Log($"Build Complete in {stopwatch.Elapsed.TotalSeconds:.00} seconds.");
        _isBuildReady.Value = true;
        return true;
    }

    private BuildExecutionContext CreateLiveBuildContext(BuildConfigurationEnum configuration)
    {
        if (!EditorBuildConfiguration.IsEditor(configuration) || configuration == EditorBuildConfiguration.Current)
            return BuildExecutionContext.CreateLive(_resourceService.GetRootPath());

        var output = _editorBuildOutputService.GetLiveOutput(configuration);
        return new BuildExecutionContext(output.BinDirectoryPath, ClientDllPath: output.ClientDllPath);
    }
}
