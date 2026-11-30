using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Models.EditorApp.SettingsWindow;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Tests.Infrastructure.TestDoubles;
using ReiEditor.Utils.Common;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Windows.Editor.Settings.Commands;
using ReiEditor.ViewModels.Windows.ProjectManagement.Commands;
using ReiEditor.Views.Windows.Editor.Settings;
using ReiEditor.Models.ProjectManagement.EditorSetup;
using ReiEditor.ViewModels.Windows.Editor.Settings;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Settings;

/// <summary>Verifies settings-window validation refresh and disposal behavior.</summary>
[Collection(HeadlessCollection.NAME)]
[Trait("Area", "ViewModels")]
public sealed class EditorSettingsValidationTests
{
    /// <summary>Supplies mutable path checks to settings validation.</summary>
    private sealed class TestEditorSettingsService : IEditorSettingsService
    {
        public event Action<bool>? EditorConfigurationChangedEvent;
        public event Action? ConfigurationSetEvent;
        public bool MsBuildValid { get; set; }
        public bool TextEditorValid { get; set; }
        public string TextEditorPath { get; set; } = string.Empty;
        public int SaveCount { get; private set; }
        public Task InitializeAsync() => Task.CompletedTask;
        public bool IsEditorConfigurationValid() => MsBuildValid;
        public void SaveConfiguration()
        {
            SaveCount++;
            ConfigurationSetEvent?.Invoke();
        }
        public bool IsEngineLocationValid() => true;
        public bool SetEngineLocation(string path) => true;
        public string GetEngineLocation() => string.Empty;
        public bool IsMsBuildLocationValid() => MsBuildValid;
        public bool SetMsBuildLocation(string path) => true;
        public string GetMsBuildLocation() => string.Empty;
        public bool IsTextEditorLocationValid() => TextEditorValid;
        public bool SetTextEditorLocation(string path) => true;
        public void ClearTextEditorLocation()
        {
            TextEditorPath = string.Empty;
            TextEditorValid = true;
            RaiseConfigurationChanged();
        }

        public string GetTextEditorLocation() => TextEditorPath;
        public void RaiseConfigurationChanged() => EditorConfigurationChangedEvent?.Invoke(false);
    }

    private sealed class TestFactory<T>(T instance) : IFactory<T> where T : class
    {
        public T CreateInstance() => instance;
        public T CreateInstance(params object[] parameters) => instance;
    }

    private sealed class TestSettingsWindow : ISettingsWindowService
    {
        public ReiEditor.Utils.Common.IObservable<bool> IsOpened { get; } = new Observable<bool>(true);
        public int CloseCount { get; private set; }
        public void OpenSettingsWindow() { }
        public void CloseSettingsWindow() => CloseCount++;
    }

    /// <summary>Construction and configuration events expose current independent path validity.</summary>
    [Fact]
    [Trait("Category", "Unit")]
    public void TestConfigurationChangeRefreshesPathValidity()
    {
        var settings = new TestEditorSettingsService { MsBuildValid = true };
        using var validation = new EditorSettingsValidation(settings);
        Assert.True(validation.IsMsBuildPathValid);
        Assert.False(validation.IsTextEditorPathValid);
        settings.MsBuildValid = false;
        settings.TextEditorValid = true;

        settings.RaiseConfigurationChanged();

        Assert.False(validation.IsMsBuildPathValid);
        Assert.True(validation.IsTextEditorPathValid);
    }

    /// <summary>Disposed validation preserves its last state when settings later change.</summary>
    [Fact]
    [Trait("Category", "Unit")]
    public void TestDisposeStopsPathValidityUpdates()
    {
        var settings = new TestEditorSettingsService();
        var validation = new EditorSettingsValidation(settings);
        validation.Dispose();
        settings.MsBuildValid = true;
        settings.TextEditorValid = true;

        settings.RaiseConfigurationChanged();

        Assert.False(validation.IsMsBuildPathValid);
        Assert.False(validation.IsTextEditorPathValid);
    }

    [AvaloniaFact]
    [Trait("Category", "Headless")]
    public void CompactSettingsShowsIndependentErrorsAndEnablesConfirmOnRecovery()
    {
        var settings = new TestEditorSettingsService { TextEditorPath = @"D:\Old\Code.exe" };
        var windowService = new TestSettingsWindow();
        var browseMsBuild = new SetMsBuildLocationCommand(null!, settings, new TestLogger<SetEngineLocationCommand>());
        var browseTextEditor = new SetTextEditorLocationCommand(null!, settings, new TestLogger<SetTextEditorLocationCommand>());
        using var vm = new EditorSettingsWindowViewModel(settings, windowService,
            new TestFactory<SetMsBuildLocationCommand>(browseMsBuild), new TestFactory<SetTextEditorLocationCommand>(browseTextEditor));
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        var window = new EditorSettingsWindowView { DataContext = vm };
        window.Resources.Add("Rei.Font.Body", FontFamily.Default);

        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var msBuildError = window.GetControl<TextBlock>("MsBuildError");
            var textEditorError = window.GetControl<TextBlock>("TextEditorError");
            var msBuildPath = window.GetControl<TextBox>("MsBuildPathField");
            var textEditorPath = window.GetControl<TextBox>("TextEditorPathField");
            var confirm = window.GetControl<Button>("ConfirmSettings");
            Assert.True(msBuildPath.IsReadOnly);
            Assert.True(textEditorPath.IsReadOnly);
            Assert.Contains("invalid", msBuildPath.Classes);
            Assert.Equal(settings.TextEditorPath, textEditorPath.Text);
            Assert.Same(browseMsBuild, window.GetControl<Button>("BrowseMsBuild").Command);
            Assert.Same(browseTextEditor, window.GetControl<Button>("BrowseTextEditor").Command);
            Assert.True(msBuildError.IsEffectivelyVisible);
            Assert.True(textEditorError.IsEffectivelyVisible);
            Assert.False(confirm.IsEffectivelyEnabled);
            confirm.Command!.Execute(null);
            Assert.Equal(0, settings.SaveCount);
            Assert.Equal(0, windowService.CloseCount);

            settings.MsBuildValid = true;
            settings.RaiseConfigurationChanged();
            Dispatcher.UIThread.RunJobs();
            Assert.False(msBuildError.IsEffectivelyVisible);
            Assert.True(textEditorError.IsEffectivelyVisible);
            Assert.False(confirm.IsEffectivelyEnabled);

            window.GetControl<Button>("UseSystemDefault").Command!.Execute(null);
            Dispatcher.UIThread.RunJobs();
            Assert.True(string.IsNullOrEmpty(textEditorPath.Text));
            Assert.Equal("System default", textEditorPath.Watermark);
            Assert.False(textEditorError.IsEffectivelyVisible);
            Assert.True(confirm.IsEffectivelyEnabled);
            confirm.Command!.Execute(null);
            Assert.Equal(1, settings.SaveCount);
            Assert.Equal(1, windowService.CloseCount);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }
}
