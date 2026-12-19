using System;
using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Mixers.Services;

/// <summary>
/// Ponte local 100% opcional entre Mixers e Zefir (zero dependência externa, 0% CPU).
/// Se o Zefir não estiver instalado ou rodando, este serviço permanece em repouso total
/// e o Mixers funciona de forma 100% independente.
/// </summary>
public sealed class ZefirBridgeService : IDisposable
{
    public const string BridgeEventName = "Zefir_Mixers_Bridge_Event_v1";

    private static string BridgeFilePath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "Zefir",
        "mixers-bridge.json");

    public sealed class BridgeState
    {
        public bool GameModeActive { get; set; }
        public string ActiveGameProcess { get; set; } = "";
        public int DuckBackgroundPercent { get; set; } = 20;
        public DateTime TimestampUtc { get; set; }
        public int SenderPid { get; set; }
    }

    private EventWaitHandle? _bridgeEvent;
    private CancellationTokenSource? _cts;
    private Task? _workerTask;

    public event Action<BridgeState>? StateChanged;

    public void Start()
    {
        try
        {
            _bridgeEvent = new EventWaitHandle(false, EventResetMode.AutoReset, BridgeEventName);
            _cts = new CancellationTokenSource();
            var evt = _bridgeEvent;
            var token = _cts.Token;

            _workerTask = Task.Run(() =>
            {
                try
                {
                    var handles = new WaitHandle[] { evt, token.WaitHandle };
                    while (!token.IsCancellationRequested)
                    {
                        int idx = WaitHandle.WaitAny(handles);
                        if (idx == 0)
                        {
                            var state = ReadCurrentState();
                            if (state != null)
                            {
                                StateChanged?.Invoke(state);
                            }
                        }
                        else
                        {
                            break;
                        }
                    }
                }
                catch (ObjectDisposedException)
                {
                }
                catch (OperationCanceledException)
                {
                }
                catch
                {
                }
            }, token);
        }
        catch
        {
        }
    }

    public static BridgeState? ReadCurrentState()
    {
        try
        {
            if (!File.Exists(BridgeFilePath)) return null;
            string json = File.ReadAllText(BridgeFilePath);
            var state = JsonSerializer.Deserialize<BridgeState>(json);
            if (state == null) return null;

            // Se o Zefir encerrou inesperadamente, considera Modo Game encerrado para nunca travar volumes
            if (state.GameModeActive && state.SenderPid > 0 && !IsProcessAlive(state.SenderPid))
            {
                state.GameModeActive = false;
            }
            return state;
        }
        catch
        {
            return null;
        }
    }

    public static bool IsProcessAlive(int pid)
    {
        if (pid <= 0) return false;
        try
        {
            using var p = Process.GetProcessById(pid);
            return !p.HasExited;
        }
        catch
        {
            return false;
        }
    }

    public void Dispose()
    {
        try
        {
            _cts?.Cancel();
            try { _workerTask?.Wait(250); } catch { }
            _workerTask = null;
            _bridgeEvent?.Dispose();
            _bridgeEvent = null;
            _cts?.Dispose();
            _cts = null;
        }
        catch
        {
        }
    }
}
