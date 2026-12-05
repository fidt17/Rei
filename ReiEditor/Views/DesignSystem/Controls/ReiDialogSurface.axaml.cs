using System.Windows.Input;
using Avalonia;
using Avalonia.Controls;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed partial class ReiDialogSurface : UserControl
{
    public static readonly StyledProperty<string> HeadingProperty = AvaloniaProperty.Register<ReiDialogSurface, string>(nameof(Heading), "");
    public static readonly StyledProperty<Control?> BodyProperty = AvaloniaProperty.Register<ReiDialogSurface, Control?>(nameof(Body));
    public static readonly StyledProperty<string> ConfirmLabelProperty = AvaloniaProperty.Register<ReiDialogSurface, string>(nameof(ConfirmLabel), "Create");
    public static readonly StyledProperty<bool> IsDestructiveProperty = AvaloniaProperty.Register<ReiDialogSurface, bool>(nameof(IsDestructive));
    public static readonly StyledProperty<ICommand?> ConfirmCommandProperty = AvaloniaProperty.Register<ReiDialogSurface, ICommand?>(nameof(ConfirmCommand));
    public static readonly StyledProperty<ICommand?> CancelCommandProperty = AvaloniaProperty.Register<ReiDialogSurface, ICommand?>(nameof(CancelCommand));
    public static readonly StyledProperty<TextBox?> InitialInputProperty = AvaloniaProperty.Register<ReiDialogSurface, TextBox?>(nameof(InitialInput));

    public string Heading { get => GetValue(HeadingProperty); set => SetValue(HeadingProperty, value); }
    public Control? Body { get => GetValue(BodyProperty); set => SetValue(BodyProperty, value); }
    public string ConfirmLabel { get => GetValue(ConfirmLabelProperty); set => SetValue(ConfirmLabelProperty, value); }
    public bool IsDestructive { get => GetValue(IsDestructiveProperty); set => SetValue(IsDestructiveProperty, value); }
    public ICommand? ConfirmCommand { get => GetValue(ConfirmCommandProperty); set => SetValue(ConfirmCommandProperty, value); }
    public ICommand? CancelCommand { get => GetValue(CancelCommandProperty); set => SetValue(CancelCommandProperty, value); }
    public TextBox? InitialInput { get => GetValue(InitialInputProperty); set => SetValue(InitialInputProperty, value); }

    public ReiDialogSurface()
    {
        InitializeComponent();
        Loaded += (_, _) =>
        {
            if (!IsDestructive && InitialInput is { } input && input.Focus()) input.SelectAll();
            else CancelAction.Focus();
        };
    }
}
