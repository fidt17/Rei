using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.Editor.Settings;

public partial class ProjectRenderingSettingsPage : UserControl
{
    public ProjectRenderingSettingsPage()
    {
        InitializeComponent();
        AutomationProperties.SetName(DirectionalResolutionPicker, "Directional shadow map resolution");
        AutomationProperties.SetName(SpotResolutionPicker, "Spot shadow map resolution");
        AutomationProperties.SetName(CascadeBoundaries, "Cascade splits");
    }
}
