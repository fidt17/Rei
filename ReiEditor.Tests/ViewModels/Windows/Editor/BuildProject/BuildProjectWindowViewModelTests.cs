using Avalonia;
using Avalonia.Controls;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Headless.XUnit;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Threading;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Models.EditorApp.ProjectBuildWindow;
using ReiEditor.Models.ProjectManagement;
using ReiEditor.Models.ProjectManagement.Active;
using ReiEditor.Models.Services.Build;
using ReiEditor.Models.Services.Build.ProjectBuild;
using ReiEditor.Models.Services.FileSystem;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Windows.Editor.BuildProject;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.Editor.BuildProject;
using ProjectModel = ReiEditor.Models.ProjectManagement.Project;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.BuildProject;

/// <summary>Verifies build form state, progress, outcomes, and cancellation using a controlled build.</summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "ViewModels")]
public sealed class BuildProjectWindowViewModelTests : IDisposable
{
    /// <summary>Provides fixed active project for default output path calculation.</summary>
    private sealed class TestActiveProjectService(ProjectModel project) : IActiveProjectService
    {
        public event Action<ProjectModel>? ActiveProjectChangedEvent;
        public ProjectModel GetActiveProject() => project;
        public void OpenProject(ProjectModel value) => ActiveProjectChangedEvent?.Invoke(value);
    }

    /// <summary>Records window close requests.</summary>
    private sealed class TestProjectBuildWindowService : IProjectBuildWindowService
    {
        public ReiEditor.Utils.Common.IObservable<bool> IsOpened { get; } = new ReiEditor.Utils.Common.Observable<bool>(false);
        public int CloseCount { get; private set; }
        public void OpenWindow() { }
        public void CloseWindow() => CloseCount++;
        public Task<bool> ConfirmOutputDirectoryDeletion(string fullOutputPath) => throw new InvalidOperationException("Unexpected cleanup prompt.");
    }

    private sealed class TestMainWindowService(Window owner) : IMainWindowService
    {
        public event Action ActivatedEvent { add { } remove { } }
        public event Action DeactivatedEvent { add { } remove { } }
        public Window GetMainWindow() => owner;
        public void ShowMainWindow(Window window) => throw new NotSupportedException();
        public void ShowDialog(Window window) => window.ShowDialog(owner);
    }

    private sealed class TestBuildWindowFactory(Func<BuildProjectWindowViewModel> create) : IFactory<BuildProjectWindowViewModel>
    {
        public BuildProjectWindowViewModel CreateInstance() => create();
        public BuildProjectWindowViewModel CreateInstance(params object[] parameters) => throw new NotSupportedException();
    }

    /// <summary>Holds a build until test selects success, failure, or cancellation.</summary>
    private sealed class TestProjectBuildService : IProjectBuildService
    {
        private readonly TaskCompletionSource<ProjectBuildResult> _completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource _started = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public ProjectBuildRequest Request { get; private set; }
        public Action<ProjectBuildProgress>? ProgressCallback { get; private set; }
        public int CancellationCount { get; private set; }
        public Task Started => _started.Task;

        public Task<ProjectBuildResult> BuildAsync(ProjectBuildRequest request, Action<ProjectBuildProgress> progressCallback, CancellationToken cancellationToken)
        {
            Request = request;
            ProgressCallback = progressCallback;
            cancellationToken.Register(() =>
            {
                CancellationCount++;
                _completion.TrySetCanceled(cancellationToken);
            });
            _started.TrySetResult();
            return _completion.Task;
        }

        public void Complete(ProjectBuildResult result) => _completion.TrySetResult(result);
        public void Fail(Exception exception) => _completion.TrySetException(exception);
    }

    private sealed class TestFileExplorer : IFileExplorerProvider
    {
        public List<string> OpenedDirectories { get; } = new();
        public void OpenDirectory(string directoryPath) => OpenedDirectories.Add(directoryPath);
        public void OpenAndSelect(string path) => throw new NotSupportedException();
    }

    private readonly TemporaryProjectFixture _project = new();
    private readonly TestFileExplorer _explorer = new();

    /// <summary>Build progress stays in the footer, then switches to actual package stats and optional folder reveal.</summary>
    [AvaloniaFact]
    public async Task TestSuccessfulBuildTracksRequestProgressAndCommandAvailability()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);
        vm.SelectedConfiguration = BuildConfigurationEnum.Debug;
        vm.ShowConsole = false;
        vm.IconPath = "game.ico";

        var styles = Application.Current!.Styles;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/"))
        {
            Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml"),
        };
        styles.Add(fluent);
        styles.Add(graphite);
        var view = new BuildProjectWindowView { DataContext = vm };
        view.Resources.Add("Rei.Font.Body", FontFamily.Default);
        view.Resources.Add("Rei.Font.Mono", FontFamily.Default);

        try
        {
            view.Show();
            Dispatcher.UIThread.RunJobs();
            var form = view.GetControl<StackPanel>("BuildForm");
            var progress = view.GetControl<Border>("BuildProgress");
            var success = view.GetControl<StackPanel>("BuildSuccess");
            var open = view.GetControl<Button>("OpenOutputFolder");
            Assert.True(form.IsEffectivelyVisible);
            Assert.False(progress.IsEffectivelyVisible);
            Assert.False(success.IsEffectivelyVisible);
            Assert.False(open.IsEffectivelyVisible);

            view.GetControl<Button>("StartBuild").Command!.Execute(null);
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));

            Assert.True(vm.IsBuildInProgress);
            Assert.True(progress.IsEffectivelyVisible);
            Assert.True(view.GetControl<ContentControl>("BuildSpinner").IsEffectivelyVisible);
            Assert.False(form.IsEffectivelyEnabled);
            Assert.False(vm.BuildCommand.CanExecute(null));
            Assert.Equal(BuildConfigurationEnum.Debug, build.Request.Configuration);
            Assert.Equal(vm.OutputPath, build.Request.OutputPath);
            Assert.False(build.Request.ShowConsole);
            Assert.Equal("game.ico", build.Request.IconPath);

            build.ProgressCallback?.Invoke(new ProjectBuildProgress("Packaging", 2, 4));
            await Dispatcher.UIThread.InvokeAsync(() => { });
            Assert.Equal("Packaging", vm.ProgressStatus);
            Assert.Equal(0.5, vm.ProgressValue);

            var builtPath = build.Request.OutputPath;
            Directory.CreateDirectory(Path.Combine(builtPath, "Resources"));
            File.WriteAllBytes(Path.Combine(builtPath, "Game.exe"), new byte[1000]);
            File.WriteAllBytes(Path.Combine(builtPath, "Resources", "assets.bin"), new byte[536]);
            vm.OutputPath = Path.Combine(builtPath, "Different");
            var idle = TestWaitForIdleAsync(vm);
            build.Complete(new ProjectBuildResult(true, false, string.Empty));
            await idle;
            Dispatcher.UIThread.RunJobs();

            Assert.False(vm.BuildCommand.CanExecute(null));
            Assert.False(progress.IsEffectivelyVisible);
            Assert.False(form.IsEffectivelyVisible);
            Assert.True(success.IsEffectivelyVisible);
            Assert.True(open.IsEffectivelyVisible);
            Assert.Equal(builtPath, view.GetControl<SelectableTextBlock>("CompletedOutputPath").Text);
            var summary = Assert.IsType<BuildProjectWindowViewModel.BuildSummary>(vm.CompletedBuild);
            Assert.Equal(1536L, summary.PackageSizeBytes);
            Assert.True(summary.Duration > TimeSpan.Zero);
            Assert.Empty(_explorer.OpenedDirectories);
            Assert.Equal(0, window.CloseCount);
            Assert.Empty(vm.ErrorText);

            open.Command!.Execute(null);
            Assert.Equal(builtPath, Assert.Single(_explorer.OpenedDirectories));
            view.GetControl<Button>("Done").Command!.Execute(null);
            Assert.Equal(1, window.CloseCount);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
            view.Close();
            styles.Remove(graphite);
            styles.Remove(fluent);
        }
    }

    [AvaloniaFact]
    public async Task TestUnavailablePackageSizeKeepsSuccessfulResult()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);
        vm.OutputPath = Path.Combine(vm.OutputPath, "missing");

        vm.BuildCommand.Execute(null);
        try
        {
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));
            var idle = TestWaitForIdleAsync(vm);
            build.Complete(new ProjectBuildResult(true, false, string.Empty));
            await idle;

            Assert.Equal("Unavailable", vm.CompletedBuild?.SizeText);
            Assert.Empty(vm.ErrorText);
            vm.OpenOutputFolderCommand.Execute(null);
            Assert.Empty(_explorer.OpenedDirectories);
            Assert.Equal("Output folder is no longer available.", vm.ErrorText);
            Assert.NotNull(vm.CompletedBuild);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
        }
    }

    [AvaloniaFact]
    public async Task NonEmptyOutputFolderRequiresExplicitConfirmationBeforeBuild()
    {
        var build = new TestProjectBuildService();
        var owner = new Window();
        BuildProjectWindowViewModel vm = null!;
        var window = new ProjectBuildWindowService(new TestBuildWindowFactory(() => vm), new TestMainWindowService(owner),
            new TestLogger<ProjectBuildWindowService>());
        vm = TestCreateViewModel(build, window);
        var outputPath = Path.GetFullPath(vm.OutputPath);
        var markerFile = Path.Combine(outputPath, "previous-build.txt");
        Directory.CreateDirectory(outputPath);
        File.WriteAllText(markerFile, "previous build");

        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/"))
        {
            Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml"),
        };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);
        app.Resources.Add("Rei.Font.Mono", FontFamily.Default);
        app.Resources.Add("Rei.Font.Heading", FontFamily.Default);
        try
        {
            owner.Show();
            window.OpenWindow();
            var buildView = Assert.IsType<BuildProjectWindowView>(Assert.Single(owner.OwnedWindows));
            vm.BuildCommand.Execute(null);
            vm.BuildCommand.Execute(null);
            Dispatcher.UIThread.RunJobs();

            var dialog = Assert.IsType<ReiConfirmationDialog>(Assert.Single(buildView.OwnedWindows));
            var surface = Assert.IsType<ReiDialogSurface>(dialog.Content);
            Assert.Equal("Clear output folder?", surface.Heading);
            Assert.Equal(outputPath, Assert.IsType<SelectableTextBlock>(Assert.IsType<StackPanel>(surface.Body).Children[2]).Text);
            Assert.True(surface.GetControl<Button>("CancelAction").IsFocused);
            Assert.False(surface.GetControl<Button>("ConfirmAction").IsDefault);
            Assert.False(build.Started.IsCompleted);

            dialog.KeyPress(Key.Escape, RawInputModifiers.None);
            buildView.KeyRelease(Key.Escape, RawInputModifiers.None);
            await Dispatcher.UIThread.InvokeAsync(() => { }, DispatcherPriority.Background);
            Assert.Empty(buildView.OwnedWindows);
            Assert.True(vm.BuildCommand.CanExecute(null));
            Assert.False(build.Started.IsCompleted);
            Assert.Equal("previous build", File.ReadAllText(markerFile));

            vm.BuildCommand.Execute(null);
            Dispatcher.UIThread.RunJobs();
            dialog = Assert.IsType<ReiConfirmationDialog>(Assert.Single(buildView.OwnedWindows));
            surface = Assert.IsType<ReiDialogSurface>(dialog.Content);
            var confirm = surface.GetControl<Button>("ConfirmAction");
            Assert.Equal("Clear and build", confirm.Content);
            confirm.Command!.Execute(null);
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));
            Assert.Equal(outputPath, build.Request.OutputPath);
            Assert.Empty(buildView.OwnedWindows);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
            owner.Close();
            app.Resources.Remove("Rei.Font.Heading");
            app.Resources.Remove("Rei.Font.Mono");
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }

    /// <summary>Failed result restores idle state, keeps window open, and exposes service error.</summary>
    [AvaloniaFact]
    public async Task TestFailedBuildRestoresIdleStateAndDisplaysError()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);
        vm.BuildCommand.Execute(null);
        try
        {
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));

            var idle = TestWaitForIdleAsync(vm);
            build.Complete(new ProjectBuildResult(false, false, "Link failed"));
            await idle;

            Assert.Equal("Link failed", vm.ErrorText);
            Assert.Equal("Build failed", vm.ProgressStatus);
            Assert.False(vm.IsCancelRequested);
            Assert.Equal(0, window.CloseCount);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
        }
    }

    /// <summary>Thrown build exception restores idle state and exposes exception message.</summary>
    [AvaloniaFact]
    public async Task TestBuildExceptionRestoresIdleStateAndDisplaysMessage()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);
        vm.BuildCommand.Execute(null);
        try
        {
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));

            var idle = TestWaitForIdleAsync(vm);
            build.Fail(new InvalidOperationException("Build service unavailable"));
            await idle;

            Assert.Equal("Build service unavailable", vm.ErrorText);
            Assert.Equal("Build failed", vm.ProgressStatus);
            Assert.True(vm.BuildCommand.CanExecute(null));
            Assert.Equal(0, window.CloseCount);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
        }
    }

    /// <summary>Repeated cancel requests signal one token cancellation and finish in canceled state.</summary>
    [AvaloniaFact]
    public async Task TestCancelSignalsBuildOnceAndRestoresIdleState()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);
        vm.BuildCommand.Execute(null);
        try
        {
            await build.Started.WaitAsync(TimeSpan.FromSeconds(3));

            var idle = TestWaitForIdleAsync(vm);
            vm.CancelCommand.Execute(null);
            vm.CancelCommand.Execute(null);
            await idle;

            Assert.Equal(1, build.CancellationCount);
            Assert.False(vm.IsCancelRequested);
            Assert.Equal("Build canceled", vm.ProgressStatus);
            Assert.Equal("Build canceled.", vm.ErrorText);
            Assert.Equal(0, window.CloseCount);
        }
        finally
        {
            await TestFinishBuildAsync(build, vm);
        }
    }

    /// <summary>Idle cancel acts as close without starting a build.</summary>
    [AvaloniaFact]
    public void TestCancelWhileIdleClosesWindow()
    {
        var build = new TestProjectBuildService();
        var window = new TestProjectBuildWindowService();
        using var vm = TestCreateViewModel(build, window);

        vm.CancelCommand.Execute(null);

        Assert.Equal(1, window.CloseCount);
        Assert.False(build.Started.IsCompleted);
    }

    /// <summary>Creates build form with isolated project paths and no platform picker use.</summary>
    private BuildProjectWindowViewModel TestCreateViewModel(TestProjectBuildService build, IProjectBuildWindowService window)
    {
        var outputPaths = new ProjectBuildOutputPathUtility(new TestActiveProjectService(_project.Project), _project.Resources);
        return new BuildProjectWindowViewModel(build, window, outputPaths, null!, _explorer);
    }

    /// <summary>Waits for build VM to publish terminal idle state without timing polls.</summary>
    private static async Task TestWaitForIdleAsync(BuildProjectWindowViewModel vm)
    {
        if (!vm.IsBuildInProgress) return;
        var idle = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        void HandlePropertyChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs args)
        {
            if (args.PropertyName == nameof(BuildProjectWindowViewModel.IsBuildInProgress) && !vm.IsBuildInProgress)
            {
                idle.TrySetResult();
            }
        }

        vm.PropertyChanged += HandlePropertyChanged;
        try
        {
            if (!vm.IsBuildInProgress) return;
            await idle.Task.WaitAsync(TimeSpan.FromSeconds(3));
        }
        finally
        {
            vm.PropertyChanged -= HandlePropertyChanged;
        }
    }

    /// <summary>Releases a controlled build and waits until async-void command cleanup completes.</summary>
    private static async Task TestFinishBuildAsync(TestProjectBuildService build, BuildProjectWindowViewModel vm)
    {
        build.Complete(new ProjectBuildResult(false, true, "Test cleanup"));
        if (vm.IsBuildInProgress) await TestWaitForIdleAsync(vm);
    }

    /// <summary>Deletes isolated project directory.</summary>
    public void Dispose() => _project.Dispose();
}
