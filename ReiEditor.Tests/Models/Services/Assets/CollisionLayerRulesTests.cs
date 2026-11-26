using ReiEditor.Models.Services.Assets.DataAssets;

namespace ReiEditor.Tests.Models.Services.Assets;

public sealed class CollisionLayerRulesTests
{
    [Fact]
    public void RenamingAndEditingPairsPreservesLayerIdsAcrossSerialization()
    {
        var rules = CollisionLayerRules.Read("")!;
        Assert.True(rules.IsEnabled(0, 0));
        Assert.True(rules.SetName(8, "Player"));
        Assert.True(rules.SetName(9, "World"));
        Assert.True(rules.SetName(9, "Hazards"));
        Assert.False(rules.SetName(10, "HAZARDS"));
        rules.SetEnabled(9, 8, false);

        var persisted = CollisionLayerRules.Read(rules.Write())!;
        Assert.Equal(new[] {0, 1, 2, 4, 5, 8, 9}, persisted.AllLayers.Select(layer => layer.Id));
        Assert.Equal("Hazards", persisted.Layers[1].Name);
        Assert.False(persisted.IsEnabled(8, 9));
        Assert.False(persisted.IsEnabled(9, 8));
        Assert.True(persisted.IsEnabled(0, 9));
        persisted.SetEnabled(8, 9, true);
        Assert.True(persisted.IsEnabled(9, 8));
    }

    [Fact]
    public void BuiltInSlotsAreFixedAndClearingUserSlotRemovesItsRules()
    {
        var rules = CollisionLayerRules.Read("")!;
        Assert.Equal(new[] {"Default", "TransparentFX", "Ignore Raycast", "Water", "UI"},
            rules.AllLayers.Select(layer => layer.Name));
        Assert.False(rules.SetName(3, "Reserved"));
        Assert.False(rules.SetName(7, "Reserved"));
        Assert.False(rules.SetName(32, "Out of range"));
        Assert.True(rules.SetName(31, "Last slot"));
        rules.SetEnabled(2, 31, false);
        Assert.True(rules.SetName(31, ""));
        Assert.True(rules.SetName(31, "Reused slot"));
        Assert.True(CollisionLayerRules.Read(rules.Write())!.IsEnabled(2, 31));
    }

    [Theory]
    [InlineData("{}")]
    [InlineData("{\"layers\":[],\"disabled\":[[0,3]]}")]
    [InlineData("{\"layers\":[{\"id\":0,\"name\":\"Reserved\"}],\"disabled\":[]}")]
    public void RejectsInvalidRules(string json) => Assert.Null(CollisionLayerRules.Read(json));
}
