using System.Threading.Tasks;

namespace ReiEditor.Models.Services.Assets.DataAssets;

public interface IDefaultProjectDataAssetsService
{
    Task EnsureRendererSettings();
    Task EnsurePhysicsMaterial();
    Task EnsurePhysicsSettings();
}
