using System;
using System.Collections.ObjectModel;
using System.Linq;
using Avalonia.Threading;
using ReactiveUI;
using ReiEditor.Models.EditorApp.Scene.Commands.Entities;
using ReiEditor.Models.EditorApp.Selection;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.Search;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Scripting;
using ReiEditor.Models.Services.Assets.Scripting.Serialization;
using ReiEditor.Models.Services.Components;
using ReiEditor.Models.Services.Entities;
using ReiEditor.Models.Services.FileSystem;
using ReiEditor.Models.Services.Scenes;
using ReiEditor.Models.Services.TransformationControls;
using ReiEditor.Utils.Common;
using ReiEditor.ViewModels.Common;
using ReiEditor.ViewModels.Controls;
using ReiEditor.ViewModels.Utils;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property.Custom;

namespace ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Components;

public class BehaviourComponentDrawerViewModel : BaseViewModel
{
    public string Name { get; } = "Behaviour Name";
    
    public ContextMenuViewModel ContextMenu { get; }
    public BehaviourComponent BehaviourComponent { get; }
    public ObservableField<bool> Expanded { get; } = new(true);
    public ObservableCollection<BaseViewModel> Properties { get; } = new();
    public bool IsBoxCollider { get; }
    public bool IsSphereCollider { get; }
    public bool IsCapsuleCollider { get; }
    public bool HasEditableColliderShape => IsBoxCollider || IsSphereCollider || IsCapsuleCollider;
    public AssetPropertyViewModel? BoxColliderMaterial { get; private set; }
    public bool HasBoxColliderMaterial => BoxColliderMaterial != null;
    public bool CanEditColliderShape => ColliderEditMode switch
    {
        TransformationMode.EditBoxCollider => _transformationControls.CanUseBoxColliderMode,
        TransformationMode.EditSphereCollider => _transformationControls.CanUseSphereColliderMode,
        TransformationMode.EditCapsuleCollider => _transformationControls.CanUseCapsuleColliderMode,
        _ => false
    };
    public bool IsEditingColliderShape
    {
        get => HasEditableColliderShape && _transformationControls.Mode == ColliderEditMode;
        set
        {
            if (!CanEditColliderShape || value == IsEditingColliderShape) return;
            _transformationControls.SetMode(value ? ColliderEditMode : TransformationMode.Movement);
        }
    }

    private TransformationMode ColliderEditMode => IsCapsuleCollider ? TransformationMode.EditCapsuleCollider
        : IsSphereCollider ? TransformationMode.EditSphereCollider
        : IsBoxCollider ? TransformationMode.EditBoxCollider : TransformationMode.Movement;
    private readonly GameEntity _entity;
    private readonly IBehaviourRegistry _behaviourRegistry;
    private readonly IBehaviourComponentsService _behaviourComponentsService;
    private readonly DeleteComponentCommand _deleteComponent;
    private readonly ISerializableObjectsRegistry _serializableObjectsRegistry;
    private readonly IDataAssetTypeRegistry _dataAssetTypeRegistry;
    private readonly IDataAssetService? _dataAssets;
    private readonly IAssetSearchService _assetSearchService;
    private readonly IAssetRegistry _assetRegistry;
    private readonly IAssetTypeMapper _assetTypeMapper;
    private readonly IProjectAssetFocusService _projectAssetFocusService;
    private readonly ISceneManagementService _sceneManagementService;
    private readonly ISelectionService _selectionService;
    private readonly ITextEditorFileOpener _textEditorFileOpener;
    private readonly IRectTransformCustomPropertiesProvider _rectTransformCustomPropertiesProvider;
    private readonly SetComponentPropertyCommand _setComponentProperty;
    private readonly ITransformationControlsService _transformationControls;

#pragma warning disable CS8618
    public BehaviourComponentDrawerViewModel() { }
#pragma warning restore CS8618

    public BehaviourComponentDrawerViewModel(
        GameEntity entity,
        BehaviourComponent behaviourComponent,
        IBehaviourRegistry behaviourRegistry,
        DeleteComponentCommand deleteComponent,
        IBehaviourComponentsService behaviourComponentsService,
        ISerializableObjectsRegistry serializableObjectsRegistry,
        IDataAssetTypeRegistry dataAssetTypeRegistry,
        IAssetSearchService assetSearchService,
        IAssetRegistry assetRegistry,
        IAssetTypeMapper assetTypeMapper,
        IProjectAssetFocusService projectAssetFocusService,
        ISceneManagementService sceneManagementService,
        ISelectionService selectionService,
        ITextEditorFileOpener textEditorFileOpener,
        IRectTransformCustomPropertiesProvider rectTransformCustomPropertiesProvider,
        SetComponentPropertyCommand setComponentProperty,
        ITransformationControlsService transformationControls,
        IDataAssetService? dataAssets = null)
    {
        _entity = entity;
        BehaviourComponent = behaviourComponent;
        _behaviourRegistry = behaviourRegistry;
        _behaviourComponentsService = behaviourComponentsService;
        _deleteComponent = deleteComponent;
        _serializableObjectsRegistry = serializableObjectsRegistry;
        _dataAssetTypeRegistry = dataAssetTypeRegistry;
        _dataAssets = dataAssets;
        _assetSearchService = assetSearchService;
        _assetRegistry = assetRegistry;
        _assetTypeMapper = assetTypeMapper;
        _projectAssetFocusService = projectAssetFocusService;
        _sceneManagementService = sceneManagementService;
        _selectionService = selectionService;
        _textEditorFileOpener = textEditorFileOpener;
        _rectTransformCustomPropertiesProvider = rectTransformCustomPropertiesProvider;
        _setComponentProperty = setComponentProperty;
        _transformationControls = transformationControls;

        if (!behaviourRegistry.TryGetById(behaviourComponent.Id, out var behaviourInfo))
        {
            throw new Exception($"Could not load behaviour {behaviourComponent.Id}");
        }
        
        Name = behaviourInfo.ObjectName;
        IsBoxCollider = behaviourComponent.Id == behaviourRegistry.GetIdByName(EngineBehavioursConstants.BOX_COLLIDER);
        IsSphereCollider = behaviourComponent.Id == behaviourRegistry.GetIdByName(EngineBehavioursConstants.SPHERE_COLLIDER);
        IsCapsuleCollider = behaviourComponent.Id == behaviourRegistry.GetIdByName(EngineBehavioursConstants.CAPSULE_COLLIDER);
        if (HasEditableColliderShape) _transformationControls.StateChanged += HandleTransformationModeChanged;
        ContextMenu = SetupContextMenu(behaviourInfo);
        SetupProperties();
    }

    public override void Dispose()
    {
        if (HasEditableColliderShape) _transformationControls.StateChanged -= HandleTransformationModeChanged;
        base.Dispose();
        
        Properties.ClearAndDispose();
        BoxColliderMaterial?.Dispose();
        ContextMenu.Dispose();
    }

    public void SwitchExpandState() => Expanded.Value = !Expanded.Value;

    private void HandleTransformationModeChanged() => Dispatcher.UIThread.Post(() =>
    {
        this.RaisePropertyChanged(nameof(CanEditColliderShape));
        this.RaisePropertyChanged(nameof(IsEditingColliderShape));
    });

    private async void DeleteComponent() => await _deleteComponent.DeleteAsync(_entity, BehaviourComponent);

    private ContextMenuViewModel SetupContextMenu(BehaviourAssetInfo behaviourInfo)
    {
        var contextMenu = new ContextMenuViewModel();
        if (BehaviourComponent.Id == _behaviourRegistry.GetIdByName(EngineBehavioursConstants.TRANSFORM)) return contextMenu;

        if (!behaviourInfo.IsEngineBehaviour)
        {
            contextMenu.AddOption(new ContextMenuOption("Show script in project", () => ShowInProject(behaviourInfo)) { IconKey = "Rei.Icon.Folder" });
            contextMenu.AddOption(new ContextMenuOption("Edit script", () => EditBehaviourSource(behaviourInfo)) { IconKey = "Rei.Icon.Rename" });
        }
        contextMenu.AddOption(new ContextMenuOption(
            "Delete Component",
            DeleteComponent,
            () => !_behaviourComponentsService.TryGetRequiringComponent(_entity, BehaviourComponent.Id, out _),
            () => GetDeleteComponentToolTip(behaviourInfo))
        {
            IconKey = "Rei.Icon.Trash",
            IsDestructive = true
        });

        return contextMenu;
    }

    private string? GetDeleteComponentToolTip(BehaviourAssetInfo behaviourInfo)
    {
        return _behaviourComponentsService.TryGetRequiringComponent(_entity, BehaviourComponent.Id, out var requiringComponentName)
            ? $"{requiringComponentName} requires {behaviourInfo.ObjectName}"
            : null;
    }

    private void ShowInProject(BehaviourAssetInfo behaviourInfo)
    {
        _projectAssetFocusService.FocusAssetPath(behaviourInfo.Source.FullPath);
    }

    private void EditBehaviourSource(BehaviourAssetInfo behaviourInfo)
    {
        _textEditorFileOpener.Open(behaviourInfo.Source.FullPath);
    }
    
    private async void CommitProperty(SerializedProperty property, object value)
    {
        if (IsBoxCollider && property.Name == EngineBehavioursConstants.BOX_COLLIDER_MATERIAL && value is "")
            value = SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL;
        await _setComponentProperty.SetAsync(_entity, BehaviourComponent, property, value);
    }

    private void RecordDrag(SerializedProperty property, object before) =>
        _setComponentProperty.RecordApplied(_entity, BehaviourComponent, property, before);

    private void SetupProperties()
    {
        Properties.ClearAndDispose();

        foreach (var property in _rectTransformCustomPropertiesProvider.CreateProperties(_entity, BehaviourComponent))
        {
            Properties.Add(property);
        }

        var schema = _behaviourRegistry.Behaviours[BehaviourComponent.Id].SerializedProperties;
        foreach (var (propertyName, propertyType) in schema)
        {
            if (propertyType.HideInEditor || _rectTransformCustomPropertiesProvider.OwnsSerializedProperty(BehaviourComponent, propertyName)) continue;
            if (!BehaviourComponent.HasProperty(propertyName))
                throw new Exception($"Behaviour does not have property with name {propertyName} of {propertyType}");
        }

        var visibleProperties = PropertyDisplayUtils.GetVisibleProperties(BehaviourComponent.Properties.Values.Where(property => schema.ContainsKey(property.Name)), schema)
            .Where(property => !_rectTransformCustomPropertiesProvider.OwnsSerializedProperty(BehaviourComponent, property.Name)).ToList();
        var recordEdits = Name is not (EngineBehavioursConstants.TRANSFORM or EngineBehavioursConstants.RECT_TRANSFORM);
        if (IsBoxCollider && visibleProperties.Find(property => property.Name == EngineBehavioursConstants.BOX_COLLIDER_MATERIAL) is { } material)
        {
            BoxColliderMaterial = (AssetPropertyViewModel)CreateProperty(material, schema[material.Name]);
            visibleProperties.Remove(material);
        }
        foreach (var row in PropertyDisplayUtils.CreateRows(visibleProperties, schema, CreateProperty))
        {
            Properties.Add(row);
        }

        BaseViewModel CreateProperty(SerializedProperty property, SerializableObjectInfo.SerializedPropertyData? metadata)
        {
            if (property.Name == "_layer" && HasEditableColliderShape && _dataAssets != null)
                return new CollisionLayerPropertyViewModel(property, _dataAssets, value => CommitProperty(property, value));

            if (Name == EngineBehavioursConstants.PHYSICS_BODY && property.Name == "_motion")
                return new EnumPropertyViewModel(property, _serializableObjectsRegistry, value => CommitProperty(property, value),
                    excludedOption: "Kinematic");

            return PropertyViewUtils.CreatePropertyViewModel(property, _serializableObjectsRegistry, _assetSearchService, _assetRegistry, _assetTypeMapper,
                _behaviourRegistry, _projectAssetFocusService, _sceneManagementService, _selectionService, _dataAssetTypeRegistry, metadata,
                recordEdits ? CommitProperty : null,
                recordEdits && property.SourceType == "Color"
                    ? before => RecordDrag(property, before) : null,
                recordRangeDrag: recordEdits ? RecordDrag : null);
        }
    }
}
