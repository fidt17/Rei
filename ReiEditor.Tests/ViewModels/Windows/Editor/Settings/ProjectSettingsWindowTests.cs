using Avalonia;
using Avalonia.Automation;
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
using ReiEditor.Models.EditorApp.Selection;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Common;
using ReiEditor.ViewModels.Windows.Editor.Commands;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers;
using ReiEditor.ViewModels.Windows.Editor.Settings;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.Editor.Settings;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Settings;

[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "ViewModels")]
public sealed class ProjectSettingsWindowTests
{
    private sealed class TestMainWindowService(Window owner) : IMainWindowService
    {
        public event Action? ActivatedEvent { add { } remove { } }
        public event Action? DeactivatedEvent { add { } remove { } }
        public Window GetMainWindow() => owner;
        public void ShowMainWindow(Window window) => throw new NotSupportedException();
        public void ShowDialog(Window window) => throw new InvalidOperationException("Project Settings must leave the owner interactive.");
    }

    private sealed class TestDataAssetService : IDataAssetService
    {
        public List<string> Requested { get; } = new();

        public Task<DataAsset?> Load(string assetId)
        {
            Requested.Add(assetId);
            var physics = new DataAsset();
            var rules = new CollisionLayerRules();
            for (var id = 8; id < 20; id++) rules.SetName(id, $"Layer {id}");
            physics.AddProperty(new SerializedProperty("_rules", SerializedTypeEnum.String, rules.Write(), "string", null));
            foreach (var axis in new[] { "X", "Y", "Z" })
                physics.AddProperty(new SerializedProperty("_gravity" + axis, SerializedTypeEnum.Float, axis == "Y" ? -9.81f : 0, "f32", null));
            foreach (var name in new[] { "_stepsPerSecond", "_maxStepsPerFrame", "_maxBodies" })
                physics.AddProperty(new SerializedProperty(name, SerializedTypeEnum.Integer, 60, "i32", null));
            return Task.FromResult<DataAsset?>(physics);
        }

        public Task<DataAsset?> Create(int dataAssetTypeId, string projectPath) => throw new NotSupportedException();
        public bool TryGetDataAssetTypeId(string assetId, out int dataAssetTypeId) => throw new NotSupportedException();
        public bool TrySetProperty(DataAsset asset, string propertyName, object? value, out bool runtimeSynced) => throw new NotSupportedException();
        public bool TryQueueRuntimePreview(DataAsset asset) => false;
        public bool TrySyncRuntime(DataAsset asset) => throw new NotSupportedException();
    }

    private sealed class TestRenderingFactory : IFactory<DataAssetMonitorDrawerViewModel>
    {
        public List<string> Requested { get; } = new();
        public DataAssetMonitorDrawerViewModel Drawer { get; } = new();
        public DataAssetMonitorDrawerViewModel CreateInstance() => throw new NotSupportedException();
        public DataAssetMonitorDrawerViewModel CreateInstance(params object[] parameters)
        {
            Requested.Add(Assert.IsAssignableFrom<IAssetSelectable>(Assert.Single(parameters)).AssetId);
            return Drawer;
        }
    }

    private sealed class PageLifetime : BaseViewModel
    {
        public int DisposeCount { get; private set; }
        public override void Dispose() => DisposeCount++;
    }

    [Theory]
    [InlineData(0, -10, 1)]
    [InlineData(0, 40, 24)]
    [InlineData(1, 3, 7.25)]
    [InlineData(1, 35.562, 35.56)]
    [InlineData(2, 120, 99)]
    public void CascadeHandlesStayOrderedAndInsideTheShadowRange(int index, double requested, double expected)
    {
        Assert.Equal(expected, ProjectRenderingSettingsViewModel.ClampSplit(new[] { 6.25, 25.0, 56.25 }, index, requested));
    }

    [AvaloniaFact]
    public void GraphiteProjectSettingsKeepsSeparatePagesAndPinnedMatrixLabels()
    {
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);
        app.Resources.Add("Rei.Font.Heading", FontFamily.Default);

        var ownerClicks = 0;
        var ownerButton = new Button { Content = "Scene input" };
        ownerButton.Click += (_, _) => ownerClicks++;
        var owner = new Window { Width = 600, Height = 450, Content = ownerButton };
        var main = new TestMainWindowService(owner);
        var assets = new TestDataAssetService();
        var renderingFactory = new TestRenderingFactory();
        var renderLifetime = new PageLifetime();
        renderingFactory.Drawer.Properties.Add(renderLifetime);
        var command = new OpenProjectSettingsCommand(main, assets, null!, renderingFactory);
        try
        {
            owner.Show();
            command.Execute(null);
            var window = Assert.IsType<ProjectSettingsWindow>(Assert.Single(owner.OwnedWindows));
            Layout(window);

            Assert.True(window.CanResize);
            var ownerPoint = ownerButton.TranslatePoint(new Point(5, 5), owner)!.Value;
            owner.MouseDown(ownerPoint, MouseButton.Left);
            owner.MouseUp(ownerPoint, MouseButton.Left);
            Assert.Equal(1, ownerClicks);
            Assert.True(window.IsVisible);

            command.Execute(null);
            Assert.Same(window, Assert.Single(owner.OwnedWindows));

            var sidebar = window.GetControl<ReiSidebarLayout>("Sidebar");
            var sections = window.GetControl<ListBox>("Sections");
            var physics = Assert.IsType<ProjectPhysicsSettingsPage>(sidebar.Content);
            Assert.True(command.CanExecute(null));
            Assert.Equal(SpecialAssetIds.PHYSICS_SETTINGS, Assert.Single(assets.Requested));
            Assert.Empty(renderingFactory.Requested);
            Assert.DoesNotContain("rail", sections.Classes);
            var physicsItem = Assert.IsType<ListBoxItem>(sections.SelectedItem);
            Assert.Equal("Physics", AutomationProperties.GetName(physicsItem));
            Assert.NotNull(Assert.Single(physicsItem.GetVisualDescendants().OfType<PathIcon>()).Data);

            window.Width = window.MinWidth;
            Layout(window);
            Assert.Contains("rail", sections.Classes);
            var labels = physics.GetControl<ItemsControl>("MatrixRowLabels");
            var matrix = physics.GetControl<ScrollViewer>("MatrixScroll");
            var labelsOrigin = labels.TranslatePoint(default, window);
            Assert.True(matrix.Extent.Width > matrix.Viewport.Width);
            matrix.Offset = new Vector(100, 0);
            Layout(window);
            Assert.True(matrix.Offset.X > 0);
            Assert.Equal(labelsOrigin, labels.TranslatePoint(default, window));
            Assert.Contains(physics.GetControl<ItemsControl>("MatrixRows").GetVisualDescendants().OfType<CheckBox>(),
                pair => AutomationProperties.GetName(pair) == "Default / Default");

            sections.SelectedIndex = 1;
            Layout(window);
            var rendering = Assert.IsType<ProjectRenderingSettingsPage>(sidebar.Content);
            Assert.Same(renderingFactory.Drawer, Assert.IsType<ProjectRenderingSettingsViewModel>(rendering.DataContext).Profile);
            Assert.Equal(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS, Assert.Single(renderingFactory.Requested));
            sections.SelectedIndex = 0;
            Assert.Same(physics, sidebar.Content);
            sections.SelectedIndex = 1;
            Assert.Same(rendering, sidebar.Content);
            Assert.Single(renderingFactory.Requested);
            Assert.Single(assets.Requested);
            owner.Close();
            Assert.False(window.IsVisible);
            Assert.Equal(1, renderLifetime.DisposeCount);
        }
        finally
        {
            if (owner.IsVisible) owner.Close();
            app.Resources.Remove("Rei.Font.Heading");
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }

    private static void Layout(Window window)
    {
        Dispatcher.UIThread.RunJobs();
        window.UpdateLayout();
        Dispatcher.UIThread.RunJobs();
    }
}
