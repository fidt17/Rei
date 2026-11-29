using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.Editor.Playmode;

public partial class PlayWindow : UserControl
{
    private const double RENDER_MODE_SUMMARY_MIN_WIDTH = 480;

    public PlayWindow()
    {
        InitializeComponent();
        AutomationProperties.SetName(ViewSettings, "View settings");
    }

    private void OnToolbarSizeChanged(object? sender, SizeChangedEventArgs e) =>
        RenderModeSummary.IsVisible = e.NewSize.Width >= RENDER_MODE_SUMMARY_MIN_WIDTH;
}
