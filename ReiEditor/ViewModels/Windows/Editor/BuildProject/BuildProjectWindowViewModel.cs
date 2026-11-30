using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using MsBox.Avalonia;
using MsBox.Avalonia.Enums;
using ReiEditor.Models.EditorApp.ProjectBuildWindow;
using ReiEditor.Models.Services.Build;
using ReiEditor.Models.Services.Build.ProjectBuild;
using ReiEditor.Models.Services.FileSystem;
using ReiEditor.Utils;
using ReiEditor.ViewModels.Common;
using ReactiveUI;

namespace ReiEditor.ViewModels.Windows.Editor.BuildProject;

public class BuildProjectWindowViewModel : BaseViewModel
{
    public sealed record BuildSummary(string OutputPath, TimeSpan Duration, long? PackageSizeBytes)
    {
        public string DurationText => $"{(int)Duration.TotalMinutes}:{Duration.Seconds:00}";
        public string SizeText => PackageSizeBytes is long bytes ? FileSizeFormatter.FormatBytes(bytes) : "Unavailable";
    }

    public RelayCommand OpenOutputFolderCommand { get; }
    public RelayCommand BuildCommand { get; }
    public RelayCommand CancelCommand { get; }
    public RelayCommand SelectOutputPathCommand { get; }
    public RelayCommand SelectIconPathCommand { get; }
    public RelayCommand SelectDebugConfigurationCommand { get; }
    public RelayCommand SelectReleaseConfigurationCommand { get; }

    private readonly IProjectBuildService _projectBuildService;
    private readonly IProjectBuildWindowService _windowService;
    private readonly ProjectBuildOutputPathUtility _outputPathUtility;
    private readonly IStorageProvider _storageProvider;

    private CancellationTokenSource? _buildCancellationTokenSource;
    private DispatcherTimer? _elapsedTimer;
    private readonly Stopwatch _buildClock = new();
    private readonly IFileExplorerProvider _fileExplorer;
    private bool _isPreparingBuild;
    private bool _isDisposed;

    private BuildSummary? _completedBuild;
    public BuildSummary? CompletedBuild
    {
        get => _completedBuild;
        private set
        {
            if (!SetField(ref _completedBuild, value)) return;
            OpenOutputFolderCommand.InvokeCanExecuteChanged();
        }
    }

    private string _outputPath = string.Empty;
    public string OutputPath
    {
        get => _outputPath;
        set => SetField(ref _outputPath, value);
    }

    private string _iconPath = string.Empty;
    public string IconPath
    {
        get => _iconPath;
        set => SetField(ref _iconPath, value);
    }

    private bool _showConsole = true;
    public bool ShowConsole
    {
        get => _showConsole;
        set => SetField(ref _showConsole, value);
    }

    private BuildConfigurationEnum _selectedConfiguration = BuildConfigurationEnum.Release;
    public BuildConfigurationEnum SelectedConfiguration
    {
        get => _selectedConfiguration;
        set
        {
            if (!SetField(ref _selectedConfiguration, value)) return;
            OutputPath = _outputPathUtility.GetDefaultPackageOutputPath(value);
            this.RaisePropertyChanged(nameof(IsDebugSelected));
            this.RaisePropertyChanged(nameof(IsReleaseSelected));
        }
    }

    private bool _isBuildInProgress;
    public bool IsBuildInProgress
    {
        get => _isBuildInProgress;
        private set
        {
            if (!SetField(ref _isBuildInProgress, value)) return;
            BuildCommand.InvokeCanExecuteChanged();
        }
    }

    private bool _isCancelRequested;
    public bool IsCancelRequested
    {
        get => _isCancelRequested;
        private set => SetField(ref _isCancelRequested, value);
    }

    private string _progressStatus = string.Empty;
    public string ProgressStatus
    {
        get => _progressStatus;
        private set => SetField(ref _progressStatus, value);
    }

    private double _progressValue;
    public double ProgressValue
    {
        get => _progressValue;
        private set => SetField(ref _progressValue, value);
    }

    private string _elapsedTimeText = "00:00";
    public string ElapsedTimeText
    {
        get => _elapsedTimeText;
        private set => SetField(ref _elapsedTimeText, value);
    }

    private string _errorText = string.Empty;
    public string ErrorText
    {
        get => _errorText;
        private set => SetField(ref _errorText, value);
    }

    public bool IsDebugSelected => SelectedConfiguration == BuildConfigurationEnum.Debug;

    public bool IsReleaseSelected => SelectedConfiguration == BuildConfigurationEnum.Release;

#pragma warning disable CS8618
    public BuildProjectWindowViewModel() { }
#pragma warning restore CS8618

    public BuildProjectWindowViewModel(
        IProjectBuildService projectBuildService,
        IProjectBuildWindowService windowService,
        ProjectBuildOutputPathUtility outputPathUtility,
        IStorageProvider storageProvider,
        IFileExplorerProvider fileExplorer)
    {
        _projectBuildService = projectBuildService;
        _windowService = windowService;
        _outputPathUtility = outputPathUtility;
        _storageProvider = storageProvider;
        _fileExplorer = fileExplorer;

        OutputPath = _outputPathUtility.GetDefaultPackageOutputPath(SelectedConfiguration);

        BuildCommand = new RelayCommand(StartBuildAsync, CanStartBuild);
        OpenOutputFolderCommand = new RelayCommand(OpenOutputFolder, () => CompletedBuild != null);
        CancelCommand = new RelayCommand(CancelOrClose);
        SelectOutputPathCommand = new RelayCommand(SelectOutputPathAsync);
        SelectIconPathCommand = new RelayCommand(SelectIconPathAsync);
        SelectDebugConfigurationCommand = new RelayCommand(SelectDebugConfiguration);
        SelectReleaseConfigurationCommand = new RelayCommand(SelectReleaseConfiguration);
    }

    public override void Dispose()
    {
        _isDisposed = true;
        base.Dispose();
        StopElapsedTimer();
        _buildCancellationTokenSource?.Dispose();
        _buildCancellationTokenSource = null;
    }

    private bool CanStartBuild() => !_isDisposed && !_isPreparingBuild && !IsBuildInProgress && CompletedBuild == null;

    private async void StartBuildAsync()
    {
        if (!CanStartBuild()) return;
        ErrorText = string.Empty;
        if (string.IsNullOrWhiteSpace(OutputPath))
        {
            ErrorText = "Output path is required.";
            return;
        }

        _isPreparingBuild = true;
        BuildCommand.InvokeCanExecuteChanged();
        try
        {
            var request = new ProjectBuildRequest(SelectedConfiguration, Path.GetFullPath(OutputPath), ShowConsole, IconPath);
            if (!await ConfirmOutputDirectoryDeletionAsync(request.OutputPath) || _isDisposed) return;

            using var cancellation = new CancellationTokenSource();
            _buildCancellationTokenSource = cancellation;
            IsCancelRequested = false;
            ProgressStatus = "Starting build...";
            ProgressValue = 0;
            IsBuildInProgress = true;
            StartElapsedTimer();

            var (result, summary) = await Task.Run(async () =>
            {
                var outcome = await _projectBuildService.BuildAsync(request, progress => Dispatcher.UIThread.Post(() =>
                {
                    if (_buildCancellationTokenSource != cancellation || IsCancelRequested || CompletedBuild != null) return;
                    ProgressStatus = progress.Status;
                    ProgressValue = progress.ProgressValue;
                }), cancellation.Token);
                return (outcome, outcome.IsSuccess
                    ? new BuildSummary(request.OutputPath, _buildClock.Elapsed, ReadPackageSize(request.OutputPath))
                    : null);
            }, cancellation.Token);

            if (summary != null)
            {
                CompletedBuild = summary;
                ProgressValue = 1;
                ProgressStatus = "Build complete";
            }
            else
            {
                ErrorText = result.ErrorMessage;
                ProgressStatus = result.IsCancelled ? "Build canceled" : "Build failed";
            }
        }
        catch (OperationCanceledException)
        {
            ErrorText = "Build canceled.";
            ProgressStatus = "Build canceled";
        }
        catch (Exception e)
        {
            ErrorText = e.Message;
            ProgressStatus = "Build failed";
        }
        finally
        {
            StopElapsedTimer();
            _buildCancellationTokenSource = null;
            IsCancelRequested = false;
            _isPreparingBuild = false;
            if (IsBuildInProgress) IsBuildInProgress = false;
            else BuildCommand.InvokeCanExecuteChanged();
        }
    }

    private static long? ReadPackageSize(string outputPath)
    {
        try
        {
            return new DirectoryInfo(outputPath).EnumerateFiles("*", new EnumerationOptions
            {
                RecurseSubdirectories = true,
                AttributesToSkip = FileAttributes.ReparsePoint,
                IgnoreInaccessible = false,
            }).Sum(file => file.Length);
        }
        catch (IOException)
        {
            return null;
        }
        catch (UnauthorizedAccessException)
        {
            return null;
        }
    }

    private void OpenOutputFolder()
    {
        if (CompletedBuild is not { } summary) return;
        if (!Directory.Exists(summary.OutputPath))
        {
            ErrorText = "Output folder is no longer available.";
            return;
        }

        ErrorText = string.Empty;
        _fileExplorer.OpenDirectory(summary.OutputPath);
    }

    private void CancelOrClose()
    {
        if (!IsBuildInProgress)
        {
            _windowService.CloseWindow();
            return;
        }

        if (IsCancelRequested) return;
        IsCancelRequested = true;
        ProgressStatus = "Cancel requested. Waiting for current step to finish...";
        _buildCancellationTokenSource?.Cancel();
    }

    private async void SelectOutputPathAsync()
    {
        if (IsBuildInProgress) return;

        var folders = await _storageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions
        {
            Title = "Select build output folder",
            AllowMultiple = false,
        });

        if (folders.Count == 0) return;
        var path = folders[0].Path.LocalPath;
        if (string.IsNullOrWhiteSpace(path)) return;
        OutputPath = Path.GetFullPath(path);
    }

    private async void SelectIconPathAsync()
    {
        if (IsBuildInProgress) return;

        var files = await _storageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
        {
            Title = "Select .ico file",
            AllowMultiple = false,
            FileTypeFilter = new[] { FileExtensions.GetFilePicker(".ico") },
        });

        if (files.Count == 0) return;
        var path = files[0].Path.LocalPath;
        if (string.IsNullOrWhiteSpace(path)) return;
        IconPath = Path.GetFullPath(path);
    }

    private void SelectDebugConfiguration()
    {
        SelectedConfiguration = BuildConfigurationEnum.Debug;
    }

    private void SelectReleaseConfiguration()
    {
        SelectedConfiguration = BuildConfigurationEnum.Release;
    }

    private async Task<bool> ConfirmOutputDirectoryDeletionAsync(string fullOutputPath)
    {
        if (!Directory.Exists(fullOutputPath)) return true;
        if (!Directory.EnumerateFileSystemEntries(fullOutputPath).Any()) return true;

        var prompt = MessageBoxManager.GetMessageBoxStandard(
            "Output Folder",
            "Output folder is not empty. Delete all contents and continue?",
            ButtonEnum.YesNo);
        var result = await prompt.ShowAsync();
        if (result == ButtonResult.Yes) return true;

        ErrorText = "Build canceled. Select an empty output folder or confirm deletion.";
        return false;
    }

    private void StartElapsedTimer()
    {
        _buildClock.Restart();
        ElapsedTimeText = "00:00";
        _elapsedTimer?.Stop();
        _elapsedTimer = new DispatcherTimer
        {
            Interval = TimeSpan.FromMilliseconds(200),
        };
        _elapsedTimer.Tick += (_, _) =>
        {
            var elapsed = _buildClock.Elapsed;
            ElapsedTimeText = $"{(int)elapsed.TotalMinutes:00}:{elapsed.Seconds:00}";
        };
        _elapsedTimer.Start();
    }

    private void StopElapsedTimer()
    {
        if (_elapsedTimer == null) return;
        _buildClock.Stop();
        _elapsedTimer.Stop();
        _elapsedTimer = null;
    }
}
