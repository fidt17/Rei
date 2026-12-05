using Avalonia.Controls;
using ReiEditor.Utils;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed partial class ReiConfirmationDialog : Window
{
    public ReiConfirmationDialog()
    {
        InitializeComponent();
        Surface.CancelCommand = new RelayCommand(() => Close(false));
        Surface.ConfirmCommand = new RelayCommand(() => Close(true));
    }

    public ReiConfirmationDialog(string heading, string message, string targetName, string targetPath, string confirmLabel, bool isDestructive = false) : this()
    {
        Title = Surface.Heading = heading;
        Message.Text = message;
        TargetName.Text = targetName;
        TargetPath.Text = targetPath;
        Surface.ConfirmLabel = confirmLabel;
        Surface.IsDestructive = isDestructive;
    }
}
