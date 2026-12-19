using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using NAudio.CoreAudioApi;
using NAudio.CoreAudioApi.Interfaces;

namespace Mixers.Services;

public sealed class AudioEndpointOption
{
    public required string DeviceId { get; init; }
    public required string Name { get; init; }
    public bool IsDefault { get; init; }
    public bool IsCapture { get; init; }
    public bool IsDisconnectedPlaceholder { get; init; }

    public string DisplayLabel => IsDisconnectedPlaceholder
        ? $"{Name} (desconectado)"
        : (IsDefault ? $"✓ {Name}" : Name);
}

/// <summary>
/// Troca Automática de Áudio 100% nativa (Headset ↔ Caixa de Som + Microfone opcional):
/// - Reaproveita IPolicyConfig (AudioService.cs) e OpenAppsService.CaptureProcessSnapshot() (0% risco anti-cheat).
/// - Usa exclusivamente NAudio.CoreAudioApi.MMDeviceEnumerator (sem duplicar COM CLSID BCDE0395, evitando InvalidCastException).
/// - Detecta chamadas de voz ativas (Discord/PTB/Canary/SystemHelper, Vesktop, ArmCord, TeamSpeak 3/5 e apps extras) via sessão WASAPI de captura.
/// </summary>
public static class AutoAudioSwitchService
{
    private static readonly Guid PolicyConfigClsid = new("870af99c-171d-4f9e-af0d-e63df40c2bc9");

    private static readonly Dictionary<string, string> FriendlyVoiceCallNames = new(StringComparer.OrdinalIgnoreCase)
    {
        ["Discord"] = "Discord",
        ["DiscordPTB"] = "Discord PTB",
        ["DiscordCanary"] = "Discord Canary",
        ["DiscordSystemHelper"] = "Discord",
        ["Vesktop"] = "Vesktop",
        ["ArmCord"] = "ArmCord",
        ["ts3client_win64"] = "TeamSpeak 3",
        ["ts3client_win32"] = "TeamSpeak 3",
        ["ts5client_win64"] = "TeamSpeak 5",
        ["TeamSpeak"] = "TeamSpeak",
        ["WhatsApp"] = "WhatsApp",
        ["WhatsApp.Root"] = "WhatsApp",
        ["ms-teams"] = "Teams",
        ["Teams"] = "Teams",
        ["Zoom"] = "Zoom",
        ["Telegram"] = "Telegram",
        ["Skype"] = "Skype",
        ["slack"] = "Slack"
    };

    private static readonly HashSet<string> DefaultVoiceCallProcesses = new(StringComparer.OrdinalIgnoreCase)
    {
        "Discord",
        "DiscordPTB",
        "DiscordCanary",
        "DiscordSystemHelper",
        "Vesktop",
        "ArmCord",
        "ts3client_win64",
        "ts3client_win32",
        "ts5client_win64",
        "TeamSpeak"
    };

    private static readonly Dictionary<string, string[]> GameProcessAliases = new(StringComparer.OrdinalIgnoreCase)
    {
        ["VALORANT-Win64-Shipping"] = new[] { "VALORANT" },
        ["VALORANT"] = new[] { "VALORANT-Win64-Shipping" },
        ["r5apex"] = new[] { "r5apex_dx12" },
        ["RainbowSix"] = new[] { "RainbowSix_Vulkan", "RainbowSix_DX11", "RainbowSix_BE" },
        ["GTA5"] = new[] { "GTA5_Enhanced", "GTAV" },
        ["FiveM_GTAProcess"] = new[] { "FiveM", "FiveM_ChromeBrowser" },
        ["cod"] = new[] { "ModernWarfare", "cod22-cod", "cod23-cod", "cod24-cod" }
    };

    private static readonly Dictionary<string, string> FriendlyGameNames = new(StringComparer.OrdinalIgnoreCase)
    {
        ["VALORANT-Win64-Shipping"] = "Valorant",
        ["VALORANT"] = "Valorant",
        ["cs2"] = "CS2",
        ["League of Legends"] = "League of Legends",
        ["FortniteClient-Win64-Shipping"] = "Fortnite",
        ["r5apex"] = "Apex Legends",
        ["r5apex_dx12"] = "Apex Legends",
        ["RainbowSix"] = "Rainbow Six Siege",
        ["Overwatch"] = "Overwatch 2",
        ["RocketLeague"] = "Rocket League",
        ["TslGame"] = "PUBG",
        ["GTA5"] = "GTA V",
        ["GTA5_Enhanced"] = "GTA V",
        ["FiveM_GTAProcess"] = "FiveM",
        ["cod"] = "Call of Duty",
        ["dota2"] = "Dota 2",
        ["eldenring"] = "Elden Ring",
        ["Cyberpunk2077"] = "Cyberpunk 2077",
        ["RobloxPlayerBeta"] = "Roblox",
        ["Marvel-Win64-Shipping"] = "Marvel Rivals",
        ["bf2042"] = "Battlefield 2042"
    };

    public static string GetFriendlyVoiceAppName(string? processName)
    {
        string norm = NormalizeProcessName(processName);
        if (string.IsNullOrEmpty(norm)) return "Call";

        if (FriendlyVoiceCallNames.TryGetValue(norm, out string? friendly))
            return friendly;

        return norm;
    }

    public static int GetResponseIntervalMs(string? mode) => (mode ?? "").Trim().ToLowerInvariant() switch
    {
        "balanced" => 1500,
        "eco" => 2500,
        _ => 500
    };

    public static string NormalizeProcessName(string? rawInput)
    {
        if (string.IsNullOrWhiteSpace(rawInput)) return "";
        string name = rawInput.Trim().Trim('"');

        int lastSep = Math.Max(name.LastIndexOf('\\'), name.LastIndexOf('/'));
        if (lastSep >= 0 && lastSep + 1 < name.Length)
            name = name[(lastSep + 1)..];
        else if (lastSep == name.Length - 1)
            return "";

        if (name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            name = name[..^4];

        return name.Trim();
    }

    public static string GetFriendlyGameName(string? processName)
    {
        string norm = NormalizeProcessName(processName);
        if (string.IsNullOrEmpty(norm)) return "Jogo";

        if (FriendlyGameNames.TryGetValue(norm, out string? friendly))
            return friendly;

        if (norm.StartsWith("FiveM_", StringComparison.OrdinalIgnoreCase))
            return "FiveM";

        return norm;
    }

    public static bool IsProcessOrAliasRunning(string? watchedProcess, IReadOnlySet<string> runningProcessNames)
    {
        if (runningProcessNames == null || runningProcessNames.Count == 0)
            return false;

        string norm = NormalizeProcessName(watchedProcess);
        if (string.IsNullOrEmpty(norm)) return false;

        if (runningProcessNames.Contains(norm))
            return true;

        if (GameProcessAliases.TryGetValue(norm, out string[]? aliases))
        {
            foreach (string alias in aliases)
            {
                if (runningProcessNames.Contains(alias))
                    return true;
            }
        }

        if (norm.Equals("FiveM_GTAProcess", StringComparison.OrdinalIgnoreCase))
        {
            foreach (string proc in runningProcessNames)
            {
                if (proc.StartsWith("FiveM_b", StringComparison.OrdinalIgnoreCase) &&
                    proc.Contains("GTAProcess", StringComparison.OrdinalIgnoreCase))
                {
                    return true;
                }
            }
        }

        return false;
    }

    public static string? FindRunningWatchedGame(
        IReadOnlySet<string> runningProcessNames,
        IEnumerable<string> watchedGames,
        string? zefirActiveGame = null)
    {
        if (runningProcessNames == null || runningProcessNames.Count == 0)
            return null;

        if (!string.IsNullOrWhiteSpace(zefirActiveGame))
        {
            string zNorm = NormalizeProcessName(zefirActiveGame);
            if (!string.IsNullOrEmpty(zNorm) && IsProcessOrAliasRunning(zNorm, runningProcessNames))
                return zNorm;
        }

        if (watchedGames == null) return null;

        foreach (string raw in watchedGames)
        {
            string norm = NormalizeProcessName(raw);
            if (!string.IsNullOrEmpty(norm) && IsProcessOrAliasRunning(norm, runningProcessNames))
                return norm;
        }

        return null;
    }

    public static bool IsLikelyBluetoothHandsFree(string? deviceName)
    {
        if (string.IsNullOrWhiteSpace(deviceName)) return false;
        return deviceName.Contains("Hands-Free", StringComparison.OrdinalIgnoreCase) ||
               deviceName.Contains("AG Audio", StringComparison.OrdinalIgnoreCase) ||
               deviceName.Contains("Bluetooth", StringComparison.OrdinalIgnoreCase) ||
               deviceName.Contains("HFP", StringComparison.OrdinalIgnoreCase);
    }

    public static List<AudioEndpointOption> BuildComboList(
        IEnumerable<AudioEndpointOption> activeDevices,
        string? savedId,
        string? savedName,
        bool isCapture,
        bool includeNone)
    {
        var list = new List<AudioEndpointOption>();
        if (includeNone)
        {
            list.Add(new AudioEndpointOption
            {
                DeviceId = "",
                Name = "Não alterar",
                IsCapture = isCapture
            });
        }

        if (activeDevices != null)
        {
            list.AddRange(activeDevices);
        }

        if (!string.IsNullOrWhiteSpace(savedId) &&
            !list.Any(d => d.DeviceId.Equals(savedId, StringComparison.OrdinalIgnoreCase)))
        {
            list.Add(new AudioEndpointOption
            {
                DeviceId = savedId,
                Name = string.IsNullOrWhiteSpace(savedName) ? "Dispositivo salvo" : savedName,
                IsCapture = isCapture,
                IsDisconnectedPlaceholder = true
            });
        }

        return list;
    }

    public static List<AudioEndpointOption> GetPlaybackDevices()
        => EnumerateEndpoints(DataFlow.Render, isCapture: false);

    public static List<AudioEndpointOption> GetCaptureDevices()
        => EnumerateEndpoints(DataFlow.Capture, isCapture: true);

    public static AudioEndpointOption? GetDefaultPlaybackDevice()
        => GetPlaybackDevices().FirstOrDefault(d => d.IsDefault);

    public static AudioEndpointOption? GetDefaultCaptureDevice()
        => GetCaptureDevices().FirstOrDefault(d => d.IsDefault);

    public static bool IsDeviceCurrentlyDefault(string? deviceId, string? fallbackName, bool isCapture)
    {
        if (string.IsNullOrWhiteSpace(deviceId) && string.IsNullOrWhiteSpace(fallbackName))
            return false;

        var def = isCapture ? GetDefaultCaptureDevice() : GetDefaultPlaybackDevice();
        if (def == null) return false;

        if (!string.IsNullOrWhiteSpace(deviceId) &&
            def.DeviceId.Equals(deviceId, StringComparison.OrdinalIgnoreCase))
            return true;

        if (!string.IsNullOrWhiteSpace(fallbackName) &&
            def.Name.Equals(fallbackName, StringComparison.OrdinalIgnoreCase))
            return true;

        return false;
    }

        internal static bool TrySetDefaultEndpointCom(string deviceId, out int lastHr)
    {
        lastHr = -1;
        object? policyObj = null;
        try
        {
            var type = Type.GetTypeFromCLSID(PolicyConfigClsid);
            if (type == null) return false;

            policyObj = Activator.CreateInstance(type);
            if (policyObj is not IPolicyConfig policy) return false;

            int hr0 = policy.SetDefaultEndpoint(deviceId, 0); // eConsole
            int hr1 = policy.SetDefaultEndpoint(deviceId, 1); // eMultimedia
            int hr2 = policy.SetDefaultEndpoint(deviceId, 2); // eCommunications
            lastHr = hr1;

            return hr0 == 0 || hr1 == 0 || hr2 == 0;
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.TrySetDefaultEndpointCom", ex);
            return false;
        }
        finally
        {
            if (policyObj != null && Marshal.IsComObject(policyObj))
            {
                try { Marshal.ReleaseComObject(policyObj); } catch { }
            }
        }
    }

    public static (bool Ok, string Message, string? AppliedName) SetDefaultDevice(
        string? deviceId,
        string? fallbackName,
        bool isCapture)
    {
        if (string.IsNullOrWhiteSpace(deviceId) && string.IsNullOrWhiteSpace(fallbackName))
            return (false, "Nenhum dispositivo selecionado.", null);

        var activeDevices = isCapture ? GetCaptureDevices() : GetPlaybackDevices();
        AudioEndpointOption? match = null;

        if (!string.IsNullOrWhiteSpace(deviceId))
        {
            match = activeDevices.FirstOrDefault(d => d.DeviceId.Equals(deviceId, StringComparison.OrdinalIgnoreCase));
        }
        if (match == null && !string.IsNullOrWhiteSpace(fallbackName))
        {
            match = activeDevices.FirstOrDefault(d => d.Name.Equals(fallbackName, StringComparison.OrdinalIgnoreCase));
        }

        if (match == null)
        {
            string label = string.IsNullOrWhiteSpace(fallbackName) ? "Dispositivo" : fallbackName;
            return (false, $"{label} não está conectado no momento.", null);
        }

        // Evita re-aplicar COM se já for o dispositivo padrão (sem estalo/reinit de áudio)
        if (match.IsDefault)
        {
            return (true, $"Áudio já está em {match.Name}", match.Name);
        }

        if (!TrySetDefaultEndpointCom(match.DeviceId, out int lastHr))
        {
            if (lastHr != -1)
                return (false, $"Windows recusou trocar para {match.Name} (HRESULT 0x{lastHr:X8}).", null);
            return (false, $"Não foi possível trocar áudio para {match.Name}.", null);
        }

        return (true, $"Áudio alterado para {match.Name}", match.Name);
    }

    public static (bool Ok, string Message, string? AppliedName) ApplyAudioProfile(UserSettings settings, bool toHeadset)
    {
        string outId = toHeadset ? settings.GameAudioDeviceId : settings.DesktopAudioDeviceId;
        string outName = toHeadset ? settings.GameAudioDeviceName : settings.DesktopAudioDeviceName;

        var res = SetDefaultDevice(outId, outName, isCapture: false);
        if (!res.Ok) return res;

        string micId = toHeadset ? settings.GameMicDeviceId : settings.DesktopMicDeviceId;
        string micName = toHeadset ? settings.GameMicDeviceName : settings.DesktopMicDeviceName;
        if (!string.IsNullOrWhiteSpace(micId))
        {
            SetDefaultDevice(micId, micName, isCapture: true);
        }

        return res;
    }

    private static bool TryWithRenderDevice<T>(
        string? deviceId,
        string? fallbackName,
        Func<MMDevice, T> action,
        out T result)
    {
        result = default!;
        if (string.IsNullOrWhiteSpace(deviceId) && string.IsNullOrWhiteSpace(fallbackName))
            return false;

        try
        {
            using var enumerator = new MMDeviceEnumerator();
            var devices = enumerator.EnumerateAudioEndPoints(DataFlow.Render, DeviceState.Active);
            try
            {
                MMDevice? match = null;
                if (!string.IsNullOrWhiteSpace(deviceId))
                    match = devices.FirstOrDefault(d => d.ID.Equals(deviceId, StringComparison.OrdinalIgnoreCase));
                if (match == null && !string.IsNullOrWhiteSpace(fallbackName))
                    match = devices.FirstOrDefault(d => string.Equals(d.FriendlyName?.Trim(), fallbackName.Trim(), StringComparison.OrdinalIgnoreCase));

                if (match == null) return false;
                result = action(match);
                return true;
            }
            finally
            {
                foreach (var d in devices)
                {
                    try { d.Dispose(); } catch { }
                }
            }
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.TryWithRenderDevice", ex);
            return false;
        }
    }

    public static float? GetDeviceMasterVolume(string? deviceId, string? fallbackName)
    {
        return TryWithRenderDevice(
            deviceId,
            fallbackName,
            dev => Math.Clamp(dev.AudioEndpointVolume.MasterVolumeLevelScalar, 0f, 1f),
            out float vol)
            ? vol
            : null;
    }

    public static bool SetDeviceMasterVolume(string? deviceId, string? fallbackName, float scalarVolume)
    {
        float clamped = Math.Clamp(scalarVolume, 0f, 1f);
        return TryWithRenderDevice(
            deviceId,
            fallbackName,
            dev =>
            {
                dev.AudioEndpointVolume.MasterVolumeLevelScalar = clamped;
                return true;
            },
            out _);
    }

    public static bool IsVoiceCallActive(
        Dictionary<uint, ProcessSnapEntry>? procSnapshot,
        IReadOnlySet<string>? runningProcessNames,
        out string? voiceAppLabel,
        IReadOnlySet<string>? watchedVoiceApps = null)
    {
        voiceAppLabel = null;
        var watched = (watchedVoiceApps != null && watchedVoiceApps.Count > 0)
            ? watchedVoiceApps
            : DefaultVoiceCallProcesses;

        if (runningProcessNames != null && !watched.Any(runningProcessNames.Contains))
            return false;

        Dictionary<uint, ProcessSnapEntry>? pidMap = procSnapshot;
        bool found = false;

        try
        {
            using var enumerator = new MMDeviceEnumerator();
            var devices = enumerator.EnumerateAudioEndPoints(DataFlow.Capture, DeviceState.Active);
            try
            {
                foreach (var dev in devices)
                {
                    if (found) break;
                    try
                    {
                        var mgr = dev.AudioSessionManager;
                        mgr.RefreshSessions();
                        var sessions = mgr.Sessions;
                        if (sessions == null) continue;

                        for (int s = 0; s < sessions.Count; s++)
                        {
                            AudioSessionControl? ctl = null;
                            try
                            {
                                ctl = sessions[s];
                                if (ctl == null) continue;
                                if (found || ctl.State != AudioSessionState.AudioSessionStateActive)
                                    continue;

                                uint pid = 0;
                                try { pid = ctl.GetProcessID; } catch { }

                                string? procName = null;
                                if (pid != 0)
                                {
                                    pidMap ??= OpenAppsService.CaptureProcessSnapshot();
                                    if (pidMap.TryGetValue(pid, out var procEntry) && !string.IsNullOrWhiteSpace(procEntry.ExeName))
                                    {
                                        procName = procEntry.ExeName;
                                    }
                                }

                                if (string.IsNullOrWhiteSpace(procName))
                                {
                                    string sid = "";
                                    try { sid = ctl.GetSessionIdentifier ?? ""; } catch { }
                                    procName = ExtractProcessNameFromSessionId(sid);
                                }

                                if (!string.IsNullOrWhiteSpace(procName))
                                {
                                    string norm = NormalizeProcessName(procName);
                                    if (!string.IsNullOrEmpty(norm) && watched.Contains(norm))
                                    {
                                        voiceAppLabel = GetFriendlyVoiceAppName(norm);
                                        found = true;
                                    }
                                }
                            }
                            catch
                            {
                            }
                            finally
                            {
                                try { ctl?.Dispose(); } catch { }
                            }
                        }
                    }
                    catch
                    {
                    }
                }
            }
            finally
            {
                foreach (var dev in devices)
                {
                    try { dev.Dispose(); } catch { }
                }
            }
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.IsVoiceCallActive", ex);
        }

        return found;
    }

    internal static string? ExtractProcessNameFromSessionId(string? sessionId)
    {
        if (string.IsNullOrWhiteSpace(sessionId)) return null;
        int pipeIdx = sessionId.IndexOf('|');
        if (pipeIdx < 0 || pipeIdx + 1 >= sessionId.Length) return null;

        string payload = sessionId[(pipeIdx + 1)..];
        int pctIdx = payload.IndexOf("%b", StringComparison.OrdinalIgnoreCase);
        if (pctIdx >= 0) payload = payload[..pctIdx];

        string norm = NormalizeProcessName(payload);
        return string.IsNullOrWhiteSpace(norm) ? null : norm;
    }

    private static List<AudioEndpointOption> EnumerateEndpoints(DataFlow flow, bool isCapture)
    {
        var list = new List<AudioEndpointOption>();
        try
        {
            using var enumerator = new MMDeviceEnumerator();
            string defaultId = "";
            try
            {
                using var def = enumerator.GetDefaultAudioEndpoint(flow, Role.Multimedia);
                defaultId = def?.ID ?? "";
            }
            catch
            {
                defaultId = "";
            }

            var devices = enumerator.EnumerateAudioEndPoints(flow, DeviceState.Active);
            foreach (var dev in devices)
            {
                try
                {
                    string id = dev.ID;
                    if (string.IsNullOrWhiteSpace(id)) continue;
                    string name = string.IsNullOrWhiteSpace(dev.FriendlyName) ? id : dev.FriendlyName.Trim();
                    list.Add(new AudioEndpointOption
                    {
                        DeviceId = id,
                        Name = name,
                        IsDefault = id.Equals(defaultId, StringComparison.OrdinalIgnoreCase),
                        IsCapture = isCapture
                    });
                }
                finally
                {
                    dev.Dispose();
                }
            }
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.EnumerateEndpoints", ex);
        }

        return list
            .OrderByDescending(d => d.IsDefault)
            .ThenBy(d => d.Name, StringComparer.OrdinalIgnoreCase)
            .ToList();
    }
}
