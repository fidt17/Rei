using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Tests.Infrastructure.Headless;

namespace ReiEditor.Tests.Views.DesignSystem;

[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
public sealed class GraphiteTextSelectionTests
{
    [AvaloniaFact]
    public void EditableAndSelectableTextUseGraphiteSelectionColors()
    {
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/"))
        {
            Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml")
        };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);

        var input = new TextBox { Text = "NewShader" };
        input.Classes.Add("rei-text-field");
        var readOnly = new SelectableTextBlock { Text = "Build output" };
        var stack = new StackPanel();
        stack.Children.Add(input);
        stack.Children.Add(readOnly);
        var window = new Window { Content = stack, Width = 320, Height = 120 };
        window.Classes.Add("rei");
        window.Resources.Add("Rei.Font.Body", FontFamily.Default);
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            Assert.True(input.Focus());
            input.SelectAll();

            Assert.Equal(input.Text, input.SelectedText);
            Assert.Equal(Color.Parse("#474747"), Assert.IsAssignableFrom<ISolidColorBrush>(input.SelectionBrush).Color);
            Assert.Equal(Color.Parse("#F0EFEC"), Assert.IsAssignableFrom<ISolidColorBrush>(input.SelectionForegroundBrush).Color);
            Assert.Equal(Color.Parse("#474747"), Assert.IsAssignableFrom<ISolidColorBrush>(readOnly.SelectionBrush).Color);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }
}
