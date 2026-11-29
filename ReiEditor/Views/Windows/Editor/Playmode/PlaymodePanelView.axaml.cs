using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Markup.Xaml;

namespace ReiEditor.Views.Windows.Editor.Playmode;

public partial class PlaymodePanelView : UserControl
{
	public PlaymodePanelView()
	{
		InitializeComponent();
        AutomationProperties.SetName(this.GetControl<Button>("PlayButton"), "Play");
        AutomationProperties.SetName(this.GetControl<Button>("StopButton"), "Stop");
	}

	private void InitializeComponent()
	{
		AvaloniaXamlLoader.Load(this);
	}
}