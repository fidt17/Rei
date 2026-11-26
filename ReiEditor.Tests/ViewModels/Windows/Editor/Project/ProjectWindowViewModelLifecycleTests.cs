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
        public IReadOnlyList<AssetSearchResult> Search(string query) => Array.Empty<AssetSearchResult>();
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

    private static ProjectWindowViewModel CreateProjectWindow(string root, AssetRegistry registry, TestEditorRefreshService refresh, ProjectAssetFocusService focus)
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
            new TestAssetSearchService(),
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
