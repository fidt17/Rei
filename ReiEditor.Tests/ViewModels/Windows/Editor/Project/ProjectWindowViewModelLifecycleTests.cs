using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.VisualTree;
using ReiEditor.ViewModels.Windows.Editor.Project.Assets;
using ReiEditor.ViewModels.Windows.Editor.Project.Directories;
using ReiEditor.Views.Controls.SearchField;
using ReiEditor.Views.Windows.Editor.Project;
using ReiEditor.Views.Windows.Editor.Project.Assets;
using ReiEditor.Views.Windows.Editor.Project.Directories;
using Avalonia.Headless.XUnit;
using Avalonia.Threading;
using ReiEditor.Models.EditorApp.Refresh;
using ReiEditor.Models.EditorApp.Selection;
using ReiEditor.Models.Resources.Client;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Meta;
using ReiEditor.Models.Services.Assets.Search;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.ViewModels.Windows.Editor.Project;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Project;

/// <summary>
/// Verifies project window refresh rebuilding and event detachment during disposal.
/// </summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "Project")]
public sealed class ProjectWindowViewModelLifecycleTests : IDisposable
{
    private sealed class TestResourceService(string projectPath) : IResourceService
    {
        public string GetRootPath(params string[] path) => Path.Combine(new[] { projectPath }.Concat(path).ToArray());
        public string GetProjectPath(params string[] path) => Path.Combine(new[] { projectPath }.Concat(path).ToArray());
        public string GetScriptsPath(params string[] path) => Path.Combine(new[] { projectPath, "Scripts" }.Concat(path).ToArray());
        public IEnumerable<string> GetAllWithExtension(string extension) => Array.Empty<string>();
        public void CopyFilesRecursively(string source, string target) => throw new NotSupportedException();
        public void MoveFilesRecursively(string source, string target) => throw new NotSupportedException();
        public Task<T> Load<T>(string fullPath) => throw new NotSupportedException();
        public Task<T?> TryLoad<T>(string fullPath) => throw new NotSupportedException();
        public Task<bool> Write(string data, string fullPath) => throw new NotSupportedException();
        public bool Exists(string fullPath) => File.Exists(fullPath) || Directory.Exists(fullPath);
    }

    private sealed class TestAssetSearchService : IAssetSearchService
    {
        public IReadOnlyList<AssetSearchResult> Results { get; init; } = [];
        public IReadOnlyList<AssetSearchResult> Search(string query) => Results;
        public IReadOnlyList<AssetSearchResult> SearchByExtensions(string query, IReadOnlyCollection<string> extensions) => Array.Empty<AssetSearchResult>();
    }

    private sealed class TestEditorRefreshService : IEditorRefreshService
    {
        public event Action? RefreshedEvent;
        public void NotifyRefreshed() => RefreshedEvent?.Invoke();
    }

    private sealed class TestFileExplorerProvider : ReiEditor.Models.Services.FileSystem.IFileExplorerProvider
    {
        public void OpenDirectory(string directoryPath) { }
        public void OpenAndSelect(string path) { }
    }

    private readonly TemporaryDirectory _temporaryDirectory = new();

    /// <summary>
    /// Releases isolated project directory.
    /// </summary>
    public void Dispose() => _temporaryDirectory.Dispose();

    /// <summary>
    /// Refresh rebuilds visible assets, then disposal clears state and prevents refresh/focus events from repopulating it.
    /// </summary>
    [AvaloniaFact]
    public async Task TestRefreshAndDisposeRespectProjectWindowLifecycle()
    {
        var root = _temporaryDirectory.GetPath("Project");
        Directory.CreateDirectory(root);
        File.WriteAllText(Path.Combine(root, "First.asset"), "first");
        var refresh = new TestEditorRefreshService();
        var focus = new ProjectAssetFocusService();
        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        var vm = CreateProjectWindow(root, registry, refresh, focus);
        Assert.Equal("First.asset", Assert.Single(vm.ActiveItems).Name.Value);
        File.WriteAllText(Path.Combine(root, "Second.asset"), "second");

        refresh.NotifyRefreshed();
        await Dispatcher.UIThread.InvokeAsync(() => { });

        Assert.Equal(new[] { "First.asset", "Second.asset" }, vm.ActiveItems.Select(item => item.Name.Value));

        vm.Dispose();
        File.WriteAllText(Path.Combine(root, "Third.asset"), "third");
        refresh.NotifyRefreshed();
        focus.FocusAssetPath(Path.Combine(root, "First.asset"));
        await Dispatcher.UIThread.InvokeAsync(() => { });

        Assert.Empty(vm.ActiveItems);
        Assert.Empty(vm.RootDirectories);
        Assert.Empty(vm.PathSegments);
        Assert.Equal("", vm.ActiveDirectoryPath.Value);
    }

    [AvaloniaTheory]
    [InlineData(true)]
    [InlineData(false)]
    public async Task OpensLatePhysicsSettingsDirectoryAndHighlightsMaterial(bool projectLoaded)
    {
        var root = _temporaryDirectory.GetPath("Project");
        var settings = Path.Combine(root, "Settings");
        Directory.CreateDirectory(settings);
        var focus = new ProjectAssetFocusService();
        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        using var vm = CreateProjectWindow(root, registry, new TestEditorRefreshService(), focus);

        var physics = Path.Combine(settings, "Physics");
        Directory.CreateDirectory(physics);
        var assetPath = Path.Combine(physics, "Default Physics Material.asset");
        File.WriteAllText(assetPath, "{}");
        registry.RegisterNewAssets([new DataAssetInfo(new AssetMeta(SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL), assetPath, 1)]);

        if (projectLoaded)
        {
            vm.OnProjectLoaded();
            var settingsNode = Assert.Single(Assert.Single(vm.RootDirectories).ChildNodes);
            Assert.Equal(physics, Assert.Single(settingsNode.ChildNodes).FullPath);
        }

        Assert.Single(vm.ActiveItems).OpenCommand.Execute(null);
        Assert.Equal(settings, vm.ActiveDirectoryPath.Value);
        Assert.Single(vm.ActiveItems).OpenCommand.Execute(null);
        Assert.Equal(physics, vm.ActiveDirectoryPath.Value);

        Assert.Single(vm.RootDirectories).Selected.Value = true;
        Assert.Equal(root, vm.ActiveDirectoryPath.Value);
        string? scrolledPath = null;
        vm.ScrollToAssetRequested += path => scrolledPath = path;
        focus.FocusAsset(SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL);
        await Dispatcher.UIThread.InvokeAsync(() => { });

        Assert.Equal(physics, vm.ActiveDirectoryPath.Value);
        Assert.Equal(assetPath, scrolledPath);
        Assert.True(Assert.Single(vm.ActiveItems).Highlighted.Value);
    }

    [AvaloniaFact]
    public void GraphiteProjectKeepsFolderTreeIconsSearchAndAssetActions()
    {
        var root = _temporaryDirectory.GetPath("Workshop");
        var materials = Path.Combine(root, "Materials");
        Directory.CreateDirectory(materials);
        var file = Path.Combine(materials, "Floor.mat");
        File.WriteAllText(file, "");
        var search = new TestAssetSearchService { Results = [new("Floor.mat", file, false)] };
        using var vm = CreateProjectWindow(root, new AssetRegistry(new TestLogger<AssetRegistry>()),
            new TestEditorRefreshService(), new ProjectAssetFocusService(), search);
        var app = Application.Current!;
        var theme = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(theme);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);

        var view = new ProjectWindowView { DataContext = vm };
        var window = new Window { Width = 560, Height = 320, Content = view };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var pane = view.GetControl<Border>("DirectoriesPane");
            Assert.True(pane.IsEffectivelyVisible);
            Assert.Equal(158, pane.Bounds.Width);
            var splitter = view.GetControl<GridSplitter>("DirectorySplitter");
            DragSplitter(splitter, 64);
            Assert.InRange(pane.Bounds.Width, 220, 224);
            DragSplitter(splitter, -200);
            Assert.InRange(pane.Bounds.Width, 90, 92);
            DragSplitter(splitter, 68);
            Assert.InRange(pane.Bounds.Width, 156, 160);
            var rootDirectory = view.GetVisualDescendants().OfType<ProjectDirectoryNode>()
                .Single(node => (node.DataContext as ProjectDirectoryNodeViewModel)?.FullPath == root);
            var disclosure = rootDirectory.GetControl<ToggleButton>("FolderDisclosure");
            Assert.True(disclosure.IsEffectivelyVisible);
            Assert.True(disclosure.IsChecked);
            Click(disclosure, MouseButton.Left);
            Assert.False(Assert.IsType<ProjectDirectoryNodeViewModel>(rootDirectory.DataContext).Expanded.Value);
            Click(disclosure, MouseButton.Left);
            var directory = view.GetVisualDescendants().OfType<ProjectDirectoryNode>()
                .Single(node => (node.DataContext as ProjectDirectoryNodeViewModel)?.FullPath == materials);
            Assert.True(directory.IsEffectivelyVisible);
            Assert.False(directory.GetControl<ToggleButton>("FolderDisclosure").IsEffectivelyVisible);
            Click(directory.GetControl<Border>("RootBorder"), MouseButton.Left, 90);
            Assert.Equal(materials, vm.ActiveDirectoryPath.Value);
            var asset = Assert.Single(vm.ActiveItems);
            var row = Assert.Single(view.GetVisualDescendants().OfType<ProjectAssetItemView>());
            Assert.Same(asset.Icon, Assert.Single(row.GetVisualDescendants().OfType<Image>()).Source);
            Assert.Same(ProjectAssetIconProvider.GetAssetIcon(asset.AssetType, file), asset.Icon);

            var dropTarget = view.GetControl<Grid>("ActiveItemsDropTarget");
            Click(dropTarget, MouseButton.Right, 80, dropTarget.Bounds.Height - 10);
            var backgroundMenu = Assert.IsAssignableFrom<MenuFlyout>(FlyoutBase.GetAttachedFlyout(dropTarget));
            Assert.True(backgroundMenu.IsOpen);
            var nestedCreate = Assert.Single(backgroundMenu.Items.OfType<MenuItem>(), item => Equals(item.Header, "Create"));
            nestedCreate.IsSubMenuOpen = true;
            Dispatcher.UIThread.RunJobs();
            var submenu = Assert.Single(nestedCreate.GetVisualDescendants().OfType<Popup>());
            Assert.True(submenu.IsOpen);
            var folderAction = Assert.Single(nestedCreate.Items.OfType<MenuItem>(), item => Equals(item.Header, "Folder"));
            Assert.True(folderAction.IsEffectivelyVisible);
            Assert.Same(vm.ActiveFolderContextMenu.Options.Single(option => option.Text == "Create").NestedMenu!.Options[0].Command, folderAction.Command);
            backgroundMenu.Hide();

            Assert.DoesNotContain(row.GetVisualDescendants().OfType<Button>(), button => button.IsEffectivelyVisible);
            var rowBorder = row.GetControl<Border>("RootBorder");
            Click(rowBorder, MouseButton.Right);
            var assetMenu = Assert.IsAssignableFrom<MenuFlyout>(FlyoutBase.GetAttachedFlyout(rowBorder));
            Assert.True(assetMenu.IsOpen);
            Assert.True(asset.Selected.Value);
            var delete = Assert.Single(assetMenu.Items.OfType<MenuItem>(), item => Equals(item.Header, "Delete"));
            Assert.Contains("destructive", delete.Classes);
            var rename = Assert.Single(assetMenu.Items.OfType<MenuItem>(), item => Equals(item.Header, "Rename"));
            rename.Command!.Execute(null);
            Dispatcher.UIThread.RunJobs();
            Assert.False(assetMenu.IsOpen);
            var nameInput = row.GetControl<TextBox>("NameTextBox");
            Assert.True(nameInput.IsEffectivelyVisible);
            Assert.True(nameInput.IsFocused);

            var searchControl = view.GetControl<SearchFieldView>("SearchFieldControl");
            var searchBox = searchControl.GetControl<TextBox>("SearchTextBox");
            var searchFrame = Assert.Single(searchBox.GetVisualDescendants().OfType<Border>(), border => border.Name == "PART_BorderElement");
            Assert.Equal(Color.Parse("#2D2D2D"), Assert.IsAssignableFrom<ISolidColorBrush>(searchFrame.BorderBrush).Color);
            searchControl.FocusInput();
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(Color.Parse("#E7E6E2"), Assert.IsAssignableFrom<ISolidColorBrush>(searchFrame.BorderBrush).Color);

            vm.SearchField.Query.Value = "floor";
            Dispatcher.UIThread.RunJobs();
            var result = Assert.Single(vm.ActiveItems);
            Assert.Same(asset.Icon, result.Icon);
            Assert.Contains(view.GetVisualDescendants().OfType<TextBlock>(),
                text => text.Text == "Search results" && text.IsEffectivelyVisible);
        }
        finally
        {
            window.Close();
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(theme);
        }

        void DragSplitter(GridSplitter splitter, double distance)
        {
            window.UpdateLayout();
            var start = splitter.TranslatePoint(new Point(splitter.Bounds.Width / 2, 50), window)!.Value;
            var end = start + new Vector(distance, 0);
            window.MouseMove(start);
            window.MouseDown(start, MouseButton.Left);
            window.MouseMove(end, RawInputModifiers.LeftMouseButton);
            window.MouseUp(end, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            window.UpdateLayout();
        }

        void Click(Control control, MouseButton button, double? x = null, double? y = null)
        {
            window.UpdateLayout();
            var point = control.TranslatePoint(new Point(x ?? control.Bounds.Width / 2, y ?? control.Bounds.Height / 2), window)!.Value;
            window.MouseMove(point);
            window.MouseDown(point, button);
            window.MouseUp(point, button);
            Dispatcher.UIThread.RunJobs();
        }
    }


    private static ProjectWindowViewModel CreateProjectWindow(string root, AssetRegistry registry, TestEditorRefreshService refresh, ProjectAssetFocusService focus, IAssetSearchService? search = null)
        => new(
            new TestResourceService(root),
            null!,
            registry,
            null!,
            null!,
            null!,
            null!,
            null!,
            null!,
            null!,
            new TestFileExplorerProvider(),
            search ?? new TestAssetSearchService(),
            refresh,
            null!,
            null!,
            null!,
            null!,
            null!,
            new SelectionService(new TestEntityApi()),
            focus,
            null!);
}
