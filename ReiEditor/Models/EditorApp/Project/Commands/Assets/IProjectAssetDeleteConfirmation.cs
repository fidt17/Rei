using System.Collections.Generic;
using System.Threading.Tasks;

namespace ReiEditor.Models.EditorApp.Project.Commands.Assets;

public interface IProjectAssetDeleteConfirmation
{
    Task<bool> ConfirmAsync(IReadOnlyList<ProjectAssetCommandTarget> targets);
}
