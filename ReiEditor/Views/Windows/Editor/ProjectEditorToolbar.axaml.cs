using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.Editor;

public sealed partial class ProjectEditorToolbar : UserControl
{
    private const double COMPACT_WIDTH = 580;

    public ProjectEditorToolbar()
    {
        InitializeComponent();
        var save = this.GetControl<Button>("SaveButton");
        var build = this.GetControl<Button>("BuildButton");
        var overflow = this.GetControl<Button>("OverflowButton");
        var buildMenuItem = this.GetControl<MenuItem>("BuildMenuItem");
        AutomationProperties.SetName(save, "Save");
        AutomationProperties.SetName(build, "Build");
        AutomationProperties.SetName(overflow, "More actions");

        SizeChanged += (_, args) =>
        {
            var compact = args.NewSize.Width < COMPACT_WIDTH;
            if (Classes.Contains("compact") == compact) return;

            Classes.Set("compact", compact);
            build.IsVisible = !compact;
            buildMenuItem.IsVisible = compact;
        };
    }
}
