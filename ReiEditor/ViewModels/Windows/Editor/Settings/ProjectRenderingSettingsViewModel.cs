using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;
using Newtonsoft.Json.Linq;
using ReactiveUI;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.ViewModels.Common;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;

namespace ReiEditor.ViewModels.Windows.Editor.Settings;

public sealed class ProjectRenderingSettingsViewModel : BaseViewModel
{
    private const double MIN_CASCADE_WIDTH = 1;
    private const string CASCADE_COUNT = "_directionalShadowCascades";
    private const string SHADOW_DISTANCE = "_directionalShadowDistance";
    private const string DIRECTIONAL_RESOLUTION = "_directionalShadowResolution";
    private const string SPOT_RESOLUTION = "_spotShadowResolution";
    private const string MSAA_SAMPLES = "_msaaSamples";
    private const string FRAME_RATE_LIMIT = "_frameRateLimit";
    private const string AMBIENT_OCCLUSION = "_ambientOcclusion";
    private static readonly int[] MsaaSamples = { 0, 2, 4, 8 };
    private static readonly int[] FrameRateLimits = { 0, 30, 60, 120 };

    private readonly DataAssetMonitorDrawerViewModel _profile;
    private readonly List<SerializedProperty> _subscriptions = new();
    private SerializedProperty? _preview;
    private JArray? _before;
    private bool _disposed;

    public DataAssetMonitorDrawerViewModel Profile => _profile;
    public IReadOnlyList<int> Resolutions { get; } = new[] { 512, 1024, 2048 };
    public IReadOnlyList<string> MsaaOptions { get; } = MsaaSamples.Select(samples => samples == 0 ? "Off" : $"{samples}×").ToArray();
    public IReadOnlyList<string> FrameRateLimitOptions { get; } =
        FrameRateLimits.Select(limit => limit == 0 ? "Unlimited" : $"{limit} FPS").ToArray();
    public ObservableCollection<BaseViewModel> QualityRows => Rows("_fxaa");
    public ObservableCollection<BaseViewModel> LightingRows => Rows(AMBIENT_OCCLUSION);
    public ObservableCollection<BaseViewModel> AdditionalLightRows => Rows("_maxPointLights", "_maxSpotLights", "_maxSpotShadowCasters");
    public ObservableCollection<BaseViewModel> ShadowRows => Rows(SHADOW_DISTANCE, CASCADE_COUNT);
    public ObservableCollection<BaseViewModel> TransitionRows => Rows("_cascadeBlendPercent", "_shadowDistanceFadePercent");
    public ObservableCollection<BaseViewModel> PostProcessingRows => Rows("_exposure", "_toneMapping");

    public int MsaaSelection
    {
        get => GetOptionIndex(MSAA_SAMPLES, MsaaSamples, 0);
        set => SetOptionByIndex(MSAA_SAMPLES, MsaaSamples, value);
    }

    public int FrameRateLimitSelection
    {
        get => GetOptionIndex(FRAME_RATE_LIMIT, FrameRateLimits, 60);
        set => SetOptionByIndex(FRAME_RATE_LIMIT, FrameRateLimits, value);
    }

    public int DirectionalResolution
    {
        get => GetResolution(DIRECTIONAL_RESOLUTION);
        set => SetResolution(DIRECTIONAL_RESOLUTION, value);
    }

    public int SpotResolution
    {
        get => GetResolution(SPOT_RESOLUTION);
        set => SetResolution(SPOT_RESOLUTION, value);
    }

    public int CascadeCount => Math.Clamp(Convert.ToInt32(Property(CASCADE_COUNT)?.Value ?? 2), 1, 4);
    public IReadOnlyList<double> CascadeSplits => ReadSplits(SplitProperty(CascadeCount), CascadeCount);
    public bool HasSplits => CascadeCount > 1;
    public string CascadeDistances
    {
        get
        {
            var distance = Convert.ToDouble(Property(SHADOW_DISTANCE)?.Value ?? 100);
            return string.Join("   ·   ", CascadeSplits.Select((split, i) => $"{i + 1}: {distance * split / 100:0.##} ({split:0.##}%)"));
        }
    }

    public ProjectRenderingSettingsViewModel(DataAssetMonitorDrawerViewModel profile)
    {
        _profile = profile;
        _ = AttachAfterLoad();
    }

    internal bool BeginSplitPreview(int index)
    {
        FinishSplitPreview();
        if (index < 0 || index >= CascadeCount - 1 || SplitProperty(CascadeCount) is not { } property) return false;
        _preview = property;
        _before = new JArray(RawSplits(property));
        _profile.BeginPropertyPreview(property);
        return true;
    }

    internal void MoveSplit(int index, double percent)
    {
        if (_preview == null || !ReferenceEquals(_preview, SplitProperty(CascadeCount))) return;
        var splits = CascadeSplits.ToArray();
        if (index < 0 || index >= splits.Length) return;
        splits[index] = ClampSplit(splits, index, percent);
        if (_preview.Value is List<SerializedProperty> children && children.Count == splits.Length)
        {
            for (var i = 0; i < splits.Length; i++)
                if (Convert.ToDouble(children[i].Value) != splits[i]) children[i].Value = splits[i];
            return;
        }
        _preview.Value = splits.Select((split, i) =>
            new SerializedProperty($"[{i}]", SerializedTypeEnum.Float, split, "f32", _preview)).ToList();
    }

    internal void FinishSplitPreview()
    {
        if (_preview == null || _before == null) return;
        _profile.FinishPropertyPreview(_preview, _before);
        _preview = null;
        _before = null;
    }

    internal static double ClampSplit(IReadOnlyList<double> splits, int index, double percent)
    {
        var minimum = index == 0 ? MIN_CASCADE_WIDTH : splits[index - 1] + MIN_CASCADE_WIDTH;
        var maximum = index == splits.Count - 1 ? 100 - MIN_CASCADE_WIDTH : splits[index + 1] - MIN_CASCADE_WIDTH;
        return Math.Clamp(Math.Round(percent, 2), minimum, Math.Max(minimum, maximum));
    }

    private async Task AttachAfterLoad()
    {
        await _profile.LoadingTask;
        if (_disposed) return;
        foreach (var name in new[] { CASCADE_COUNT, SHADOW_DISTANCE, DIRECTIONAL_RESOLUTION, SPOT_RESOLUTION, MSAA_SAMPLES, FRAME_RATE_LIMIT, "_cascadeSplits2", "_cascadeSplits3", "_cascadeSplits4" })
        {
            if (Property(name) is not { } property) continue;
            property.ValueChangedEvent += RefreshSettings;
            _subscriptions.Add(property);
        }
        if (_profile.FindPropertyRow("_toneMapping") is EnumPropertyViewModel toneMapping) toneMapping.PropertyName.Value = "Tone Mapping";
        if (_profile.FindPropertyRow("_fxaa") is BooleanPropertyViewModel fxaa) fxaa.PropertyName.Value = "FXAA";
        if (_profile.FindPropertyRow(AMBIENT_OCCLUSION) is BooleanPropertyViewModel ao) ao.PropertyName.Value = "Ambient Occlusion";
        LabelRange("_maxPointLights", "Max Point Lights");
        LabelRange("_maxSpotLights", "Max Spot Lights");
        LabelRange(CASCADE_COUNT, "Cascade Count");
        LabelRange(SHADOW_DISTANCE, "Shadow Distance");
        LabelRange("_cascadeBlendPercent", "Blend (%)");
        LabelRange("_shadowDistanceFadePercent", "Fade (%)");
        LabelRange("_maxSpotShadowCasters", "Spot Casters");
        foreach (var name in new[] { nameof(QualityRows), nameof(LightingRows), nameof(AdditionalLightRows), nameof(ShadowRows), nameof(TransitionRows), nameof(PostProcessingRows) })
            this.RaisePropertyChanged(name);
        RefreshSettings(null);
    }

    private void RefreshSettings(object? _)
    {
        this.RaisePropertyChanged(nameof(MsaaSelection));
        this.RaisePropertyChanged(nameof(FrameRateLimitSelection));
        this.RaisePropertyChanged(nameof(DirectionalResolution));
        this.RaisePropertyChanged(nameof(SpotResolution));
        this.RaisePropertyChanged(nameof(CascadeSplits));
        this.RaisePropertyChanged(nameof(CascadeDistances));
        this.RaisePropertyChanged(nameof(HasSplits));
    }

    private void LabelRange(string name, string label)
    {
        if (_profile.FindPropertyRow(name) is RangePropertyViewModel row) row.PropertyName.Value = label;
    }

    private ObservableCollection<BaseViewModel> Rows(params string[] names) =>
        new(names.Select(_profile.FindPropertyRow).OfType<BaseViewModel>());

    private SerializedProperty? Property(string name) => _profile.LoadedAsset?.Properties.GetValueOrDefault(name);
    private SerializedProperty? SplitProperty(int count) => count > 1 ? Property($"_cascadeSplits{count}") : null;

    private static IEnumerable<double> RawSplits(SerializedProperty? property) =>
        property?.Value is List<SerializedProperty> children ? children.Select(child => Convert.ToDouble(child.Value)) : Array.Empty<double>();

    private static IReadOnlyList<double> ReadSplits(SerializedProperty? property, int count)
    {
        var splits = RawSplits(property).ToArray();
        var previous = 0.0;
        var valid = splits.Length == count - 1;
        foreach (var split in splits)
        {
            valid &= double.IsFinite(split) && split - previous >= 0.999 && split <= 99;
            previous = split;
        }
        return valid ? splits : Enumerable.Range(1, count - 1).Select(i => 100.0 * i * i / (count * count)).ToArray();
    }

    private int GetOptionIndex(string name, int[] options, int defaultValue)
    {
        var index = Array.IndexOf(options, Convert.ToInt32(Property(name)?.Value ?? defaultValue));
        return index >= 0 ? index : Array.IndexOf(options, defaultValue);
    }

    private void SetOptionByIndex(string name, int[] options, int index)
    {
        if (index < 0 || index >= options.Length || Property(name) is not { } property) return;
        var value = options[index];
        if (Convert.ToInt32(property.Value) != value) _profile.CommitPropertyValue(property, value);
    }

    private int GetResolution(string name)
    {
        var value = Convert.ToInt32(Property(name)?.Value ?? 1024);
        return Resolutions.Contains(value) ? value : 1024;
    }

    private void SetResolution(string name, int resolution)
    {
        if (Resolutions.Contains(resolution) && Property(name) is { } property && Convert.ToInt32(property.Value) != resolution)
            _profile.CommitPropertyValue(property, resolution);
    }

    public override void Dispose()
    {
        FinishSplitPreview();
        _disposed = true;
        foreach (var property in _subscriptions) property.ValueChangedEvent -= RefreshSettings;
        _subscriptions.Clear();
        _profile.Dispose();
        base.Dispose();
    }
}
