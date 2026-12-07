using System;

namespace ReiEditor.Models.Services.Build;

internal static class EditorBuildConfiguration
{
    public static BuildConfigurationEnum Current { get; } =
        string.Equals(Environment.GetEnvironmentVariable("REI_EDITOR_BUILD_CONFIGURATION"), "Debug", StringComparison.OrdinalIgnoreCase)
            ? BuildConfigurationEnum.EditorDebug
            : BuildConfigurationEnum.EditorRelease;

    public static bool IsEditor(BuildConfigurationEnum configuration) =>
        configuration is BuildConfigurationEnum.EditorDebug or BuildConfigurationEnum.EditorRelease;
}
