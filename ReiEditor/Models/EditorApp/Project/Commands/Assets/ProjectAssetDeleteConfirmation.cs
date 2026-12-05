using System.Collections.Generic;
using System.Threading.Tasks;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Views.Windows.Editor.Project.AssetCreation;

namespace ReiEditor.Models.EditorApp.Project.Commands.Assets;

public sealed class ProjectAssetDeleteConfirmation(IMainWindowService mainWindow) : IProjectAssetDeleteConfirmation
{
    public Task<bool> ConfirmAsync(IReadOnlyList<ProjectAssetCommandTarget> targets)
    {
        if (targets.Count == 0) return Task.FromResult(false);
        return new DeleteProjectItemsDialog(targets).ShowDialog<bool>(mainWindow.GetMainWindow());
    }
}
