using System.Threading.Tasks;
using ReiEditor.Utils.Common;

namespace ReiEditor.Models.EditorApp.SettingsWindow;

public interface ISettingsWindowService
{
	IObservable<bool> IsOpened { get; }
	
	void OpenSettingsWindow();
    Task OfferTextEditorPathSettingsAsync();
	void CloseSettingsWindow();
}