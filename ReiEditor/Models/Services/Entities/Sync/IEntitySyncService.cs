namespace ReiEditor.Models.Services.Entities.Sync;

public interface IEntitySyncService
{
    public void UpdateEntityState(GameEntity entity);
    public void UpdateEntityStates(System.Collections.Generic.IEnumerable<GameEntity> entities)
    {
        foreach (var entity in entities) UpdateEntityState(entity);
    }
}
