using Avalonia;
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
using ReiEditor.Models.Services.Assets;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.ViewModels.Controls.Assets;
using ReiEditor.Views.Controls.Assets;
using ReiEditor.Views.DesignSystem.Controls;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

[Collection(HeadlessCollection.NAME)]
public sealed class AssetPickerGraphiteTests
{
    [AvaloniaFact]
    public void PickerOpensGraphiteSearchAndScrollsItsResults()
    {
        var app = Application.Current!;
        var theme = new FluentTheme();
        var legacy = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(theme);
        app.Styles.Add(legacy);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);

        var registry = new AssetRegistry(new TestLogger<AssetRegistry>());
        using var vm = new AssetPickerViewModel(registry, Enumerable.Range(1, 22)
            .Select(id => new AssetPickerViewModel.Entry($"Material {id}", $"C:/Assets/{id}.mat", id.ToString())), null);
        var window = new Window { Width = 400, Height = 450 };
        try
        {
            var picker = new AssetPickerView { DataContext = vm };
            window.Content = picker;
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var select = picker.GetControl<Button>("SelectButton");
            var field = picker.GetControl<Border>("LabelBorder");
            var name = picker.GetControl<TextBlock>("AssetLabel");
            Assert.Equal(AssetPickerViewModel.EmptyAssetName, name.Text);
            Assert.Equal(TextTrimming.CharacterEllipsis, name.TextTrimming);
            Assert.Equal(30, field.Bounds.Height);
            Assert.Equal(Color.Parse("#151515"), ColorOf(field.Background));
            Assert.Equal(Color.Parse("#696864"), ColorOf(field.BorderBrush));

            vm.SyncSelectedAsset("1");
            Assert.Equal("Material 1", name.Text);
            var center = field.TranslatePoint(new Point(field.Bounds.Width / 2, field.Bounds.Height / 2), window)!.Value;
            window.MouseMove(center);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(Color.Parse("#AEABA7"), ColorOf(field.BorderBrush));

            Assert.True(field.Focus(NavigationMethod.Tab));
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(Color.Parse("#E7E6E2"), ColorOf(field.BorderBrush));

            vm.SyncSelectedAsset("missing");
            Assert.Equal(AssetPickerViewModel.MissingAssetName, name.Text);
            Assert.Equal(Color.Parse("#E87879"), ColorOf(name.Foreground));
            Assert.Equal(Color.Parse("#E7E6E2"), ColorOf(field.BorderBrush));
            Assert.True(select.Focus());
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(Color.Parse("#E87879"), ColorOf(field.BorderBrush));

            vm.ClearAsset();
            window.MouseMove(new Point(1, 1));
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(AssetPickerViewModel.EmptyAssetName, name.Text);
            Assert.Equal(Color.Parse("#F0EFEC"), ColorOf(name.Foreground));
            Assert.Equal(Color.Parse("#696864"), ColorOf(field.BorderBrush));

            Assert.IsType<ReiToolTip>(ToolTip.GetTip(select));
            Assert.Equal(Colors.Transparent, ColorOf(select.Background));
            var flyout = Assert.IsType<Flyout>(select.Flyout);
            flyout.ShowAt(select);
            Dispatcher.UIThread.RunJobs();

            var popup = Assert.IsType<StackPanel>(flyout.Content);
            var input = Assert.Single(popup.GetVisualDescendants().OfType<TextBox>());
            Assert.Equal(30, input.Bounds.Height);
            var inputBorder = Assert.Single(input.GetVisualDescendants().OfType<Border>(), border => border.Name == "PART_BorderElement");
            Assert.Equal(Color.Parse("#151515"), ColorOf(inputBorder.Background));
            var results = Assert.Single(popup.Children.OfType<ScrollViewer>());
            var scrollBar = Assert.Single(results.GetVisualDescendants().OfType<ScrollBar>(),
                bar => bar.Name == "PART_VerticalScrollBar" && bar.TemplatedParent == results);
            Assert.True(scrollBar.IsEffectivelyVisible);
            Assert.Equal(12, scrollBar.Bounds.Width);
            var result = results.GetVisualDescendants().OfType<Button>().First();
            var presenter = Assert.Single(result.GetVisualDescendants().OfType<ContentPresenter>(), item => item.Name == "PART_ContentPresenter");
            Assert.Equal(Colors.Transparent, ColorOf(presenter.Background));
            flyout.Hide();

            var check = new CheckBox { Classes = { "rei-inspector-checkbox" }, IsChecked = true };
            var dropdown = new ComboBox { Classes = { "rei-dropdown" }, ItemsSource = new[] { "Perspective", "Orthographic" }, SelectedIndex = 0 };
            window.Content = new StackPanel { Children = { check, dropdown } };
            window.UpdateLayout();
            Assert.Equal(dropdown.Bounds.Height, check.Bounds.Height);
            var box = Assert.Single(check.GetVisualDescendants().OfType<Border>(), part => part.Name == "Box");
            Assert.Equal(Color.Parse("#E7E6E2"), ColorOf(box.Background));
            var tick = Assert.Single(check.GetVisualDescendants().OfType<Avalonia.Controls.Shapes.Path>(), part => part.Name == "Tick");
            Assert.Equal(1, tick.Opacity);
            Assert.Equal(Color.Parse("#151515"), ColorOf(dropdown.Background));
            dropdown.IsDropDownOpen = true;
            Dispatcher.UIThread.RunJobs();
            var dropdownPopup = Assert.Single(dropdown.GetVisualDescendants().OfType<Popup>(), part => part.Name == "PART_Popup");
            Assert.True(dropdownPopup.IsOpen);
            Assert.Equal(Color.Parse("#232323"), ColorOf(Assert.IsType<Border>(dropdownPopup.Child).Background));
            dropdown.IsDropDownOpen = false;
        }
        finally
        {
            window.Close();
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(legacy);
            app.Styles.Remove(theme);
        }
    }

    private static Color ColorOf(IBrush? brush) => Assert.IsAssignableFrom<ISolidColorBrush>(brush).Color;
}
