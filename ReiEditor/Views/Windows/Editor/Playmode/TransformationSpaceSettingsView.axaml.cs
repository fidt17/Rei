using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.Editor.Playmode;

public partial class TransformationSpaceSettingsView : UserControl
{
    public TransformationSpaceSettingsView()
    {
        InitializeComponent();
        AutomationProperties.SetName(MoveTool, "Move");
        AutomationProperties.SetName(ScaleTool, "Scale");
        AutomationProperties.SetName(RotateTool, "Rotate");
        AutomationProperties.SetName(RectTransformTool, "Rect Transform");
    }
}