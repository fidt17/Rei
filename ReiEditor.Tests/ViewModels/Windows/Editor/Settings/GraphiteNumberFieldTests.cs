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
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Views.DesignSystem.Controls;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Settings;

[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
public sealed class GraphiteNumberFieldTests
{
    [AvaloniaFact]
    public void PhysicsNumberFieldsHaveOneGraphiteFrameAndRetainNumericInput()
    {
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var legacy = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(fluent);
        app.Styles.Add(legacy);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);

        var axis = new ReiNumberField { Unit = "Y", Value = -9.81m, Width = 76, Minimum = -10000, Maximum = 10000 };
        var scalar = new ReiNumberField { Value = 60, Width = 96, Minimum = 1, Maximum = 1000 };
        var content = new StackPanel { Spacing = 8, Margin = new Thickness(16) };
        content.Children.Add(axis);
        content.Children.Add(scalar);
        var window = new Window { Content = content, Width = 320, Height = 160 };
        window.Classes.Add("rei");
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();

            var frame = Assert.Single(axis.GetVisualDescendants().OfType<Border>(), part => part.Name == "Frame");
            var editor = Assert.Single(axis.GetVisualDescendants().OfType<TextBox>(), part => part.Name == "PART_TextBox");
            var innerBorder = Assert.Single(editor.GetVisualDescendants().OfType<Border>(), part => part.Name == "PART_BorderElement");
            Assert.Equal(30, axis.Bounds.Height);
            Assert.Equal(axis.Bounds.Height, scalar.Bounds.Height);
            Assert.Equal(new CornerRadius(6), frame.CornerRadius);
            Assert.Equal(new Thickness(1), frame.BorderThickness);
            Assert.Equal(new Thickness(0), innerBorder.BorderThickness);
            Assert.Equal(Colors.Transparent, Assert.IsAssignableFrom<ISolidColorBrush>(innerBorder.Background).Color);
            Assert.Equal(Color.Parse("#696864"), Assert.IsAssignableFrom<ISolidColorBrush>(frame.BorderBrush).Color);
            Assert.Single(axis.GetVisualDescendants().OfType<TextBlock>(), part => part.Text == "Y" && part.IsEffectivelyVisible);
            Assert.False(Assert.Single(scalar.GetVisualDescendants().OfType<Border>(), part => part.Name == "UnitSuffix").IsEffectivelyVisible);
            Assert.Empty(axis.GetVisualDescendants().OfType<Button>());

            Assert.True(editor.Focus(NavigationMethod.Tab));
            Assert.Equal(Color.Parse("#E7E6E2"), Assert.IsAssignableFrom<ISolidColorBrush>(frame.BorderBrush).Color);
            var separator = (axis.NumberFormat ?? System.Globalization.CultureInfo.CurrentCulture.NumberFormat).NumberDecimalSeparator;
            ReplaceAndCommit(window, editor, $"-7{separator}25");
            Assert.Equal(-7.25m, axis.Value);
            ReplaceAndCommit(window, editor, "abc");
            Assert.Equal(-7.25m, axis.Value);
        }
        finally
        {
            window.Close();
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(legacy);
            app.Styles.Remove(fluent);
        }
    }

    private static void ReplaceAndCommit(Window window, TextBox editor, string text)
    {
        editor.SelectAll();
        window.KeyTextInput(text);
        window.KeyPress(Key.Enter, RawInputModifiers.None);
        window.KeyRelease(Key.Enter, RawInputModifiers.None);
    }
}
