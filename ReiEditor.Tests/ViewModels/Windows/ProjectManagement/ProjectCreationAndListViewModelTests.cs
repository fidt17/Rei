using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using Avalonia.VisualTree;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Models.ProjectManagement.Active;
using ReiEditor.Models.ProjectManagement.BookmarkedProjects;
using ReiEditor.Models.ProjectManagement.Creation;
using ReiEditor.Models.ProjectManagement.Deletion;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Windows.Editor.Settings.Commands;
using ReiEditor.ViewModels.Windows.ProjectManagement;
using ReiEditor.ViewModels.Windows.ProjectManagement.Commands;
using ReiEditor.Views.Common;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.ProjectManagement;
using ProjectModel = ReiEditor.Models.ProjectManagement.Project;

namespace ReiEditor.Tests.ViewModels.Windows.ProjectManagement;

/// <summary>Verifies project creation state and bookmarked-project list refresh behavior.</summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "ViewModels")]
public sealed class ProjectCreationAndListViewModelTests : IDisposable
{
    /// <summary>Runs factory callbacks for parameterless or parameterized VM creation.</summary>
    private sealed class TestFactory<T>(Func<object[], T> create) : IFactory<T> where T : class
    {
        public T CreateInstance() => create(Array.Empty<object>());
        public T CreateInstance(params object[] parameters) => create(parameters);
    }

    /// <summary>Supplies controlled project creation and raises normal service outcome events.</summary>
    private sealed class TestProjectCreationService : IProjectCreationService
    {
        public event Action<ProjectModel>? ProjectCreatedEvent;
        public event Action? ProjectCreationFailedEvent;
        public ProjectCreationConfiguration Configuration { get; } = new();
        public ProjectCreationValidator Validator { get; }
        public ProjectModel? Result { get; set; }
        public int CreateCount { get; private set; }

        public TestProjectCreationService()
        {
            Validator = new ProjectCreationValidator(Configuration);
        }

        public Task<ProjectModel?> CreateProject()
        {
            CreateCount++;
            if (Result == null)
            {
                ProjectCreationFailedEvent?.Invoke();
                return Task.FromResult<ProjectModel?>(null);
            }

            ProjectCreatedEvent?.Invoke(Result);
            return Task.FromResult<ProjectModel?>(Result);
        }
    }

    /// <summary>Stores projects and announces each collection mutation.</summary>
    private sealed class TestBookmarkedProjectsService(IEnumerable<ProjectModel>? initial = null) : IBookmarkedProjectsService
    {
        private readonly List<ProjectModel> _projects = initial?.ToList() ?? new List<ProjectModel>();
        public event Action? BookmarkedProjectsCollectionChangedEvent;
        public IEnumerable<ProjectModel> GetBookmarkedProjects() => _projects.ToArray();
        public void AddProject(ProjectModel project)
        {
            _projects.Add(project);
            BookmarkedProjectsCollectionChangedEvent?.Invoke();
        }

        public void RemoveProject(ProjectModel project)
        {
            _projects.Remove(project);
            BookmarkedProjectsCollectionChangedEvent?.Invoke();
        }
    }

    /// <summary>Tracks disposal when project list rebuilds its item VMs.</summary>
    private sealed class TestProjectsListElementViewModel : ProjectsListElementViewModel
    {
        public int DisposeCount { get; private set; }
        public override void Dispose() => DisposeCount++;
    }

    private sealed class TestMainWindowService(Window owner) : IMainWindowService
    {
        public event Action ActivatedEvent { add { } remove { } }
        public event Action DeactivatedEvent { add { } remove { } }
        public Window GetMainWindow() => owner;
        public void ShowMainWindow(Window window) => throw new NotSupportedException();
        public void ShowDialog(Window window) => throw new NotSupportedException();
    }

    private readonly TemporaryDirectory _directory = new();

    /// <summary>Name edits flow into configuration and refresh projected path and validation notifications.</summary>
    [AvaloniaFact]
    public void TestProjectNameEditUpdatesConfigurationPathAndNotifications()
    {
        var creation = new TestProjectCreationService();
        creation.Configuration.ParentDirectoryPath = _directory.RootPath;
        using var vm = new ProjectCreationTabViewModel(null!, creation, new TestBookmarkedProjectsService());

        vm.ProjectName = "Game";

        Assert.Equal("Game", creation.Configuration.ProjectName);
        Assert.Equal(Path.Combine(_directory.RootPath, "Game"), vm.ProjectPath);
        Assert.True(vm.Notifications.ProjectNameValid);
        Assert.True(vm.Notifications.ProjectPathValid);
        Assert.True(vm.CreateProjectCommand.CanExecute(null));
    }

    /// <summary>Successful project creation bookmarks project and clears failure notification.</summary>
    [AvaloniaFact]
    public async Task TestSuccessfulProjectCreationBookmarksResult()
    {
        var result = TestCreateProject("Created");
        var creation = new TestProjectCreationService { Result = result };
        creation.Configuration.ParentDirectoryPath = _directory.RootPath;
        var bookmarks = new TestBookmarkedProjectsService();
        using var vm = new ProjectCreationTabViewModel(null!, creation, bookmarks);
        vm.ProjectName = "Created";
        var executed = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        vm.CreateProjectCommand.ExecutedCommandEvent += resultValue => executed.TrySetResult(resultValue);

        vm.CreateProjectCommand.Execute(null);
        Assert.True(await executed.Task.WaitAsync(TimeSpan.FromSeconds(3)));

        Assert.Same(result, Assert.Single(bookmarks.GetBookmarkedProjects()));
        Assert.False(vm.Notifications.ProjectCreationFailed);
        Assert.Equal(1, creation.CreateCount);
    }

    /// <summary>Failed project creation leaves configuration intact and exposes failure notification.</summary>
    [AvaloniaFact]
    public async Task TestFailedProjectCreationPreservesInputAndReportsFailure()
    {
        var creation = new TestProjectCreationService();
        creation.Configuration.ParentDirectoryPath = _directory.RootPath;
        using var vm = new ProjectCreationTabViewModel(null!, creation, new TestBookmarkedProjectsService());
        vm.ProjectName = "RetryMe";
        var executed = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        vm.CreateProjectCommand.ExecutedCommandEvent += resultValue => executed.TrySetResult(resultValue);

        vm.CreateProjectCommand.Execute(null);
        Assert.False(await executed.Task.WaitAsync(TimeSpan.FromSeconds(3)));

        Assert.Equal("RetryMe", vm.ProjectName);
        Assert.Equal(Path.Combine(_directory.RootPath, "RetryMe"), vm.ProjectPath);
        Assert.True(vm.CreateProjectCommand.CanExecute(null));
    }

    /// <summary>Bookmark mutation rebuilds list and disposes replaced item VMs.</summary>
    [AvaloniaFact]
    public void TestBookmarkedProjectChangeRebuildsAndDisposesOldItems()
    {
        var bookmarks = new TestBookmarkedProjectsService(new[] { TestCreateProject("One") });
        var createdElements = new List<TestProjectsListElementViewModel>();
        var elementFactory = new TestFactory<ProjectsListElementViewModel>(_ =>
        {
            var element = new TestProjectsListElementViewModel();
            createdElements.Add(element);
            return element;
        });
        var openFactory = new TestFactory<OpenProjectCommand>(_ => new OpenProjectCommand(null!, null!, null!, bookmarks));
        using var vm = new ProjectsListTabViewModel(bookmarks, elementFactory, openFactory);
        var firstElement = createdElements.Single();

        bookmarks.AddProject(TestCreateProject("Two"));

        Assert.Equal(2, vm.AvailableProjects.Count);
        Assert.Equal(1, firstElement.DisposeCount);
        Assert.Equal(3, createdElements.Count);
    }

    [AvaloniaFact]
    public void GraphiteProjectWindowKeepsProjectActionsBound()
    {
        var bookmarks = new TestBookmarkedProjectsService();
        var active = new ActiveProjectService(new TestLogger<ActiveProjectService>());
        var settings = new EditorSetupTabValidationTests.TestEditorSettingsService();
        var creation = new TestProjectCreationService();
        creation.Configuration.ParentDirectoryPath = _directory.RootPath;
        var rowFactory = new TestFactory<ProjectsListElementViewModel>(args =>
            new ProjectsListElementViewModel((ProjectModel)args[0], null!, null!, null!, bookmarks, active));
        var openFactory = new TestFactory<OpenProjectCommand>(_ => new OpenProjectCommand(null!, null!, null!, bookmarks));
        using var launcher = new ProjectManagementWindowViewModel(new TestLogger<ProjectManagementWindowViewModel>(),
            new TestFactory<ProjectsListTabViewModel>(_ => new ProjectsListTabViewModel(bookmarks, rowFactory, openFactory)),
            new TestFactory<ProjectCreationTabViewModel>(_ => new ProjectCreationTabViewModel(null!, creation, bookmarks)),
            new TestFactory<EditorSetupTabViewModel>(_ => new EditorSetupTabViewModel(settings,
                new TestFactory<SetEngineLocationCommand>(_ => new SetEngineLocationCommand(null!, settings, null!)),
                new TestFactory<SetMsBuildLocationCommand>(_ => new SetMsBuildLocationCommand(null!, settings, null!)),
                new TestLogger<EditorSetupTabViewModel>())));

        var app = Application.Current!;
        var legacy = new StyleInclude((Uri?)null) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude((Uri?)null) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        var fluent = new FluentTheme();
        var views = new ViewLocator();
        app.Styles.Add(fluent);
        app.Styles.Add(legacy);
        app.Styles.Add(graphite);
        app.DataTemplates.Add(views);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);
        app.Resources.Add("Rei.Font.Heading", FontFamily.Default);

        ProjectManagementWindow? window = null;
        try
        {
            window = new ProjectManagementWindow { DataContext = launcher };
            window.Width = window.MinWidth;
            window.Height = window.MinHeight;
            launcher.OpenProjectsListTab();
            window.Show();
            Dispatcher.UIThread.RunJobs();

            var list = Assert.Single(window.GetVisualDescendants().OfType<ProjectsListTabView>());
            Assert.True(list.GetControl<TextBlock>("EmptyProjectsMessage").IsEffectivelyVisible);
            var create = list.GetControl<Button>("CreateProjectButton");
            Assert.Equal(Color.Parse("#E7E6E2"), Assert.IsAssignableFrom<ISolidColorBrush>(create.Background).Color);
            AssertButtonLabelColor(create, "Create project", "#181818");
            Assert.Same(Assert.IsType<ProjectsListTabViewModel>(launcher.ActiveTab.ViewModel).OpenProjectCommand,
                list.GetControl<Button>("AddExistingButton").Command);

            var undated = TestCreateProject("Undated");
            bookmarks.AddProject(undated);
            var dated = TestCreateProject("Dated");
            File.WriteAllText(dated.ProjectFilePath, "project file");
            var edited = new DateTime(2026, 10, 18);
            dated.SetProjectLastEditTime(edited);
            bookmarks.AddProject(dated);
            Dispatcher.UIThread.RunJobs();
            Assert.False(list.GetControl<TextBlock>("EmptyProjectsMessage").IsVisible);
            var rows = window.GetVisualDescendants().OfType<ProjectsListElementView>().ToArray();
            Assert.Equal(new[] { "—", edited.ToString("d") }, rows.Select(row => row.GetControl<TextBlock>("LastModified").Text));
            var pathTarget = Assert.Single(rows[0].GetVisualDescendants().OfType<StackPanel>(),
                panel => ToolTip.GetTip(panel) is ReiToolTip);
            ToolTip.SetIsOpen(pathTarget, true);
            Dispatcher.UIThread.RunJobs();
            var pathTip = Assert.IsType<ReiToolTip>(ToolTip.GetTip(pathTarget));
            Assert.Equal(undated.ProjectFilePath, pathTip.Content);
            ToolTip.SetIsOpen(pathTarget, false);

            var rowModel = Assert.IsType<ProjectsListElementViewModel>(rows[0].DataContext);
            var actions = rows[0].GetControl<Button>("ContextMenuButton");
            var menu = Assert.IsType<MenuFlyout>(actions.Flyout);
            Click(window, actions);
            Assert.True(menu.IsOpen);
            Assert.Same(rowModel.RevealInFileExplorerCommand, Assert.IsType<MenuItem>(menu.Items[0]).Command);
            Assert.Same(rowModel.DeleteProjectCommand, Assert.IsType<MenuItem>(menu.Items[3]).Command);
            menu.Hide();
            Dispatcher.UIThread.RunJobs();
            Click(window, rows[0].GetControl<Button>("OpenProjectButton"));
            Assert.Same(undated, active.GetActiveProject());

            var datedRowActions = rows[1].GetControl<Button>("ContextMenuButton");
            Click(window, datedRowActions);
            var datedMenu = Assert.IsType<MenuFlyout>(datedRowActions.Flyout);
            Assert.True(datedMenu.IsOpen);
            var remove = Assert.IsType<MenuItem>(datedMenu.Items[1]);
            Assert.Equal("Remove from list", remove.Header);
            Click(Assert.IsAssignableFrom<TopLevel>(TopLevel.GetTopLevel(remove)), remove);
            Assert.Equal(undated, Assert.Single(bookmarks.GetBookmarkedProjects()));
            Assert.Single(window.GetVisualDescendants().OfType<ProjectsListElementView>());
            Assert.Equal("project file", File.ReadAllText(dated.ProjectFilePath));

            var settingsButton = window.GetControl<Button>("SettingsButton");
            Assert.Same(launcher.OpenEditorSetupCommand, settingsButton.Command);
            Assert.True(settingsButton.IsEffectivelyEnabled);
            var tip = Assert.IsType<ReiToolTip>(ToolTip.GetTip(settingsButton));
            ToolTip.SetIsOpen(settingsButton, true);
            Dispatcher.UIThread.RunJobs();
            Assert.True(tip.IsEffectivelyVisible);
            Assert.Equal(Color.Parse("#232323"), Assert.IsAssignableFrom<ISolidColorBrush>(tip.Background).Color);
            Assert.Contains(tip.GetVisualDescendants().OfType<TextBlock>(), label => label.Text == "Editor settings");
            var shortcut = Assert.Single(tip.GetVisualDescendants().OfType<ContentControl>(),
                control => control.Name == "ShortcutCap");
            Assert.False(shortcut.IsVisible);
            tip.Shortcut = "Ctrl+,";
            Dispatcher.UIThread.RunJobs();
            Assert.True(shortcut.IsVisible);
            Assert.Equal("Ctrl+,", shortcut.Content);
            tip.Shortcut = null;
            ToolTip.SetIsOpen(settingsButton, false);
            Click(window, create);
            Assert.False(settingsButton.IsEffectivelyEnabled);
            var form = Assert.Single(window.GetVisualDescendants().OfType<ProjectCreationTabView>());
            AssertButtonLabelColor(form.GetControl<Button>("CreateProjectButton"), "Create project", "#181818");
            form.GetControl<TextBox>("ProjectNameTextBox").Text = "Forest";
            Assert.Equal("Forest", creation.Configuration.ProjectName);
            Click(window, form.GetControl<Button>("CancelCreationButton"));
            Assert.IsType<ProjectsListTabViewModel>(launcher.ActiveTab.ViewModel);
            Assert.True(settingsButton.IsEffectivelyEnabled);

            Click(window, settingsButton);
            var setup = Assert.Single(window.GetVisualDescendants().OfType<EditorSetupTabView>());
            var confirm = setup.GetControl<Button>("ConfirmSetupButton");
            Assert.False(confirm.IsEffectivelyEnabled);
            settings.ConfigurationValid = settings.EngineValid = settings.MsBuildValid = true;
            settings.RaiseConfigurationChanged();
            Assert.True(confirm.IsEffectivelyEnabled);
            AssertButtonLabelColor(confirm, "Confirm", "#181818");
            Click(window, confirm);
            Assert.IsType<ProjectsListTabViewModel>(launcher.ActiveTab.ViewModel);
            Assert.True(settingsButton.IsEffectivelyEnabled);
        }
        finally
        {
            window?.Close();
            launcher.ActiveTab.ViewModel.Dispose();
            app.Resources.Remove("Rei.Font.Heading");
            app.Resources.Remove("Rei.Font.Body");
            app.DataTemplates.Remove(views);
            app.Styles.Remove(graphite);
            app.Styles.Remove(legacy);
            app.Styles.Remove(fluent);
        }
    }

    [AvaloniaFact]
    public async Task GraphiteProjectDeletionRequiresExplicitConfirmation()
    {
        var projectDirectory = Path.Combine(_directory.RootPath, "Test project");
        Directory.CreateDirectory(projectDirectory);
        var project = new ProjectModel();
        project.SetProjectName("Test project");
        project.SetProjectFilePath(Path.Combine(projectDirectory, "Test project.reiproj"));
        File.WriteAllText(project.ProjectFilePath, "temporary project");
        var bookmarks = new TestBookmarkedProjectsService([project]);
        var active = new ActiveProjectService(new TestLogger<ActiveProjectService>());
        var deletion = new ProjectDeletionService(new TestLogger<ProjectDeletionService>());
        var owner = new Window();
        var confirmation = new ProjectDeletionConfirmation(new TestMainWindowService(owner));
        using var vm = new ProjectsListElementViewModel(project, null!, deletion, confirmation, bookmarks, active);

        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude((Uri?)null) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);
        app.Resources.Add("Rei.Font.Heading", FontFamily.Default);
        try
        {
            owner.Show();
            vm.DeleteProjectCommand.Execute(null);
            Dispatcher.UIThread.RunJobs();
            var dialog = Assert.IsType<ReiDestructiveConfirmationDialog>(Assert.Single(owner.OwnedWindows));
            var surface = Assert.IsType<ReiDialogSurface>(dialog.Content);
            Assert.Equal("Delete project?", surface.Heading);
            var body = Assert.IsType<StackPanel>(surface.Body);
            Assert.Contains("permanently deleted from disk", Assert.IsType<TextBlock>(body.Children[0]).Text);
            Assert.Equal(project.ProjectName, Assert.IsType<TextBlock>(body.Children[1]).Text);
            Assert.Equal(projectDirectory, Assert.IsType<SelectableTextBlock>(body.Children[2]).Text);

            var cancel = surface.GetControl<Button>("CancelAction");
            var confirm = surface.GetControl<Button>("ConfirmAction");
            Assert.True(cancel.IsFocused);
            Assert.True(cancel.IsCancel);
            Assert.False(confirm.IsDefault);
            AssertButtonLabelColor(confirm, "Delete project", "#2A1716");
            dialog.KeyPress(Key.Escape, RawInputModifiers.None);
            owner.KeyRelease(Key.Escape, RawInputModifiers.None);
            Dispatcher.UIThread.RunJobs();
            Assert.Empty(owner.OwnedWindows);
            Assert.True(File.Exists(project.ProjectFilePath));
            Assert.Same(project, Assert.Single(bookmarks.GetBookmarkedProjects()));

            vm.DeleteProjectCommand.Execute(null);
            Dispatcher.UIThread.RunJobs();
            dialog = Assert.IsType<ReiDestructiveConfirmationDialog>(Assert.Single(owner.OwnedWindows));
            surface = Assert.IsType<ReiDialogSurface>(dialog.Content);
            Click(dialog, surface.GetControl<Button>("ConfirmAction"));
            for (var attempt = 0; attempt < 10 && bookmarks.GetBookmarkedProjects().Any(); attempt++)
            {
                await Task.Delay(10);
                Dispatcher.UIThread.RunJobs();
            }

            Assert.Empty(owner.OwnedWindows);
            Assert.False(Directory.Exists(projectDirectory));
            Assert.Empty(bookmarks.GetBookmarkedProjects());
        }
        finally
        {
            owner.Close();
            app.Resources.Remove("Rei.Font.Heading");
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }

    private static void AssertButtonLabelColor(Button button, string text, string color)
    {
        var label = Assert.Single(button.GetVisualDescendants().OfType<TextBlock>(), label => label.Text == text);
        Assert.Equal(Color.Parse(color), Assert.IsAssignableFrom<ISolidColorBrush>(label.Foreground).Color);
    }

    private static void Click(TopLevel window, Control target)
    {
        Dispatcher.UIThread.RunJobs();
        var center = new Point(target.Bounds.Width / 2, target.Bounds.Height / 2);
        var point = Assert.IsType<Point>(target.TranslatePoint(center, window));
        window.MouseMove(point);
        window.MouseDown(point, MouseButton.Left);
        window.MouseUp(point, MouseButton.Left);
        Dispatcher.UIThread.RunJobs();
    }

    /// <summary>Creates project metadata rooted inside isolated test directory.</summary>
    private ProjectModel TestCreateProject(string name)
    {
        var project = new ProjectModel();
        project.SetProjectName(name);
        project.SetProjectFilePath(_directory.GetPath($"{name}.reiproj"));
        return project;
    }

    /// <summary>Deletes isolated project paths.</summary>
    public void Dispose() => _directory.Dispose();
}
