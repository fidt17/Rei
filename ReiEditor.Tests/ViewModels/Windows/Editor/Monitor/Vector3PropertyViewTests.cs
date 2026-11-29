using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Themes.Fluent;
using Avalonia.VisualTree;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Views.Controls.TextBoxes;
using ReiEditor.Views.Windows.Editor.Monitor.Drawers.Property.Custom;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

[Collection(HeadlessCollection.NAME)]
public sealed class Vector3PropertyViewTests
{
    [AvaloniaTheory]
    [InlineData(340)]
    [InlineData(480)]
    public void AxisFieldsShareAvailableWidthAndReachRightInset(int width)
    {
        var app = Application.Current!;
        var theme = new FluentTheme();
        var legacy = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/Resources/Styles.axaml") };
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(theme);
        app.Styles.Add(legacy);
        app.Styles.Add(graphite);
        var view = new Vector3PropertyView();
        var window = new Window { Width = width, Height = 120, Content = view };
        try
        {
            window.Show();
            window.UpdateLayout();

            var fields = view.GetVisualDescendants().OfType<ReiTextBox>().ToArray();
            Assert.Equal(3, fields.Length);
            Assert.True(fields.All(field => field.Bounds.Width > 40));
            Assert.InRange(fields.Max(field => field.Bounds.Width) - fields.Min(field => field.Bounds.Width), 0, 1);
            var lastField = fields[^1];
            var lastRight = lastField.TranslatePoint(new Point(lastField.Bounds.Width, 0), view)!.Value.X;
            Assert.Equal(1, view.Bounds.Width - lastRight, precision: 1);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(legacy);
            app.Styles.Remove(theme);
        }
    }
}
