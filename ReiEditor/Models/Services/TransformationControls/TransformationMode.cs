namespace ReiEditor.Models.Services.TransformationControls;

public enum TransformationMode
{
    Movement = 0,
    Scale = 1,
    Rotation = 2,
    RectTransform = 3,
    EditBoxCollider = 4,
    EditSphereCollider = 5,
    EditCapsuleCollider = 6
}

internal static class TransformationModeExtensions
{
    public static bool IsColliderEditMode(this TransformationMode mode) =>
        mode is TransformationMode.EditBoxCollider or TransformationMode.EditSphereCollider or TransformationMode.EditCapsuleCollider;
}
