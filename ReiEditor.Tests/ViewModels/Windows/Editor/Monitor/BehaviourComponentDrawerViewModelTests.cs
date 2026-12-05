using System.Diagnostics.CodeAnalysis;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Presenters;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using Avalonia.VisualTree;
using ReiEditor.Models.EditorApp.Scene.Commands.Entities;
using ReiEditor.Models.Resources;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.Search;
using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Assets.Scripting.Serialization;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.Models.Services.Commands;
using ReiEditor.Models.Services.Entities;
using ReiEditor.Models.Services.TransformationControls;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.ViewModels.Common;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Components;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.Editor.Monitor.Drawers.Component;
using ReiEditor.Views.Windows.Editor.Monitor.Drawers.Property.Custom;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

/// <summary>
/// Verifies behavior component drawer schema projection, custom fields, expansion, and required-component deletion guard.
/// </summary>
[Trait("Area", "Monitor")]
[Collection(HeadlessCollection.NAME)]
public sealed class BehaviourComponentDrawerViewModelTests
{
    private sealed class ColliderEditingControls : ITransformationControlsService
    {
        public event Action? StateChanged;
        public bool CanUseLocalSpace => true;
        public bool CanUseWorldSpace => true;
        public bool IsLocalSpace => false;
        public bool IsWorldSpace => true;
        public bool CanUseRectTransformMode => false;
        public bool CanUseBoxColliderMode => true;
        public bool CanUseSphereColliderMode => true;
        public bool CanUseCapsuleColliderMode => true;
        public bool EngineRunning => true;
        public TransformationMode Mode { get; private set; }
        public void SetWorldSpace() { }
        public void SetLocalSpace() { }

        public void SetMode(TransformationMode mode)
        {
            Mode = mode;
            StateChanged?.Invoke();
        }
    }

    /// <summary>
    /// Supplies one behavior schema to component drawer.
    /// </summary>
    private sealed class TestBehaviourRegistry(BehaviourAssetInfo info) : IBehaviourRegistry
    {
        public IReadOnlyDictionary<int, BehaviourAssetInfo> Behaviours { get; } = new Dictionary<int, BehaviourAssetInfo> { [info.BehaviourId] = info };

        public bool TryGetById(int id, [NotNullWhen(true)] out BehaviourAssetInfo? behaviour)
            => Behaviours.TryGetValue(id, out behaviour);

        public int? GetIdByName(string name) => Behaviours.Values.FirstOrDefault(x => x.ObjectName == name)?.BehaviourId;
        public int AllocateBehaviourId() => throw new NotSupportedException();
        public Task RefreshBehaviours() => throw new NotSupportedException();
    }

    /// <summary>
    /// Controls required-component guard exposed by delete option.
    /// </summary>
    private sealed class TestBehaviourComponentsService : IBehaviourComponentsService
    {
        public event Action<EntityBehaviourPropertyChangeEventArgs>? BehaviourPropertyChangedEvent;
        public bool IsRequired { get; set; }
        public string RequiringName { get; set; } = "Dependent";

        public bool AddComponent(GameEntity e, int behaviourId) => throw new NotSupportedException();
        public void RestoreComponent(GameEntity entity, BehaviourComponent component) => throw new NotSupportedException();
        public bool DeleteComponent(GameEntity e, BehaviourComponent component) => throw new NotSupportedException();

        public bool TryGetRequiringComponent(GameEntity e, int requiredBehaviourId, out string requiringComponentName)
        {
            requiringComponentName = RequiringName;
            return IsRequired;
        }

        public void ApplySerializedValue(SerializedProperty property, object? value) => throw new NotSupportedException();
        public void RefreshComponents(GameEntity e) => BehaviourPropertyChangedEvent?.Invoke(null!);
    }

    /// <summary>
    /// Records deletion requests from context menu.
    /// </summary>
    private sealed class TestEntityManagementService : IEntityManagementService
    {
        public List<(GameEntity Entity, int Id)> Deleted { get; } = [];
        public Task<GameEntity?> CreateEntity(string name, GameEntity? parent = null, bool recordHistory = false) => throw new NotSupportedException();
        public void RenameEntity(GameEntity e, string name) => throw new NotSupportedException();
        public void ReorderEntities(IReadOnlyList<GameEntity> entities, int insertionIndex) => throw new NotSupportedException();
        public bool CanReparentEntities(IReadOnlyList<GameEntity> entities, GameEntity? parent) => throw new NotSupportedException();

        public void ReparentEntities(IReadOnlyList<GameEntity> entities, GameEntity? parent, int insertionIndex) => throw new NotSupportedException();
        public void SetParent(GameEntity e, GameEntity? parent, int idx, bool recordHierarchyChange = false) => throw new NotSupportedException();
        public void AddBehaviour(GameEntity e, int behaviourId) => throw new NotSupportedException();
        public void DeleteBehaviour(GameEntity e, int behaviourId) => Deleted.Add((e, behaviourId));
        public int? InstantiateEntity(GameEntity sourceEntity, string? requestedName = null, bool includeChildren = true, bool recordHistory = false) => throw new NotSupportedException();
        public void DestroyEntities(IReadOnlyList<GameEntity> entities) => throw new NotSupportedException();
        public IReadOnlyList<int> InstantiateEntities(IReadOnlyList<GameEntity> sources) => throw new NotSupportedException();
        public void DestroyEntity(GameEntity e, bool recordHistory = false) => throw new NotSupportedException();
    }

    /// <summary>
    /// Inserts one synthetic custom editor and owns selected serialized names.
    /// </summary>
    private sealed class TestRectTransformPropertiesProvider(bool showMarker = true) : IRectTransformCustomPropertiesProvider
    {
        public TestMarkerViewModel Marker { get; } = new();
        public IEnumerable<BaseViewModel> CreateProperties(GameEntity entity, BehaviourComponent component) => showMarker ? [Marker] : [];
        public bool OwnsSerializedProperty(BehaviourComponent component, string propertyName) => propertyName == "owned";
    }

    /// <summary>
    /// Marks custom property position and disposal in projected drawer list.
    /// </summary>
    private sealed class TestMarkerViewModel : BaseViewModel
    {
        public bool IsDisposed { get; private set; }
        public override void Dispose() => IsDisposed = true;
    }

    /// <summary>
    /// Drawer projects visible non-owned schema fields after custom fields and disposes projected editors.
    /// </summary>
    [Fact]
    public void PropertiesRespectVisibilityOwnershipOrderAndDisposal()
    {
        var info = TestBehaviourInfo(includeMissing: false);
        var component = TestComponent(includeMissing: false);
        var custom = new TestRectTransformPropertiesProvider();
        var drawer = TestCreateDrawer(info, component, custom, new TestBehaviourComponentsService(), new TestEntityManagementService());

        Assert.Equal("Mover", drawer.Name);
        Assert.Same(custom.Marker, drawer.Properties[0]);
        Assert.IsType<IntegerPropertyViewModel>(drawer.Properties[1]);
        Assert.Equal(2, drawer.Properties.Count);
        Assert.True(drawer.Expanded.Value);

        drawer.SwitchExpandState();
        Assert.False(drawer.Expanded.Value);
        drawer.Dispose();
        Assert.True(custom.Marker.IsDisposed);
    }

    /// <summary>
    /// Delete option reports requiring component and invokes entity deletion after guard clears.
    /// </summary>
    [Fact]
    public void DeleteOptionReflectsRequiredComponentGuard()
    {
        var info = TestBehaviourInfo(includeMissing: false);
        var component = TestComponent(includeMissing: false);
        var requirements = new TestBehaviourComponentsService { IsRequired = true };
        var entities = new TestEntityManagementService();
        using var drawer = TestCreateDrawer(info, component, new TestRectTransformPropertiesProvider(), requirements, entities);
        var delete = Assert.Single(drawer.ContextMenu.Options, x => x.Text == "Delete Component");

        Assert.False(delete.IsEnabled);
        Assert.Equal("Dependent requires Mover", delete.ToolTip);
        requirements.IsRequired = false;
        Assert.True(delete.IsEnabled);
        Assert.Null(delete.ToolTip);

        delete.Command.Execute(null);
        var request = Assert.Single(entities.Deleted);
        Assert.Equal(component.Id, request.Id);
    }

    /// <summary>
    /// Schema entry missing from serialized component fails drawer construction.
    /// </summary>
    [Fact]
    public void MissingSerializedSchemaPropertyFailsConstruction()
    {
        var info = TestBehaviourInfo(includeMissing: true);
        var component = TestComponent(includeMissing: false);

        Assert.Throws<Exception>(() => TestCreateDrawer(
            info,
            component,
            new TestRectTransformPropertiesProvider(),
            new TestBehaviourComponentsService(),
            new TestEntityManagementService()));
    }

    [Fact]
    public void RangeMetadataSelectsSliderAndWritesBehaviourProperty()
    {
        var parser = new SourceFilesUtility(null!, null!, null!);
        var source = "REI_RANGE(0, 8) SERIALIZE i32 speed = 3;";
        var info = new BehaviourAssetInfo("Game", "Mover", 8, new ObjectFile<string>(source, "C:/Mover.h"), parser.GetSerializedProperties(source), [], "Mover.h");
        var component = new BehaviourComponent(8);
        var property = new SerializedProperty("speed", SerializedTypeEnum.Integer, 3, "i32", null);
        component.AddProperty(property);
        using var drawer = TestCreateDrawer(info, component, new TestRectTransformPropertiesProvider(), new TestBehaviourComponentsService(), new TestEntityManagementService());

        var range = Assert.IsType<RangePropertyViewModel>(drawer.Properties[1]);
        Assert.Equal(8, range.Range.Maximum);
        range.SetSliderValue(7.8);
        Assert.Equal(8, property.Value);
    }

    [AvaloniaFact]
    public void ColliderEditIconStaysBesideBoundsAndClearingMaterialRestoresDefault()
    {
        const int BOX_ID = 43;
        const string SOURCE = "SERIALIZE math::Vector3 _size;\nSERIALIZE math::Vector3 _center;\nSERIALIZE assets::AssetRef<PhysicsMaterial> _material;";
        var parser = new SourceFilesUtility(null!, null!, null!);
        var info = new BehaviourAssetInfo("rei::physics", EngineBehavioursConstants.BOX_COLLIDER, BOX_ID,
            new ObjectFile<string>(SOURCE, "C:/BoxCollider.h"), parser.GetSerializedProperties(SOURCE), [], "BoxCollider.h");
        var component = new BehaviourComponent(BOX_ID);
        foreach (var name in new[] { "_size", "_center" })
        {
            var axes = new[] { "x", "y", "z" }.ToDictionary(axis => axis,
                axis => new SerializedProperty(axis, SerializedTypeEnum.Float, 1f, "float", null));
            component.AddProperty(new SerializedProperty(name, SerializedTypeEnum.Custom, axes, "Vector3", null));
        }
        var materialId = new SerializedProperty("Id", SerializedTypeEnum.String, "custom-material", "std::string", null);
        component.AddProperty(new SerializedProperty("_material", SerializedTypeEnum.Custom,
            new Dictionary<string, SerializedProperty> { ["Id"] = materialId }, "AssetRef<PhysicsMaterial>", null));
        var controls = new ColliderEditingControls();
        var assets = new AssetRegistry(new TestLogger<AssetRegistry>());
        using var drawer = TestCreateDrawer(info, component, new TestRectTransformPropertiesProvider(showMarker: false),
            new TestBehaviourComponentsService(), new TestEntityManagementService(), controls, assets);
        var theme = new FluentTheme();
        var styles = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        Application.Current!.Styles.Add(theme);
        Application.Current.Styles.Add(styles);
        Application.Current.Styles.Add(graphite);
        var view = new BehaviourComponentDrawer { DataContext = drawer };
        var window = new Window { Width = 450, Height = 180, Content = new StackPanel { Children = { view } } };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var disclosure = view.GetControl<ToggleButton>("ComponentDisclosure");
            var chevron = disclosure.GetVisualDescendants().OfType<Avalonia.Controls.Shapes.Path>().Single(path => path.Name == "Chevron");
            Assert.Equal(0, chevron.RenderTransform!.Value.M11, 5);
            disclosure.IsChecked = false;
            Assert.False(drawer.Expanded.Value);
            Assert.Equal(1, chevron.RenderTransform!.Value.M11, 5);
            disclosure.IsChecked = true;
            window.UpdateLayout();

            var options = view.GetControl<Button>("ComponentOptions");
            Assert.IsType<ReiToolTip>(ToolTip.GetTip(options));
            var menu = Assert.IsAssignableFrom<MenuFlyout>(options.Flyout);
            var openPoint = options.TranslatePoint(new Point(options.Bounds.Width / 2, options.Bounds.Height / 2), window)!.Value;
            window.MouseMove(openPoint);
            window.MouseDown(openPoint, MouseButton.Left);
            window.MouseUp(openPoint, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.True(menu.IsOpen);
            var commands = menu.Items.OfType<MenuItem>().ToArray();
            Assert.Equal(new[] { "Show script in project", "Edit script", "Delete Component" }, commands.Select(item => item.Header));
            Assert.All(commands, item => Assert.IsType<PathIcon>(item.Icon));
            Assert.Contains("destructive", commands[2].Classes);
            Assert.Same(drawer.ContextMenu.Options[2].Command, commands[2].Command);
            Assert.All(commands, item => Assert.True(item.IsEffectivelyVisible && item.Bounds.Width > 0));
            menu.Hide();

            var toggle = view.GetVisualDescendants().OfType<ToggleButton>()
                .Single(button => AutomationProperties.GetName(button) == "Edit collider shape");
            Assert.True(Assert.IsType<Image>(toggle.Content).IsVisible);
            Assert.IsType<ReiToolTip>(ToolTip.GetTip(toggle));
            Assert.Contains("rei-toolbar-toggle", toggle.Classes);
            Assert.Equal(new Size(28, 28), toggle.Bounds.Size);
            Assert.Equal(Colors.Transparent, Assert.IsAssignableFrom<ISolidColorBrush>(toggle.Background).Color);
            var rows = view.GetVisualDescendants().OfType<Vector3PropertyView>().ToArray();
            Assert.Equal(2, rows.Length);
            var left = toggle.TranslatePoint(default, window)!.Value;
            var center = toggle.TranslatePoint(new Point(toggle.Bounds.Width / 2, toggle.Bounds.Height / 2), window)!.Value;
            var firstBottom = rows[0].TranslatePoint(new Point(rows[0].Bounds.Width, rows[0].Bounds.Height), window)!.Value;
            var secondTop = rows[1].TranslatePoint(default, window)!.Value;
            Assert.True(left.X >= firstBottom.X);
            Assert.InRange(center.Y, firstBottom.Y - 2, secondTop.Y + 2);
            var material = view.GetVisualDescendants().OfType<AssetPropertyView>().Single();
            Assert.True(material.IsVisible);
            Assert.True(material.TranslatePoint(default, window)!.Value.Y > secondTop.Y);

            window.MouseDown(center, MouseButton.Left);
            window.MouseUp(center, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(TransformationMode.EditBoxCollider, controls.Mode);
            Assert.True(toggle.IsChecked);
            var presenter = toggle.GetVisualDescendants().OfType<ContentPresenter>().Single();
            Assert.Equal(Color.Parse("#E7E6E2"), Assert.IsAssignableFrom<ISolidColorBrush>(presenter.BorderBrush).Color);

            controls.SetMode(TransformationMode.Movement);
            Dispatcher.UIThread.RunJobs();
            Assert.False(toggle.IsChecked);
            drawer.BoxColliderMaterial!.AssetPicker!.ClearAsset();
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, materialId.Value);
            view.DataContext = null;
            Assert.False(options.IsVisible);
            Assert.Empty(menu.Items);
        }
        finally
        {
            window.Close();
            Application.Current.Styles.Remove(graphite);
            Application.Current.Styles.Remove(styles);
            Application.Current.Styles.Remove(theme);
        }
    }

    [AvaloniaTheory]
    [InlineData(EngineBehavioursConstants.SPHERE_COLLIDER, TransformationMode.EditSphereCollider)]
    [InlineData(EngineBehavioursConstants.CAPSULE_COLLIDER, TransformationMode.EditCapsuleCollider)]
    public void RoundedColliderEditIconTogglesShapeMode(string colliderName, TransformationMode mode)
    {
        const int COLLIDER_ID = 45;
        const string SOURCE = "SERIALIZE f32 _radius = 0.5f;";
        var parser = new SourceFilesUtility(null!, null!, null!);
        var file = colliderName + ".h";
        var info = new BehaviourAssetInfo("rei::physics", colliderName, COLLIDER_ID,
            new ObjectFile<string>(SOURCE, "C:/" + file), parser.GetSerializedProperties(SOURCE), [], file);
        var component = new BehaviourComponent(COLLIDER_ID);
        component.AddProperty(new SerializedProperty("_radius", SerializedTypeEnum.Float, 0.5f, "f32", null));
        var controls = new ColliderEditingControls();
        using var drawer = TestCreateDrawer(info, component, new TestRectTransformPropertiesProvider(showMarker: false),
            new TestBehaviourComponentsService(), new TestEntityManagementService(), controls);
        var theme = new FluentTheme();
        var styles = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        Application.Current!.Styles.Add(theme);
        Application.Current.Styles.Add(styles);
        Application.Current.Styles.Add(graphite);
        var view = new BehaviourComponentDrawer { DataContext = drawer };
        var window = new Window { Width = 450, Height = 180, Content = new StackPanel { Children = { view } } };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var toggle = view.GetVisualDescendants().OfType<ToggleButton>()
                .Single(button => AutomationProperties.GetName(button) == "Edit collider shape");
            Assert.True(Assert.IsType<Image>(toggle.Content).IsVisible);
            var center = toggle.TranslatePoint(new Point(toggle.Bounds.Width / 2, toggle.Bounds.Height / 2), window)!.Value;
            window.MouseDown(center, MouseButton.Left);
            window.MouseUp(center, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(mode, controls.Mode);
            Assert.True(toggle.IsChecked);

            window.MouseDown(center, MouseButton.Left);
            window.MouseUp(center, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(TransformationMode.Movement, controls.Mode);
            Assert.False(toggle.IsChecked);
        }
        finally
        {
            window.Close();
            Application.Current.Styles.Remove(graphite);
            Application.Current.Styles.Remove(styles);
            Application.Current.Styles.Remove(theme);
        }
    }

    private static BehaviourComponentDrawerViewModel TestCreateDrawer(
        BehaviourAssetInfo info,
        BehaviourComponent component,
        TestRectTransformPropertiesProvider custom,
        TestBehaviourComponentsService requirements,
        TestEntityManagementService entities,
        ITransformationControlsService? transformationControls = null,
        IAssetRegistry? assets = null)
    {
        var entity = new GameEntity(1, "Entity");
        entity.AddBehaviour(component);
        var scenes = new TestSceneManagementService(entity);
        var registry = new TestBehaviourRegistry(info);
        var commands = new EditorCommandService();
        var runner = new TestEngineRunner();
        return new(
            entity,
            component,
            registry,
            new DeleteComponentCommand(commands, scenes, entities, registry, requirements, runner, null!, null!),
            requirements,
            null!,
            null!,
            new AssetSearchService(null!),
            assets!,
            new AssetTypeMapper(),
            null!,
            null!,
            null!,
            null!,
            custom,
            new SetComponentPropertyCommand(commands, scenes, runner), transformationControls!);
    }

    [Fact]
    public void EngineComponentMenuOffersRemovalWithoutScriptActions()
    {
        var info = TestBehaviourInfo(includeMissing: false, isEngineBehaviour: true);
        using var drawer = TestCreateDrawer(info, TestComponent(includeMissing: false),
            new TestRectTransformPropertiesProvider(), new TestBehaviourComponentsService(), new TestEntityManagementService());

        var remove = Assert.Single(drawer.ContextMenu.Options);
        Assert.Equal("Delete Component", remove.Text);
        Assert.True(remove.IsDestructive);
    }

    private static BehaviourAssetInfo TestBehaviourInfo(bool includeMissing, bool isEngineBehaviour = false)
    {
        var properties = new Dictionary<string, SerializableObjectInfo.SerializedPropertyData>
        {
            ["speed"] = TestPropertyData(SerializedTypeEnum.Integer, hide: false),
            ["hidden"] = TestPropertyData(SerializedTypeEnum.Integer, hide: true),
            ["owned"] = TestPropertyData(SerializedTypeEnum.Integer, hide: false)
        };
        if (includeMissing)
        {
            properties["missing"] = TestPropertyData(SerializedTypeEnum.Integer, hide: false);
        }

        return new BehaviourAssetInfo("Game", "Mover", 8, new ObjectFile<string>("", "C:/Mover.h"), properties, [], "Mover.h", isEngineBehaviour);
    }

    private static SerializableObjectInfo.SerializedPropertyData TestPropertyData(SerializedTypeEnum type, bool hide)
        => new(type, "int", null, SerializedTypeEnum.Invalid, null, null, "0", hide);

    private static BehaviourComponent TestComponent(bool includeMissing)
    {
        var component = new BehaviourComponent(8);
        component.AddProperty(new SerializedProperty("speed", SerializedTypeEnum.Integer, 3, "int", null));
        component.AddProperty(new SerializedProperty("hidden", SerializedTypeEnum.Integer, 4, "int", null));
        component.AddProperty(new SerializedProperty("owned", SerializedTypeEnum.Integer, 5, "int", null));
        if (includeMissing)
        {
            component.AddProperty(new SerializedProperty("missing", SerializedTypeEnum.Integer, 6, "int", null));
        }
        return component;
    }
}
