using System.Threading.Tasks;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Views.DesignSystem.Controls;

namespace ReiEditor.Models.ProjectManagement.Deletion;

public sealed class ProjectDeletionConfirmation(IMainWindowService mainWindow) : IProjectDeletionConfirmation
{
    public Task<bool> Confirm(Project project)
    {
        var dialog = new ReiConfirmationDialog(
            "Delete project?",
            "The project folder and all its contents will be permanently deleted from disk.",
            project.ProjectName,
            project.GetDirectoryPath(),
            "Delete project",
            isDestructive: true);
        return dialog.ShowDialog<bool>(mainWindow.GetMainWindow());
    }
}
