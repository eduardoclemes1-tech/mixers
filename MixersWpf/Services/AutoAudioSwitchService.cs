using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using NAudio.CoreAudioApi;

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
/// - Cria e descarta MMDeviceEnumerator/COM localmente por chamada para thread-safety em Task.Run.
/// - Detecta chamadas de voz ativas (Discord/PTB/Canary, Vesktop, ArmCord, TeamSpeak 3/5) via sessão WASAPI de captura.
/// </summary>
public static class AutoAudioSwitchService
{
    private const uint DeviceStateActive = 0x00000001;
    private const uint ClsCtxAll = 23;
    private const int AudioSessionStateActive = 1;

    private static readonly Guid PolicyConfigClsid = new("870af99c-171d-4f9e-af0d-e63df40c2bc9");
    private static readonly Guid IidAudioSessionManager2 = new("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F");

    private static readonly Dictionary<string, string> VoiceCallProcesses = new(StringComparer.OrdinalIgnoreCase)
    {
        ["Discord"] = "Discord",
        ["DiscordPTB"] = "Discord PTB",
        ["DiscordCanary"] = "Discord Canary",
        ["Vesktop"] = "Vesktop",
        ["ArmCord"] = "ArmCord",
        ["ts3client_win64"] = "TeamSpeak 3",
        ["ts3client_win32"] = "TeamSpeak 3",
        ["ts5client_win64"] = "TeamSpeak 5",
        ["TeamSpeak"] = "TeamSpeak"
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

    private enum EDataFlow
    {
        Render = 0,
        Capture = 1
    }

    [ComImport]
    [Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
    private class MMDeviceEnumeratorCom { }

    [ComImport]
    [Guid("A95664D2-9614-4F35-A746-DE8DB63617E6")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IMMDeviceEnumeratorCom
    {
        [PreserveSig] int EnumAudioEndpoints(EDataFlow dataFlow, uint dwStateMask, out IMMDeviceCollectionCom ppDevices);
        [PreserveSig] int GetDefaultAudioEndpoint(EDataFlow dataFlow, int role, out IMMDeviceCom ppEndpoint);
    }

    [ComImport]
    [Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IMMDeviceCollectionCom
    {
        [PreserveSig] int GetCount(out uint pcDevices);
        [PreserveSig] int Item(uint nDevice, out IMMDeviceCom ppDevice);
    }

    [ComImport]
    [Guid("D666063F-1587-4E43-81F1-B948E807363F")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IMMDeviceCom
    {
        [PreserveSig] int Activate(ref Guid iid, uint dwClsCtx, IntPtr pActivationParams, [MarshalAs(UnmanagedType.IUnknown)] out object ppInterface);
        [PreserveSig] int OpenPropertyStore(uint stgmAccess, out IntPtr ppProperties);
        [PreserveSig] int GetId([MarshalAs(UnmanagedType.LPWStr)] out string ppstrId);
        [PreserveSig] int GetState(out uint pdwState);
    }

    [ComImport]
    [Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IAudioSessionManager2Com
    {
        [PreserveSig] int GetAudioSessionControl(IntPtr audioSessionGuid, uint streamFlags, out IntPtr sessionControl);
        [PreserveSig] int GetSimpleAudioVolume(IntPtr audioSessionGuid, uint streamFlags, out IntPtr audioVolume);
        [PreserveSig] int GetSessionEnumerator(out IAudioSessionEnumeratorCom sessionEnum);
    }

    [ComImport]
    [Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IAudioSessionEnumeratorCom
    {
        [PreserveSig] int GetCount(out int sessionCount);
        [PreserveSig] int GetSession(int sessionIndex, [MarshalAs(UnmanagedType.IUnknown)] out object session);
    }

    [ComImport]
    [Guid("BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IAudioSessionControl2Com
    {
        [PreserveSig] int GetState(out int state);
        [PreserveSig] int GetDisplayName([MarshalAs(UnmanagedType.LPWStr)] out string displayName);
        [PreserveSig] int SetDisplayName([MarshalAs(UnmanagedType.LPWStr)] string value, ref Guid eventContext);
        [PreserveSig] int GetIconPath([MarshalAs(UnmanagedType.LPWStr)] out string path);
        [PreserveSig] int SetIconPath([MarshalAs(UnmanagedType.LPWStr)] string value, ref Guid eventContext);
        [PreserveSig] int GetGroupingParam(out Guid groupingParam);
        [PreserveSig] int SetGroupingParam(ref Guid overrideValue, ref Guid eventContext);
        [PreserveSig] int RegisterAudioSessionNotification(IntPtr newNotifications);
        [PreserveSig] int UnregisterAudioSessionNotification(IntPtr newNotifications);
        [PreserveSig] int GetSessionIdentifier([MarshalAs(UnmanagedType.LPWStr)] out string retVal);
        [PreserveSig] int GetSessionInstanceIdentifier([MarshalAs(UnmanagedType.LPWStr)] out string retVal);
        [PreserveSig] int GetProcessId(out uint retVal);
        [PreserveSig] int IsSystemSoundsSession();
        [PreserveSig] int SetDuckingPreference(bool optOut);
    }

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

        object? policyObj = null;
        try
        {
            var type = Type.GetTypeFromCLSID(PolicyConfigClsid);
            if (type == null)
                return (false, "Controlador de áudio do Windows indisponível.", null);

            policyObj = Activator.CreateInstance(type);
            if (policyObj is not IPolicyConfig policy)
                return (false, "Interface IPolicyConfig não suportada nesta versão do Windows.", null);

            int hr0 = policy.SetDefaultEndpoint(match.DeviceId, 0); // eConsole
            int hr1 = policy.SetDefaultEndpoint(match.DeviceId, 1); // eMultimedia
            int hr2 = policy.SetDefaultEndpoint(match.DeviceId, 2); // eCommunications

            if (hr0 != 0 && hr1 != 0 && hr2 != 0)
                return (false, $"Windows recusou trocar para {match.Name} (HRESULT 0x{hr1:X8}).", null);

            return (true, $"Áudio alterado para {match.Name}", match.Name);
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.SetDefaultDevice", ex);
            return (false, $"Erro ao trocar áudio para {match.Name}.", null);
        }
        finally
        {
            if (policyObj != null && Marshal.IsComObject(policyObj))
            {
                try { Marshal.ReleaseComObject(policyObj); } catch { }
            }
        }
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

    public static bool IsVoiceCallActive(
        Dictionary<uint, ProcessSnapEntry>? procSnapshot,
        IReadOnlySet<string>? runningProcessNames,
        out string? voiceAppLabel)
    {
        voiceAppLabel = null;
        if (runningProcessNames != null && !VoiceCallProcesses.Keys.Any(runningProcessNames.Contains))
            return false;

        IMMDeviceEnumeratorCom? enumerator = null;
        IMMDeviceCollectionCom? collection = null;
        Dictionary<uint, ProcessSnapEntry>? pidMap = procSnapshot;

        try
        {
            enumerator = (IMMDeviceEnumeratorCom)new MMDeviceEnumeratorCom();
            if (enumerator.EnumAudioEndpoints(EDataFlow.Capture, DeviceStateActive, out collection) != 0 || collection == null)
                return false;

            if (collection.GetCount(out uint count) != 0 || count == 0)
                return false;

            for (uint i = 0; i < count; i++)
            {
                if (collection.Item(i, out var dev) != 0 || dev == null) continue;
                object? mgrObj = null;
                IAudioSessionEnumeratorCom? sesEnum = null;
                try
                {
                    Guid iid = IidAudioSessionManager2;
                    if (dev.Activate(ref iid, ClsCtxAll, IntPtr.Zero, out mgrObj) != 0 || mgrObj is not IAudioSessionManager2Com mgr)
                        continue;

                    if (mgr.GetSessionEnumerator(out sesEnum) != 0 || sesEnum == null)
                        continue;

                    if (sesEnum.GetCount(out int sessionCount) != 0 || sessionCount <= 0)
                        continue;

                    for (int s = 0; s < sessionCount; s++)
                    {
                        if (sesEnum.GetSession(s, out var sessionObj) != 0 || sessionObj == null) continue;
                        try
                        {
                            if (sessionObj is not IAudioSessionControl2Com ctl)
                                continue;

                            if (ctl.GetState(out int state) != 0 || state != AudioSessionStateActive)
                                continue;

                            if (ctl.GetProcessId(out uint pid) != 0 || pid == 0)
                                continue;

                            pidMap ??= OpenAppsService.CaptureProcessSnapshot();
                            if (!pidMap.TryGetValue(pid, out var procEntry) || string.IsNullOrWhiteSpace(procEntry.ExeName))
                                continue;

                            if (VoiceCallProcesses.TryGetValue(procEntry.ExeName, out string? label))
                            {
                                voiceAppLabel = label;
                                return true;
                            }
                        }
                        finally
                        {
                            if (Marshal.IsComObject(sessionObj)) Marshal.ReleaseComObject(sessionObj);
                        }
                    }
                }
                finally
                {
                    if (sesEnum != null && Marshal.IsComObject(sesEnum)) Marshal.ReleaseComObject(sesEnum);
                    if (mgrObj != null && Marshal.IsComObject(mgrObj)) Marshal.ReleaseComObject(mgrObj);
                    if (Marshal.IsComObject(dev)) Marshal.ReleaseComObject(dev);
                }
            }
        }
        catch (Exception ex)
        {
            App.LogError("AutoAudioSwitchService.IsVoiceCallActive", ex);
        }
        finally
        {
            if (collection != null && Marshal.IsComObject(collection)) Marshal.ReleaseComObject(collection);
            if (enumerator != null && Marshal.IsComObject(enumerator)) Marshal.ReleaseComObject(enumerator);
        }

        return false;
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
