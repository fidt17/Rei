using System.Diagnostics.CodeAnalysis;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Models.EditorApp.Selection;
using ReiEditor.Models.Resources;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Meta;
using ReiEditor.Models.Services.Assets.Search;
using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Assets.Scripting.Serialization;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.Models.Services.Entities;
using ReiEditor.Models.Services.Scenes;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property.Custom;
using ReiEditor.Views.Controls.Assets;
using ISelectable = ReiEditor.Models.EditorApp.Selection.ISelectable;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

/// <summary>
/// Verifies asset and component-reference editors synchronize nested IDs, missing state, activation, and lifetime.
/// </summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "PropertyEditors")]
public sealed class ReferencePropertyViewModelTests
{
    /// <summary>
    /// Supplies empty asset searches because tests assign registered paths directly.
    /// </summary>
    private sealed class TestAssetSearchService : IAssetSearchService
    {
        public IReadOnlyList<AssetSearchResult> Search(string query) => [];

        public IReadOnlyList<AssetSearchResult> SearchByExtensions(string query, IReadOnlyCollection<string> extensions) => [];
    }

    /// <summary>
    /// Maps reference template to one deterministic texture extension.
    /// </summary>
    private sealed class TestAssetTypeMapper : IAssetTypeMapper
    {
        public AssetType GetAssetTypeForTemplateType(string? templateTypeName) => AssetType.Texture;

        public IReadOnlyList<string> GetExtensionsForAssetType(AssetType assetType) => [".png"];
    }

    private sealed class TestDataAssetTypes(DataAssetTypeInfo type) : IDataAssetTypeRegistry
    {
        public IEnumerable<DataAssetTypeInfo> GetDataAssetTypes() => [type];
        public DataAssetTypeInfo? GetDataAssetType(int id) => id == type.TypeId ? type : null;
        public DataAssetTypeInfo? GetDataAssetType(string name) => name == type.ObjectName ? type : null;
        public int AllocateDataAssetTypeId() => throw new NotSupportedException();
        public Task RefreshAsync(IEnumerable<SerializableObjectInfo> declarations) => throw new NotSupportedException();
    }

    /// <summary>
    /// Records asset-focus activation requests.
    /// </summary>
    private sealed class TestProjectAssetFocusService : IProjectAssetFocusService
    {
        public event Action<string>? SelectAssetRequested;
        public void SelectAsset(string assetId) => SelectAssetRequested?.Invoke(assetId);
        public event Action<string>? FocusAssetRequested;
        public event Action<string>? FocusAssetPathRequested;
        public List<string> AssetIds { get; } = [];

        public void FocusAsset(string assetId)
        {
            AssetIds.Add(assetId);
            FocusAssetRequested?.Invoke(assetId);
        }

        public void FocusAssetPath(string assetPath) => FocusAssetPathRequested?.Invoke(assetPath);
    }

    /// <summary>
    /// Supplies component-name lookup for scene entity filtering.
    /// </summary>
    private sealed class TestBehaviourRegistry : IBehaviourRegistry
    {
        public IReadOnlyDictionary<int, BehaviourAssetInfo> Behaviours => new Dictionary<int, BehaviourAssetInfo>();
        public int? RequiredId { get; set; }

        public bool TryGetById(int id, [NotNullWhen(true)] out BehaviourAssetInfo? behaviour)
        {
            behaviour = null;
            return false;
        }

        public int? GetIdByName(string name) => name == "Target" ? RequiredId : null;

        public int AllocateBehaviourId() => throw new NotSupportedException();

        public Task RefreshBehaviours() => throw new NotSupportedException();
    }

    /// <summary>
    /// Records component-reference selection without engine calls.
    /// </summary>
    private sealed class TestSelectionService : ISelectionService
    {
        public ReiEditor.Utils.Common.Observable<ISelectable?> Active { get; } = new(null);
        public ReiEditor.Utils.Common.Observable<IReadOnlyCollection<ISelectable>> Changed { get; } = new([]);
        public ReiEditor.Utils.Common.IObservable<ISelectable?> ActiveSelection => Active;
        public ReiEditor.Utils.Common.IObservable<IReadOnlyCollection<ISelectable>> SelectionChanged => Changed;
        public IReadOnlyCollection<ISelectable> SelectedItems => [];
        public GameEntity? SelectedEntity { get; private set; }

        public void Select(ISelectable selectable) { }
        public void Select(GameEntity e, bool sendToEngine = true) => SelectedEntity = e;
        public void AddSelection(GameEntity e, bool sendToEngine = true) => throw new NotSupportedException();
        public void Deselect(ISelectable selectable, bool sendToEngine = true) => throw new NotSupportedException();
        public void Deselect(GameEntity e, bool sendToEngine = true) => throw new NotSupportedException();
        public bool IsSelected(ISelectable selectable) => false;
        public bool IsEntitySelected(GameEntity e) => false;
        public IEntitySelectable? GetEntitySelectable(GameEntity e) => null;
        public void SetSelection(IReadOnlyCollection<ISelectable> selectables, ISelectable? primarySelection = null, bool sendToEngine = true) => throw new NotSupportedException();
        public void AddSelection(ISelectable selectable, bool sendToEngine = true) => throw new NotSupportedException();
        public void RemoveSelection(ISelectable selectable, bool sendToEngine = true) => throw new NotSupportedException();
        public void ToggleSelection(ISelectable selectable, bool sendToEngine = true) => throw new NotSupportedException();
        public void ResetSelection(bool sendToEngine = true) => throw new NotSupportedException();
        public void RegisterSelectable(ISelectable selectable) { }
        public void UnregisterSelectable(ISelectable selectable) { }
    }

    /// <summary>
    /// Asset editor reflects nested ID changes, commits picker assignments, and focuses activated asset.
    /// </summary>
    [AvaloniaFact]
    public void AssetReferenceSynchronizesCommitAndActivation()
    {
        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        registry.RegisterNewAssets([new AssetInfo(new AssetMeta("first"), "C:/Assets/first.png"), new AssetInfo(new AssetMeta("second"), "C:/Assets/second.png")]);
        var property = TestAssetReference("first");
        var id = TestChildren(property)["Id"];
        var focus = new TestProjectAssetFocusService();
        using var viewModel = new AssetPropertyViewModel(property, new TestAssetSearchService(), registry, new TestAssetTypeMapper(), focus);

        Assert.Equal("first", viewModel.AssetPicker!.SelectedAssetId);
        Assert.True(viewModel.AssetPicker.TryAssignAssetFromPath("C:/Assets/second.png"));
        Assert.Equal("second", id.Value);

        viewModel.AssetPicker.ActivateAsset();
        Assert.Equal(new[] { "second" }, focus.AssetIds);

        id.Value = "missing";
        Assert.True(viewModel.AssetPicker.IsMissingAsset);
        Assert.Equal("missing", viewModel.AssetPicker.SelectedAssetId);
    }

    [AvaloniaFact]
    public void PhysicsMaterialPickerFindsAssetsRegisteredAfterMonitorOpens()
    {
        const string defaultPath = "C:/Assets/Settings/Physics/Default Physics Material.asset";
        const string replacementPath = "C:/Assets/Ice.asset";
        const string wrongTypePath = "C:/Assets/Renderer Settings.asset";
        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        var type = new DataAssetTypeInfo(1, new SerializableObjectInfo("rei::physics", "PhysicsMaterial", false, new ObjectFile<string>("", ""), new(), ""));
        var property = new SerializedProperty("_material", SerializedTypeEnum.Custom, null, "AssetRef<rei::physics::PhysicsMaterial>", null);
        var id = new SerializedProperty("Id", SerializedTypeEnum.String, SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, "string", property);
        property.Value = new Dictionary<string, SerializedProperty> { ["Id"] = id };
        var focus = new TestProjectAssetFocusService();
        using var viewModel = new AssetPropertyViewModel(property, new TestAssetSearchService(), registry, new TestAssetTypeMapper(), focus, new TestDataAssetTypes(type));
        var picker = viewModel.AssetPicker!;

        var theme = new FluentTheme();
        var styles = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        Application.Current!.Styles.Add(theme);
        Application.Current.Styles.Add(styles);
        Application.Current.Styles.Add(graphite);
        var view = new AssetPickerView { DataContext = picker, VerticalAlignment = Avalonia.Layout.VerticalAlignment.Top };
        var window = new Window { Width = 450, Height = 300, Content = view };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var label = view.FindControl<Border>("LabelBorder")!;
            var select = view.FindControl<Button>("SelectButton")!;
            var flyout = select.Flyout!;

            Assert.True(picker.IsMissingAsset);
            Click(label);
            Assert.True(flyout.IsOpen);
            Assert.Empty(focus.AssetIds);
            flyout.Hide();
            Dispatcher.UIThread.RunJobs();

            registry.RegisterNewAssets([
                new DataAssetInfo(new AssetMeta(SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL), defaultPath, type.TypeId),
                new DataAssetInfo(new AssetMeta("ice"), replacementPath, type.TypeId),
                new DataAssetInfo(new AssetMeta("renderer"), wrongTypePath, 2)
            ]);

            Click(label);
            Assert.False(flyout.IsOpen);
            Assert.Equal(SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, Assert.Single(focus.AssetIds));
            Assert.Equal("Default Physics Material", picker.AssetName);

            Click(select);
            Assert.True(flyout.IsOpen);
            Assert.Equal(new[] { SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, "ice" }, picker.SearchResults.Select(result => result.AssetId));
            Assert.False(picker.TryAssignAssetFromPath(wrongTypePath));
            Assert.Single(picker.SearchResults, result => result.AssetId == "ice").SelectCommand.Execute(null);
            Assert.Equal("ice", id.Value);
            Assert.False(flyout.IsOpen);
        }
        finally
        {
            window.Close();
            Application.Current.Styles.Remove(graphite);
            Application.Current.Styles.Remove(styles);
            Application.Current.Styles.Remove(theme);
        }

        void Click(Control control)
        {
            var point = control.TranslatePoint(new Point(control.Bounds.Width / 2, control.Bounds.Height / 2), window)!.Value;
            window.MouseDown(point, MouseButton.Left);
            window.MouseUp(point, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
        }
    }

    /// <summary>
    /// Disposed asset editor stops observing nested ID changes.
    /// </summary>
    [AvaloniaFact]
    public void AssetReferenceDisposeUnsubscribesNestedId()
    {
        var property = TestAssetReference("first");
        var id = TestChildren(property)["Id"];
        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        var viewModel = new AssetPropertyViewModel(property, new TestAssetSearchService(), registry, new TestAssetTypeMapper(), new TestProjectAssetFocusService());
        var picker = viewModel.AssetPicker!;

        viewModel.Dispose();
        id.Value = "later";

        Assert.Equal("first", picker.SelectedAssetId);
    }

    /// <summary>
    /// Component editor lists only matching entities, writes selection, reports missing references, and activates selection.
    /// </summary>
    [AvaloniaFact]
    public void ComponentReferenceFiltersCommitsReportsMissingAndActivates()
    {
        const int componentId = 42;
        var registry = new TestBehaviourRegistry { RequiredId = componentId };
        var scenes = new TestSceneManagementService();
        var selection = new TestSelectionService();
        var scene = new Scene("test");
        var matching = new GameEntity(2, "Matching");
        matching.AddBehaviour(new BehaviourComponent(componentId));
        scene.AddEntity(new GameEntity(1, "Other"));
        scene.AddEntity(matching);
        scenes.Scene.Value = scene;
        var property = TestComponentReference(0);
        var id = TestChildren(property)["SceneEntityId"];
        using var viewModel = new ComponentRefPropertyViewModel(property, new AssetRegistry(new TestLogger<AssetRegistry>()), registry, scenes, selection);

        viewModel.Picker!.RefreshSearchResultsForAll();
        var entry = Assert.Single(viewModel.Picker.SearchResults);
        Assert.Equal("Matching (2)", entry.Name);
        entry.SelectCommand.Execute(null);
        Assert.Equal(2, id.Value);

        viewModel.Picker.ActivateAsset();
        Assert.Same(matching, selection.SelectedEntity);

        id.Value = 99;
        Assert.True(viewModel.Picker.IsMissingAsset);
        Assert.Equal("missing entity (99)", viewModel.Picker.AssetName);
    }

    /// <summary>
    /// Scene rebuild replaces component picker, while disposal stops later rebuild reactions.
    /// </summary>
    [AvaloniaFact]
    public void ComponentReferenceRebuildAndDisposeRespectLifetime()
    {
        var scenes = new TestSceneManagementService();
        var scene = new Scene("test");
        scenes.Scene.Value = scene;
        var property = TestComponentReference(0);
        var viewModel = new ComponentRefPropertyViewModel(
            property,
            new AssetRegistry(new TestLogger<AssetRegistry>()),
            new TestBehaviourRegistry { RequiredId = 42 },
            scenes,
            new TestSelectionService());
        var initial = viewModel.Picker;

        scene.RebuildHierarchy();
        Assert.NotSame(initial, viewModel.Picker);
        var rebuilt = viewModel.Picker;

        viewModel.Dispose();
        scene.RebuildHierarchy();
        Assert.Same(rebuilt, viewModel.Picker);
    }

    [AvaloniaFact]
    public void AssetReferenceReplacementIgnoresDetachedId()
    {
        var property = TestAssetReference("first");
        var originalId = TestChildren(property)["Id"];
        using var vm = new AssetPropertyViewModel(property, new TestAssetSearchService(), new AssetRegistry(new TestLogger<AssetRegistry>()), new TestAssetTypeMapper(), new TestProjectAssetFocusService());
        property.Value = new Dictionary<string, SerializedProperty> { ["Id"] = new("Id", SerializedTypeEnum.String, "second", "string", property) };
        Assert.Equal("second", vm.AssetPicker!.SelectedAssetId);
        originalId.Value = "detached";
        Assert.Equal("second", vm.AssetPicker.SelectedAssetId);
        TestChildren(property)["Id"].Value = "third";
        Assert.Equal("third", vm.AssetPicker.SelectedAssetId);
    }

    [AvaloniaFact]
    public void AssetReferenceQueuedUpdateIsIgnoredAfterDispose()
    {
        var property = TestAssetReference("first");
        var vm = new AssetPropertyViewModel(property, new TestAssetSearchService(), new AssetRegistry(new TestLogger<AssetRegistry>()), new TestAssetTypeMapper(), new TestProjectAssetFocusService());
        var picker = vm.AssetPicker!;
        // Post callbacks while the UI thread remains occupied, then close Monitor.
        using (Avalonia.Threading.Dispatcher.UIThread.DisableProcessing())
        {
            var worker = new Thread(() => TestChildren(property)["Id"].Value = "later");
            worker.Start();
            Assert.True(worker.Join(TimeSpan.FromSeconds(5)));
            vm.Dispose();
        }
        Avalonia.Threading.Dispatcher.UIThread.RunJobs();
        Assert.Equal("first", picker.SelectedAssetId);
    }

    private static SerializedProperty TestAssetReference(string id)
    {
        var property = new SerializedProperty("texture", SerializedTypeEnum.Custom, null, "AssetRef<Texture>", null, "Texture");
        property.Value = new Dictionary<string, SerializedProperty>
        {
            ["Id"] = new("Id", SerializedTypeEnum.String, id, "string", property)
        };
        return property;
    }

    private static SerializedProperty TestComponentReference(int sceneEntityId)
    {
        var property = new SerializedProperty("target", SerializedTypeEnum.Custom, null, "ComponentRef<Target>", null, "Target");
        property.Value = new Dictionary<string, SerializedProperty>
        {
            ["SceneEntityId"] = new("SceneEntityId", SerializedTypeEnum.Integer, sceneEntityId, "int", property)
        };
        return property;
    }

    private static Dictionary<string, SerializedProperty> TestChildren(SerializedProperty property)
        => Assert.IsType<Dictionary<string, SerializedProperty>>(property.Value);
}
