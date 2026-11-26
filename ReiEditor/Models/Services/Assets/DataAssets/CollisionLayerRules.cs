using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace ReiEditor.Models.Services.Assets.DataAssets;

internal sealed class CollisionLayerRules
{
    internal const string PROPERTY = "_rules";
    internal const int SLOT_COUNT = 32;
    internal const int FIRST_USER_LAYER = 8;
    internal const int LAST_ID = SLOT_COUNT - 1;
    private static readonly Layer[] BUILT_IN_LAYERS =
    [
        new(0, "Default"), new(1, "TransparentFX"), new(2, "Ignore Raycast"), new(4, "Water"), new(5, "UI")
    ];
    private static readonly JsonSerializerOptions JSON_OPTIONS = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };

    internal sealed record Layer(int Id, string Name);

    public CollisionLayerRules() { }
    [JsonRequired] public List<Layer> Layers { get; init; } = new();
    [JsonRequired] public List<int[]> Disabled { get; init; } = new();
    [JsonIgnore] public IEnumerable<Layer> AllLayers => BUILT_IN_LAYERS.Concat(Layers.OrderBy(layer => layer.Id));

    internal static CollisionLayerRules? Read(object? value)
    {
        if (value is null or "") return new();
        if (value is not string json) return null;
        try
        {
            var rules = JsonSerializer.Deserialize<CollisionLayerRules>(json, JSON_OPTIONS);
            if (rules?.Layers == null || rules.Disabled == null) return null;
            var ids = BUILT_IN_LAYERS.Select(layer => layer.Id).ToHashSet();
            var names = new HashSet<string>(BUILT_IN_LAYERS.Select(layer => layer.Name), StringComparer.OrdinalIgnoreCase);
            if (rules.Layers.Any(layer => layer == null || layer.Id is < FIRST_USER_LAYER or > LAST_ID || !ids.Add(layer.Id) ||
                string.IsNullOrWhiteSpace(layer.Name) || !names.Add(layer.Name))) return null;
            if (rules.Disabled.Any(pair => pair?.Length != 2 || !ids.Contains(pair[0]) || !ids.Contains(pair[1]))) return null;
            return rules;
        }
        catch (JsonException)
        {
            return null;
        }
    }

    internal string Write() => JsonSerializer.Serialize(this, JSON_OPTIONS);

    internal bool IsEnabled(int first, int second) => !Disabled.Any(pair => IsPair(pair, first, second));

    internal void SetEnabled(int first, int second, bool enabled)
    {
        Disabled.RemoveAll(pair => IsPair(pair, first, second));
        if (!enabled) Disabled.Add(new[] {Math.Min(first, second), Math.Max(first, second)});
    }

    internal bool SetName(int id, string name)
    {
        if (id is < FIRST_USER_LAYER or > LAST_ID) return false;
        name = name.Trim();
        if (AllLayers.Any(layer => layer.Id != id && layer.Name.Equals(name, StringComparison.OrdinalIgnoreCase))) return false;

        var index = Layers.FindIndex(layer => layer.Id == id);
        if (name.Length == 0)
        {
            if (index < 0) return false;
            Layers.RemoveAt(index);
            Disabled.RemoveAll(pair => pair[0] == id || pair[1] == id);
        }
        else if (index < 0)
        {
            Layers.Add(new Layer(id, name));
        }
        else
        {
            if (Layers[index].Name == name) return false;
            Layers[index] = new Layer(id, name);
        }
        return true;
    }

    private static bool IsPair(int[] pair, int first, int second) =>
        pair[0] == first && pair[1] == second || pair[0] == second && pair[1] == first;
}
