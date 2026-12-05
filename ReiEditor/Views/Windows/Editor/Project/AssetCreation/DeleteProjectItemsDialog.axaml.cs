using System.Collections.Generic;
using System.IO;
using Avalonia.Controls;
using ReiEditor.Models.EditorApp.Project.Commands.Assets;
using ReiEditor.Utils;

namespace ReiEditor.Views.Windows.Editor.Project.AssetCreation;

public sealed partial class DeleteProjectItemsDialog : Window
{
    public DeleteProjectItemsDialog()
    {
        InitializeComponent();
        Surface.CancelCommand = new RelayCommand(() => Close(false));
        Surface.ConfirmCommand = new RelayCommand(() => Close(true));
    }

    internal DeleteProjectItemsDialog(IReadOnlyList<ProjectAssetCommandTarget> targets) : this()
    {
        var single = targets.Count == 1;
        var type = single ? (targets[0].IsDirectory ? "folder" : "asset") : "items";
        Title = Surface.Heading = $"Delete {type}?";
        Message.Text = single
            ? $"This {type} will be moved to the Windows Recycle Bin."
            : $"{targets.Count} selected items will be moved to the Windows Recycle Bin.";

        ItemName.IsVisible = ItemPath.IsVisible = single;
        if (!single) return;
        ItemPath.Text = targets[0].FullPath;
        ItemName.Text = Path.GetFileName(Path.TrimEndingDirectorySeparator(targets[0].FullPath));
    }
}
