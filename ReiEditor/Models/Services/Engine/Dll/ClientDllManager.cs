using System;
using System.IO;
using System.Runtime.InteropServices;
using ReiEditor.Models.Services.Build;
using ReiEditor.Models.Services.Engine.Api;
using ReiEditor.Models.Services.Logging.Loggers;
using ReiEditor.Utils.Common;

namespace ReiEditor.Models.Services.Engine.Dll;

public class ClientDllManager : IClientDllManager, IDisposable
{
    public Utils.Common.IObservable<bool> DllLoaded => _dllLoaded;
    
    private IntPtr _loadedDllPtr;

    private readonly Observable<bool> _dllLoaded = new(false);

    private readonly ILogger<ClientDllManager> _logger;
    private readonly IEditorBuildOutputService _buildOutputService;
    private readonly IEngineApi _engineApi;

    public ClientDllManager(ILogger<ClientDllManager> logger, IEditorBuildOutputService buildOutputService, IEngineApi engineApi)
    {
        _logger = logger;
        _buildOutputService = buildOutputService;
        _engineApi = engineApi;
    }

    public void Dispose()
    {
        UnloadDll();
    }

    public bool DllExists(string? dllPath = null) => File.Exists(ResolveDllPath(dllPath));

    public void LoadDll(string? dllPath = null)
    {
        if (_dllLoaded)
        {
            _logger.LogError("Dll is already loaded");
            return;
        }
            
        var resolvedDllPath = ResolveDllPath(dllPath);

        SetDllDirectory(Path.GetDirectoryName(resolvedDllPath)!);
        _loadedDllPtr = LoadLibrary(Path.GetFileName(resolvedDllPath)!);
        _engineApi.SetDllPtr(_loadedDllPtr);
        _dllLoaded.Value = true;
    }

    public bool UnloadDll()
    {
        try
        {
            if (!_dllLoaded) return true;

            FreeLibrary(_loadedDllPtr);

            _dllLoaded.Value = false;
            _loadedDllPtr = IntPtr.Zero;

            return true;
        }
        catch (Exception e)
        {
            _logger.LogError("Could not unload client DLL");
            _logger.LogException(e);
            return false;
        }
    }
    
    private string ResolveDllPath(string? dllPath)
    {
        if (string.IsNullOrWhiteSpace(dllPath))
        {
            return _buildOutputService.GetLiveOutput().ClientDllPath;
        }

        return Path.GetFullPath(dllPath);
    }
    
    [DllImport("kernel32.dll")]
    private static extern bool SetDllDirectory(string lpPathName);
    
    [DllImport("kernel32.dll")]
    private static extern IntPtr LoadLibrary(string dllToLoad);
    
    [DllImport("kernel32.dll", SetLastError=true)]
    private static extern bool FreeLibrary(IntPtr hModule);
}
