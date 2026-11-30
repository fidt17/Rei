using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Markup.Xaml;

namespace ReiEditor.Views.Windows.Editor.Settings;

public partial class EditorSettingsWindowView : Window
{
    public EditorSettingsWindowView()
    {
        AvaloniaXamlLoader.Load(this);
        AutomationProperties.SetName(this.GetControl<TextBox>("MsBuildPathField"), "MSBuild path");
        AutomationProperties.SetName(this.GetControl<TextBox>("TextEditorPathField"), "Text editor path");
        AutomationProperties.SetName(this.GetControl<Button>("BrowseMsBuild"), "Browse for MSBuild");
        AutomationProperties.SetName(this.GetControl<Button>("BrowseTextEditor"), "Browse for text editor");
#if DEBUG
        this.AttachDevTools();
#endif
    }
}
