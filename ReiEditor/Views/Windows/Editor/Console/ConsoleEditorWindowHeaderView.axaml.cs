using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.Editor.Console;

public partial class ConsoleEditorWindowHeaderView : UserControl
{
    public ConsoleEditorWindowHeaderView()
    {
        InitializeComponent();
        AutomationProperties.SetName(DebugFilter, "Debug");
        AutomationProperties.SetName(InfoFilter, "Info");
        AutomationProperties.SetName(WarningFilter, "Warning");
        AutomationProperties.SetName(ErrorFilter, "Error");
    }
}
