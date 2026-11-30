using Avalonia;
using Avalonia.Controls;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed class ReiSidebarLayout : ContentControl
{
    public static readonly StyledProperty<ListBox?> NavigationProperty =
        AvaloniaProperty.Register<ReiSidebarLayout, ListBox?>(nameof(Navigation));

    public static readonly StyledProperty<double> CompactBelowProperty =
        AvaloniaProperty.Register<ReiSidebarLayout, double>(nameof(CompactBelow), 660);

    public ListBox? Navigation
    {
        get => GetValue(NavigationProperty);
        set => SetValue(NavigationProperty, value);
    }

    public double CompactBelow
    {
        get => GetValue(CompactBelowProperty);
        set => SetValue(CompactBelowProperty, value);
    }

    public ReiSidebarLayout() => SizeChanged += (_, _) => UpdateMode();

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == NavigationProperty)
            change.GetOldValue<ListBox?>()?.Classes.Remove("rail");
        if (change.Property == NavigationProperty || change.Property == CompactBelowProperty)
            UpdateMode();
    }

    private void UpdateMode()
    {
        var compact = Bounds.Width > 0 && Bounds.Width < CompactBelow;
        PseudoClasses.Set(":compact", compact);
        Navigation?.Classes.Set("rail", compact);
    }
}
