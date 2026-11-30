using System;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Threading;
using Avalonia.VisualTree;
using ReiEditor.ViewModels.Windows.Editor.Console;

namespace ReiEditor.Views.Windows.Editor.Console;

public partial class ConsoleEditorWindowView : UserControl
{
    private const double FOLLOW_THRESHOLD = 10;

    private ConsoleEditorWindowViewModel? _console;

    public ConsoleEditorWindowView()
    {
        InitializeComponent();
        AutomationProperties.SetName(DetailsSplitter, "Resize log details");
        DataContextChanged += (_, _) => SetConsole(this.IsAttachedToVisualTree() ? DataContext as ConsoleEditorWindowViewModel : null);
        Loaded += (_, _) => QueueScrollToLatest();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        SetConsole(DataContext as ConsoleEditorWindowViewModel);
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        SetConsole(null);
        base.OnDetachedFromVisualTree(e);
    }

    private void SetConsole(ConsoleEditorWindowViewModel? console)
    {
        if (ReferenceEquals(_console, console)) return;
        if (_console != null) _console.LogCollectionUpdated -= OnLogsUpdated;
        _console = console;
        if (_console != null) _console.LogCollectionUpdated += OnLogsUpdated;
    }

    private void OnLogsUpdated()
    {
        if (ConsoleEntries.Scroll is ScrollViewer scroll && scroll.ScrollBarMaximum.Y - scroll.Offset.Y > FOLLOW_THRESHOLD) return;
        QueueScrollToLatest();
    }

    private void QueueScrollToLatest()
    {
        var console = _console;
        Dispatcher.UIThread.Post(() =>
        {
            if (console == null || !ReferenceEquals(console, _console) || console.FilteredLogs.Count == 0) return;
            ConsoleEntries.ScrollIntoView(console.FilteredLogs.Count - 1);
        }, DispatcherPriority.Background);
    }
}
