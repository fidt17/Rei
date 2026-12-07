namespace ReiEditor.Models.Services.Build;

public interface IEditorBuildOutputService
{
    EditorBuildOutput GetLiveOutput(BuildConfigurationEnum? configuration = null);
    EditorBuildOutput PrepareStagingOutput();
    void SeedStagingClientOutputFromLive(EditorBuildOutput stagingOutput);
    void PromoteStagingOutput(EditorBuildOutput stagingOutput);
    void CleanupStagingOutput();
}
