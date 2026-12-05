using System;
using ReiEditor.Models.Services.Logging;
using ReiEditor.Utils;
using ReiEditor.ViewModels.Common;

namespace ReiEditor.ViewModels.Windows.Editor.Console;

public class ConsoleLogMessageViewModel : BaseViewModel
{
    public event Action<ConsoleLogMessageViewModel>? DetailsExpandedEvent;
	
    public RelayCommand ExpandContentsCommand { get; }
	
    public string Time { get; }
    public string Message { get; }
    public LogLevelEnum LogLevel { get; }
    public string Details { get; }
    private readonly bool _hasExtraDetails;
	
    #region Expand

    private bool _expand;
    public bool Expand
    {
        get => _expand;
        set
        {
            if (SetField(ref _expand, value))
            {
                ExpandContentsCommand.InvokeCanExecuteChanged();

                if (value)
                {
                    DetailsExpandedEvent?.Invoke(this);
                }
            }
        }
    }

    #endregion
	
#pragma warning disable CS8618
    public ConsoleLogMessageViewModel() { }
#pragma warning restore CS8618

    public ConsoleLogMessageViewModel(LogMessage message)
    {
        Time = $"{message.Time.Hour:00}:{message.Time.Minute:00}:{message.Time.Second:00}";
        Message = message.Message;
        Details = $"{message.Scope}\n{message.Details}";
        LogLevel = message.Level;
        _hasExtraDetails = !string.IsNullOrWhiteSpace(message.Details);

        ExpandContentsCommand = new RelayCommand(() =>
        {
            Expand = true;
        }, () => !Expand);
    }

    public string GetClipboardText() => _hasExtraDetails
        ? $"{Message}\n{Details}".TrimEnd('\r', '\n').ReplaceLineEndings()
        : Message;
}