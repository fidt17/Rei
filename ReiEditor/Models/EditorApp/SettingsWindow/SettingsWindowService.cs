using System.Threading.Tasks;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Models.ProjectManagement.EditorSetup;
using ReiEditor.Models.Services.Logging.Loggers;
using ReiEditor.Utils.Common;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Windows.Editor.Settings;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.Editor.Settings;

namespace ReiEditor.Models.EditorApp.SettingsWindow;

public class SettingsWindowService : ISettingsWindowService
{
	public IObservable<bool> IsOpened => _isOpened;
	private readonly Observable<bool> _isOpened = new(false);

	private EditorSettingsWindowView? _window;

	private readonly IFactory<EditorSettingsWindowViewModel> _vmFactory;
	private readonly ILogger<SettingsWindowService> _logger;
	private readonly IMainWindowService _mainWindowService;
    private readonly IEditorSettingsService _editorSettingsService;

	public SettingsWindowService(IFactory<EditorSettingsWindowViewModel> vmFactory, ILogger<SettingsWindowService> logger,
        IMainWindowService mainWindowService, IEditorSettingsService editorSettingsService)
	{
		_vmFactory = vmFactory;
		_logger = logger;
		_mainWindowService = mainWindowService;
        _editorSettingsService = editorSettingsService;
	}

	public void OpenSettingsWindow()
	{
		if (_isOpened)
		{
			_logger.LogError("Cannot open settings window since it is already active");
			return;
		}

		var vm = _vmFactory.CreateInstance();
		_window = new EditorSettingsWindowView
		{
			DataContext = vm
		};
		_mainWindowService.ShowDialog(_window);
		_isOpened.Value = true;

		_window.Closed += (_, _) =>
		{
			_isOpened.Value = false;
			vm.Dispose();
		};
	}

    public async Task OfferTextEditorPathSettingsAsync()
    {
        if (_isOpened) return;

        var dialog = new ReiConfirmationDialog(
            "Text editor path is invalid",
            "Choose an existing text editor or use the system default in Editor Settings.",
            "Configured path",
            _editorSettingsService.GetTextEditorLocation(),
            "Open Editor Settings");
        if (await dialog.ShowDialog<bool>(_mainWindowService.GetMainWindow())) OpenSettingsWindow();
    }

	public void CloseSettingsWindow()
	{
		if (_window == null)
		{
			_logger.LogError("Cannot close settings window since it is not opened.");
			return;
		}
		
		_window.Close();
	}
}