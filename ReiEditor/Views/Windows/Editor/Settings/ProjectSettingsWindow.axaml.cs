using System;
using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using ReiEditor.Views.DesignSystem.Controls;

namespace ReiEditor.Views.Windows.Editor.Settings;

public partial class ProjectSettingsWindow : Window
{
    public ProjectSettingsWindow()
    {
        InitializeComponent();
        AutomationProperties.SetName(Sections, "Settings sections");
        Closed += (_, _) =>
        {
            foreach (var item in Sections.Items.OfType<ListBoxItem>())
            {
                if (item.Tag is Lazy<Control> { IsValueCreated: true } page)
                    (page.Value.DataContext as IDisposable)?.Dispose();
            }
        };
    }

    internal void AddSection(string title, string iconResource, Func<Control> createPage)
    {
        var icon = new PathIcon { Width = 15, Height = 15, VerticalAlignment = VerticalAlignment.Center };
        if (this.TryFindResource(iconResource, out var resource) && resource is Geometry geometry) icon.Data = geometry;
        var label = new TextBlock { Text = title };
        label.Classes.Add("rei-navigation-label");

        var content = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 9 };
        content.Children.Add(icon);
        content.Children.Add(label);
        var item = new ListBoxItem { Content = content, Tag = new Lazy<Control>(createPage) };
        item.Classes.Add("rei-tooltip-target");
        AutomationProperties.SetName(item, title);
        ToolTip.SetTip(item, new ReiToolTip { Content = title });
        Sections.Items.Add(item);
    }

    internal void SelectFirstSection() => Sections.SelectedIndex = 0;

    private void OnSectionChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (!ReferenceEquals(e.Source, Sections)) return;
        Sidebar.Content = Sections.SelectedItem is ListBoxItem { Tag: Lazy<Control> page } ? page.Value : null;
    }
}
