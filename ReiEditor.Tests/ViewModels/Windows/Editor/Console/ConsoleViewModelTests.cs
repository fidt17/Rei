using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.VisualTree;
using ReiEditor.Views.Windows.Editor.Console;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Threading;
using ReiEditor.Models.EditorApp.Console;
using ReiEditor.Models.Services.Logging;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.ViewModels.Windows.Editor.Console;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Console;

/// <summary>Verifies console filtering, detail selection, clearing and subscription ownership.</summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
[Trait("Area", "Console")]
public sealed class ConsoleViewModelTests
{
    private sealed class TestPreferences : IEditorConsolePreferencesService
    {
        public bool Debug { get; set; } = true;
        public bool Info { get; set; } = true;
        public bool Warning { get; set; } = true;
        public bool Error { get; set; } = true;
        public List<(LogLevelEnum Level, bool Enabled)> Writes { get; } = [];
        public bool DebugEnabled() => Debug;
        public bool InfoEnabled() => Info;
        public bool WarningEnabled() => Warning;
        public bool ErrorEnabled() => Error;
        public void SetDebug(bool enabled) { Debug = enabled; Writes.Add((LogLevelEnum.Debug, enabled)); }
        public void SetInfo(bool enabled) { Info = enabled; Writes.Add((LogLevelEnum.Info, enabled)); }
        public void SetWarning(bool enabled) { Warning = enabled; Writes.Add((LogLevelEnum.Warning, enabled)); }
        public void SetError(bool enabled) { Error = enabled; Writes.Add((LogLevelEnum.Error, enabled)); }
    }

    /// <summary>Each level toggle persists and publishes once; filtering keeps allowed messages in input order.</summary>
    [Theory]
    [InlineData(LogLevelEnum.Debug)]
    [InlineData(LogLevelEnum.Info)]
    [InlineData(LogLevelEnum.Warning)]
    [InlineData(LogLevelEnum.Error)]
    public void FilterTogglesPersistOnlyChanges(LogLevelEnum disabled)
    {
        var preferences = new TestPreferences();
        using var vm = new ConsoleFilterViewModel(preferences);
        var changed = 0;
        vm.FilterChangedEvent += () => changed++;
        void Disable()
        {
            switch (disabled)
            {
                case LogLevelEnum.Debug: vm.DebugEnabled = false; break;
                case LogLevelEnum.Info: vm.InfoEnabled = false; break;
                case LogLevelEnum.Warning: vm.WarningEnabled = false; break;
                case LogLevelEnum.Error: vm.ErrorEnabled = false; break;
            }
        }
        Disable();
        Disable();
        var logs = new[] { Message(LogLevelEnum.Error), Message(LogLevelEnum.Debug), Message(LogLevelEnum.Warning), Message(LogLevelEnum.Info) };
        Assert.Equal(logs.Where(x => x.Level != disabled), vm.FilterMessages(logs));
        Assert.False(vm.IsValidLog(Message((LogLevelEnum)999)));
        Assert.Equal(1, changed);
        Assert.Equal((disabled, false), Assert.Single(preferences.Writes));
    }

    /// <summary>Persisted flags initialize filtering before any user toggle.</summary>
    [Fact]
    public void FilterLoadsPersistedFlags()
    {
        using var vm = new ConsoleFilterViewModel(new TestPreferences { Debug = false, Info = false, Warning = true, Error = false });
        Assert.False(vm.DebugEnabled);
        Assert.False(vm.InfoEnabled);
        Assert.True(vm.WarningEnabled);
        Assert.False(vm.ErrorEnabled);
        Assert.Equal(LogLevelEnum.Warning, Assert.Single(vm.FilterMessages([Message(LogLevelEnum.Warning), Message(LogLevelEnum.Error)])).Level);
    }

    /// <summary>Log view models format timestamps and publish expansion only when changing to expanded state.</summary>
    [Fact]
    public void LogExpansionPublishesOnceAndDisablesCommand()
    {
        using var vm = new ConsoleLogMessageViewModel(Message(LogLevelEnum.Warning));
        var expanded = new List<ConsoleLogMessageViewModel>();
        vm.DetailsExpandedEvent += expanded.Add;
        Assert.Equal("03:04:05", vm.Time);
        Assert.Equal(LogLevelEnum.Warning, vm.LogLevel);
        Assert.Contains("detail", vm.Details);
        Assert.True(vm.ExpandContentsCommand.CanExecute(null));
        vm.ExpandContentsCommand.Execute(null);
        vm.Expand = true;
        Assert.Same(vm, Assert.Single(expanded));
        Assert.False(vm.ExpandContentsCommand.CanExecute(null));
        vm.Expand = false;
        Assert.True(vm.ExpandContentsCommand.CanExecute(null));
    }

    /// <summary>Filtering rebuilds from console history; expanding one row collapses the previous row and clear removes details.</summary>
    [AvaloniaFact]
    public void ConsoleRebuildExpansionAndClearStayConsistent()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        Assert.False(vm.ClearEditorConsoleCommand.CanExecute(null));
        var updated = 0;
        vm.LogCollectionUpdated += () => updated++;
        console.Log(Message(LogLevelEnum.Info));
        console.Log(Message(LogLevelEnum.Error));
        Dispatcher.UIThread.RunJobs();
        Assert.Equal(1, updated);
        Assert.True(vm.ClearEditorConsoleCommand.CanExecute(null));
        var first = vm.FilteredLogs[0];
        var second = vm.FilteredLogs[1];
        first.Expand = true;
        second.Expand = true;
        Assert.False(first.Expand);
        Assert.True(second.Expand);
        Assert.True(vm.HasDetails);
        Assert.Contains("detail", vm.Details);
        vm.ConsoleFilter.InfoEnabled = false;
        Assert.Equal(LogLevelEnum.Error, Assert.Single(vm.FilteredLogs).LogLevel);
        Assert.False(vm.HasDetails);
        vm.ConsoleFilter.InfoEnabled = true;
        Assert.Equal(2, vm.FilteredLogs.Count);
        vm.ClearEditorConsoleCommand.Execute(null);
        Dispatcher.UIThread.RunJobs();
        Assert.Empty(vm.FilteredLogs);
        Assert.Empty(vm.Details);
        Assert.False(vm.HasDetails);
        Assert.False(vm.ClearEditorConsoleCommand.CanExecute(null));
    }

    /// <summary>Disposed console view freezes while another view keeps handling append and clear events.</summary>
    [AvaloniaFact]
    public void DisposeDetachesClearAndAppendSubscriptions()
    {
        var console = new EditorConsoleService();
        var disposedVm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        using var liveVm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        var disposedUpdates = 0;
        var liveUpdates = 0;
        disposedVm.LogCollectionUpdated += () => disposedUpdates++;
        liveVm.LogCollectionUpdated += () => liveUpdates++;
        console.Log(Message(LogLevelEnum.Info));
        Dispatcher.UIThread.RunJobs();
        disposedVm.FilteredLogs[0].Expand = true;
        var details = disposedVm.Details;
        disposedVm.Dispose();
        var rows = disposedVm.FilteredLogs.ToArray();

        console.Log(Message(LogLevelEnum.Error));
        Dispatcher.UIThread.RunJobs();
        Assert.Equal(rows, disposedVm.FilteredLogs);
        Assert.Equal(details, disposedVm.Details);
        Assert.Equal(1, disposedUpdates);
        Assert.Equal(2, liveUpdates);
        Assert.Equal(2, liveVm.FilteredLogs.Count);

        console.ClearConsole();
        Dispatcher.UIThread.RunJobs();
        Assert.Equal(rows, disposedVm.FilteredLogs);
        Assert.Equal(details, disposedVm.Details);
        Assert.Equal(1, disposedUpdates);
        Assert.Empty(liveVm.FilteredLogs);
    }

    [AvaloniaFact]
    public async Task BackgroundClearMutatesLogCollectionOnlyOnUiThread()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        console.Log(Message(LogLevelEnum.Info));
        Dispatcher.UIThread.RunJobs();
        vm.FilteredLogs[0].Expand = true;
        var mutationThreads = new List<bool>();
        vm.FilteredLogs.CollectionChanged += (_, _) => mutationThreads.Add(Avalonia.Threading.Dispatcher.UIThread.CheckAccess());

        await Task.Run(console.ClearConsole);
        Dispatcher.UIThread.RunJobs();

        Assert.Equal(new[] { true }, mutationThreads);
        Assert.Empty(vm.FilteredLogs);
        Assert.False(vm.HasDetails);
        Assert.Empty(vm.Details);
    }

    [AvaloniaFact]
    public void ParallelBurstUpdatesUiOnceInHistoryOrderWithoutBlockingProducers()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        var updates = 0;
        vm.LogCollectionUpdated += () => updates++;
        var commandUpdates = 0;
        vm.ClearEditorConsoleCommand.CanExecuteChanged += (_, _) => commandUpdates++;
        // UI is occupied until producers finish. A synchronous Dispatcher.Invoke would deadlock.
        var burst = Task.Run(() => Parallel.For(0, 2000, i => console.Log(
            new(LogScopeEnum.Engine, LogLevelEnum.Debug, DateTime.UtcNow, $"asset-{i}", ""))));
        Assert.True(burst.Wait(TimeSpan.FromSeconds(5)));
        Assert.Empty(vm.FilteredLogs);
        Dispatcher.UIThread.RunJobs();
        Assert.Equal(console.Logs.Select(x => x.Message), vm.FilteredLogs.Select(x => x.Message));
        Assert.Equal(1, updates);
        Assert.Equal(1, commandUpdates);
    }

    [AvaloniaFact]
    public void ClearBeforePendingUiUpdateDoesNotRestoreOldRowsEvenWhenCountMatches()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        console.Log(Message(LogLevelEnum.Info));
        Dispatcher.UIThread.RunJobs();
        vm.FilteredLogs[0].Expand = true;
        console.Log(Message(LogLevelEnum.Debug));
        console.ClearConsole();
        console.Log(new(LogScopeEnum.Editor, LogLevelEnum.Warning, DateTime.UtcNow, "new", ""));
        Dispatcher.UIThread.RunJobs();
        Assert.Equal("new", Assert.Single(vm.FilteredLogs).Message);
        Assert.False(vm.HasDetails);
    }

    [AvaloniaFact]
    public void DisposedViewDoesNotApplyPendingBatch()
    {
        var console = new EditorConsoleService();
        var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        console.Log(Message(LogLevelEnum.Info));
        vm.Dispose();
        Dispatcher.UIThread.RunJobs();
        Assert.Empty(vm.FilteredLogs);
    }

    [AvaloniaFact]
    public void ClearResetsDetailsWhenSameMessageObjectIsLoggedAgain()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        var message = Message(LogLevelEnum.Info);
        console.Log(message);
        Dispatcher.UIThread.RunJobs();
        vm.FilteredLogs[0].Expand = true;
        console.ClearConsole();
        console.Log(message);
        Dispatcher.UIThread.RunJobs();
        Assert.Single(vm.FilteredLogs);
        Assert.False(vm.HasDetails);
    }

    [AvaloniaFact]
    public void FilterRebuildAfterClearDoesNotResetNewDetailsWhenPendingBatchRuns()
    {
        var console = new EditorConsoleService();
        using var vm = new ConsoleEditorWindowViewModel(console, new TestPreferences());
        console.Log(Message(LogLevelEnum.Info));
        Dispatcher.UIThread.RunJobs();
        console.ClearConsole();
        console.Log(Message(LogLevelEnum.Info));
        vm.ConsoleFilter.DebugEnabled = false;
        vm.FilteredLogs[0].Expand = true;
        Dispatcher.UIThread.RunJobs();
        Assert.Single(vm.FilteredLogs);
        Assert.True(vm.HasDetails);
    }

    [AvaloniaFact]
    public async Task GraphiteConsoleSupportsSelectionCopyResizeAndFiltering()
    {
        var app = Application.Current!;
        var theme = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(theme);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);

        var console = new EditorConsoleService();
        var preferences = new TestPreferences();
        using var vm = new ConsoleEditorWindowViewModel(console, preferences);
        using var headerVm = new ConsoleEditorWindowHeaderViewModel(vm);
        var header = new ConsoleEditorWindowHeaderView { DataContext = headerVm };
        var view = new ConsoleEditorWindowView { DataContext = vm };
        var panel = new Grid { RowDefinitions = new RowDefinitions("Auto,*"), Children = { header, view } };
        Grid.SetRow(view, 1);
        var window = new Window { Width = 560, Height = 320, Content = panel };
        try
        {
            window.Show();
            Layout();
            var entries = view.GetControl<ListBox>("ConsoleEntries");
            var details = view.GetControl<Border>("DetailsPane");
            var copyLog = view.GetControl<Button>("CopyLogButton");
            var empty = view.GetControl<TextBlock>("EmptyConsole");
            Assert.True(empty.IsEffectivelyVisible);
            Assert.False(details.IsEffectivelyVisible);
            Assert.False(copyLog.IsEffectivelyVisible);
            var clear = Assert.Single(header.GetVisualDescendants().OfType<Button>(), button => Equals(button.Content, "Clear"));
            Assert.False(clear.IsEffectivelyEnabled);

            const int errorIndex = 2;
            const string errorDetails = "Assets/Floor.png\nStack Trace\n    at Renderer.Load()\n";
            for (var index = 0; index < 60; index++)
            {
                console.Log(index == errorIndex
                    ? new(LogScopeEnum.Engine, LogLevelEnum.Error, DateTime.UtcNow, "Missing texture", errorDetails)
                    : new(LogScopeEnum.Editor, LogLevelEnum.Info, DateTime.UtcNow, $"message-{index}", ""));
            }
            Layout();
            Assert.False(empty.IsEffectivelyVisible);
            Assert.True(clear.IsEffectivelyEnabled);
            var scroll = Assert.IsType<ScrollViewer>(entries.Scroll);
            Assert.True(scroll.ScrollBarMaximum.Y > 0);
            Assert.InRange(scroll.ScrollBarMaximum.Y - scroll.Offset.Y, 0, 5);

            console.Log(Message(LogLevelEnum.Info));
            Layout();
            Assert.InRange(scroll.ScrollBarMaximum.Y - scroll.Offset.Y, 0, 5);
            scroll.Offset = default;
            Layout();
            var row = Assert.IsAssignableFrom<ListBoxItem>(entries.ContainerFromIndex(errorIndex));
            var logView = Assert.Single(row.GetVisualDescendants().OfType<ConsoleLogMessageView>());
            var message = logView.GetControl<SelectableTextBlock>("LogMessage");
            var time = logView.GetControl<SelectableTextBlock>("LogTime");
            Assert.Equal(Color.Parse("#E87879"), Assert.IsAssignableFrom<ISolidColorBrush>(message.Foreground).Color);
            Assert.InRange(Math.Abs(CenterY(message, row) - CenterY(time, row)), 0, 1);
            Assert.InRange(Math.Abs(CenterY(message, row) - row.Bounds.Height / 2), 0, 1);
            var point = message.TranslatePoint(new Point(4, message.Bounds.Height / 2), window)!.Value;
            window.MouseMove(point);
            Assert.Same(message, window.GetVisualAt(point));
            window.MouseDown(point, MouseButton.Left);
            window.MouseUp(point, MouseButton.Left);
            Layout();
            Assert.Equal("Missing texture", vm.SelectedLog?.Message);
            Assert.True(details.IsEffectivelyVisible);
            var heading = view.GetControl<SelectableTextBlock>("DetailsHeading");
            var detailText = view.GetControl<SelectableTextBlock>("DetailsText");
            Assert.Equal("Missing texture", heading.Text);
            Assert.Contains("Assets/Floor.png", detailText.Text);
            Assert.DoesNotContain("Missing texture", detailText.Text);

            row = Assert.IsAssignableFrom<ListBoxItem>(entries.ContainerFromIndex(errorIndex));
            logView = Assert.Single(row.GetVisualDescendants().OfType<ConsoleLogMessageView>());
            message = logView.GetControl<SelectableTextBlock>("LogMessage");
            Assert.Equal("Missing texture", message.Text);
            point = message.TranslatePoint(new Point(1, message.Bounds.Height / 2), window)!.Value;
            window.MouseMove(point);
            Assert.Same(message, window.GetVisualAt(point));
            window.MouseDown(point, MouseButton.Left);
            window.MouseMove(point + new Vector(38, 0), RawInputModifiers.LeftMouseButton);
            window.MouseUp(point + new Vector(38, 0), MouseButton.Left);
            Assert.NotEmpty(message.SelectedText);
            message.Copy();
            Assert.Equal(message.SelectedText, await window.Clipboard!.GetTextAsync());
            heading.SelectionStart = 0;
            heading.SelectionEnd = 7;
            heading.Copy();
            Assert.Equal("Missing", await window.Clipboard.GetTextAsync());
            detailText.SelectionStart = 0;
            detailText.SelectionEnd = detailText.Text!.Length;
            detailText.Copy();
            Assert.Contains("Assets/Floor.png", await window.Clipboard.GetTextAsync());

            var splitter = view.GetControl<GridSplitter>("DetailsSplitter");
            Assert.True(splitter.IsEffectivelyVisible);
            var originalHeight = details.Bounds.Height;
            DragSplitter(-42);
            Assert.InRange(details.Bounds.Height - originalHeight, 38, 46);
            DragSplitter(200);
            Assert.InRange(details.Bounds.Height, 52, 55);
            Assert.True(copyLog.IsEffectivelyVisible);
            var copyCorner = copyLog.TranslatePoint(new Point(copyLog.Bounds.Width, copyLog.Bounds.Height), details)!.Value;
            Assert.InRange(details.Bounds.Width - copyCorner.X, 9, 11);
            Assert.InRange(details.Bounds.Height - copyCorner.Y, 5, 7);
            ClickCopy();
            Assert.Equal(string.Join(Environment.NewLine, "Missing texture", "Engine", "Assets/Floor.png", "Stack Trace", "    at Renderer.Load()"),
                await window.Clipboard.GetTextAsync());

            entries.SelectedIndex = 0;
            Layout();
            ClickCopy();
            Assert.Equal("message-0", await window.Clipboard.GetTextAsync());
            DragSplitter(-240);
            Assert.True(entries.Bounds.Height >= 56);
            entries.SelectedIndex = -1;
            Layout();
            Assert.Null(vm.SelectedLog);
            Assert.False(details.IsEffectivelyVisible);
            Assert.False(copyLog.IsEffectivelyVisible);
            entries.SelectedIndex = errorIndex;
            Layout();

            scroll.Offset = default;
            Layout();
            console.Log(Message(LogLevelEnum.Info));
            Layout();
            Assert.Equal(0, scroll.Offset.Y);

            var errorFilter = header.GetControl<ToggleButton>("ErrorFilter");
            Assert.Equal(24, errorFilter.Bounds.Width);
            errorFilter.IsChecked = false;
            Layout();
            Assert.False(preferences.Error);
            Assert.Null(entries.SelectedItem);
            Assert.False(details.IsEffectivelyVisible);
            Assert.DoesNotContain(vm.FilteredLogs, message => message.LogLevel == LogLevelEnum.Error);

            clear.Command!.Execute(null);
            Layout();
            Assert.True(empty.IsEffectivelyVisible);
            Assert.False(clear.IsEffectivelyEnabled);
        }
        finally
        {
            window.Close();
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(theme);
        }

        void ClickCopy()
        {
            var button = view.GetControl<Button>("CopyLogButton");
            var point = button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window)!.Value;
            window.MouseMove(point);
            window.MouseDown(point, MouseButton.Left);
            window.MouseUp(point, MouseButton.Left);
            Layout();
        }

        void DragSplitter(double distance)
        {
            var splitter = view.GetControl<GridSplitter>("DetailsSplitter");
            var start = splitter.TranslatePoint(new Point(30, splitter.Bounds.Height / 2), window)!.Value;
            var end = start + new Vector(0, distance);
            window.MouseMove(start);
            window.MouseDown(start, MouseButton.Left);
            window.MouseMove(end, RawInputModifiers.LeftMouseButton);
            window.MouseUp(end, MouseButton.Left);
            Layout();
        }

        static double CenterY(Control item, Visual target) =>
            item.TranslatePoint(new Point(0, item.Bounds.Height / 2), target)!.Value.Y;

        void Layout()
        {
            Dispatcher.UIThread.RunJobs();
            window.UpdateLayout();
            Dispatcher.UIThread.RunJobs();
        }
    }


    private static LogMessage Message(LogLevelEnum level) => new(LogScopeEnum.Editor, level, new DateTime(2026, 1, 2, 3, 4, 5), "message", "detail");
}
