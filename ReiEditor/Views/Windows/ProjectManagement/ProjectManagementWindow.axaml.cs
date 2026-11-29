using Avalonia.Automation;
using Avalonia.Controls;

namespace ReiEditor.Views.Windows.ProjectManagement;

public partial class ProjectManagementWindow : Window
{
	public ProjectManagementWindow()
	{
		InitializeComponent();
        AutomationProperties.SetName(this.GetControl<Button>("SettingsButton"), "Editor settings");
	}
}