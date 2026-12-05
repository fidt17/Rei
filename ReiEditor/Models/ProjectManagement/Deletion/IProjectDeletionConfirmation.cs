using System.Threading.Tasks;

namespace ReiEditor.Models.ProjectManagement.Deletion;

public interface IProjectDeletionConfirmation
{
    Task<bool> Confirm(Project project);
}
