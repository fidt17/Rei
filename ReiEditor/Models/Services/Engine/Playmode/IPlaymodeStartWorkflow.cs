using System.Threading;
using System.Threading.Tasks;

namespace ReiEditor.Models.Services.Engine.Playmode;

public interface IPlaymodeStartWorkflow
{
    bool IsStarting { get; }

    Task<bool> StartAsync(CancellationToken cancellationToken = default);
}
