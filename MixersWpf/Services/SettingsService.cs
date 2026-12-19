using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;

namespace Mixers.Services;

public class UserSettings
{
    public double Alpha { get; set; } = 0.94;
    public bool TransparentGlass { get; set; } = true;
    public bool Animations { get; set; } = true;
    public string Hotkey { get; set; } = "Ctrl+Alt+M";
    public string MicMuteHotkey { get; set; } = "";
    public string CycleOutputHotkey { get; set; } = "";
    public bool MicsExpanded { get; set; } = true;
    public bool ShowMediaControls { get; set; } = true;
    public bool ShowOsdNotifications { get; set; } = true;
    public bool AutoDuckOnCall { get; set; } = false;
    public bool SyncWithZefir { get; set; } = true;
    public bool RememberAppVolumes { get; set; } = true;
    public bool OnlyActiveApps { get; set; } = false;
    public bool ShowAllOpenApps { get; set; } = true;
    public bool ShowInTaskbar { get; set; } = false;

    // Troca Automática de Áudio (Headset <-> Caixa de Som + Microfone opcional)
    public bool AutoAudioSwitchOnGame { get; set; } = false;
    public bool AutoAudioSwitchOnVoiceCall { get; set; } = false;
    public bool AutoAudioOnlyRestoreIfSwitched { get; set; } = true;
    public string AutoAudioResponseMode { get; set; } = "fast"; // "fast" (0.5s + eventos), "balanced" (1.5s), "eco" (2.5s)
    public int AutoAudioCallGraceSeconds { get; set; } = 1; // 0, 1, 2, 5
    public bool AutoAudioRememberProfileVolume { get; set; } = false;
    public float GameProfileMasterVolume { get; set; } = -1f; // -1 = não salvo
    public float DesktopProfileMasterVolume { get; set; } = -1f; // -1 = não salvo
    public string GameAudioDeviceId { get; set; } = "";
    public string GameAudioDeviceName { get; set; } = "";
    public string DesktopAudioDeviceId { get; set; } = "";
    public string DesktopAudioDeviceName { get; set; } = "";
    public string GameMicDeviceId { get; set; } = "";
    public string GameMicDeviceName { get; set; } = "";
    public string DesktopMicDeviceId { get; set; } = "";
    public string DesktopMicDeviceName { get; set; } = "";
    public HashSet<string> WatchedGameProcesses { get; set; } = CreateDefaultWatchedGames();
    public HashSet<string> WatchedVoiceCallProcesses { get; set; } = CreateDefaultWatchedVoiceApps();

    public Dictionary<string, float> SavedAppVolumes { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public Dictionary<string, bool> SavedAppMutes { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public HashSet<string> PinnedApps { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public HashSet<string> HiddenApps { get; set; } = new(StringComparer.OrdinalIgnoreCase);

    public static HashSet<string> CreateDefaultWatchedGames() => new(StringComparer.OrdinalIgnoreCase)
    {
        "VALORANT-Win64-Shipping",
        "cs2",
        "League of Legends",
        "FortniteClient-Win64-Shipping",
        "r5apex",
        "RainbowSix",
        "Overwatch",
        "RocketLeague",
        "TslGame",
        "GTA5",
        "FiveM_GTAProcess",
        "cod",
        "dota2",
        "eldenring",
        "Cyberpunk2077",
        "RobloxPlayerBeta",
        "Marvel-Win64-Shipping",
        "bf2042"
    };

    public static HashSet<string> CreateDefaultWatchedVoiceApps() => new(StringComparer.OrdinalIgnoreCase)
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
}

public class SettingsService
{
    private readonly string _baseDir;
    private readonly string _settingsPath;

    public UserSettings Settings { get; private set; } = new();

    private static readonly JsonSerializerOptions JsonOpts = new()
    {
        WriteIndented = true,
        PropertyNameCaseInsensitive = true
    };

    public SettingsService()
        : this(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Mixers"))
    {
    }

    internal SettingsService(string baseDir)
    {
        _baseDir = baseDir;
        _settingsPath = Path.Combine(_baseDir, "settings.json");
        Load();
    }

    public void Load()
    {
        try
        {
            if (File.Exists(_settingsPath))
            {
                string json = File.ReadAllText(_settingsPath);
                var loaded = JsonSerializer.Deserialize<UserSettings>(json, JsonOpts);
                if (loaded != null)
                {
                    NormalizeLoadedSettings(loaded);
                    Settings = loaded;
                }
            }
        }
        catch
        {
            Settings = new UserSettings();
        }
    }

    internal static void NormalizeLoadedSettings(UserSettings s)
    {
        s.Alpha = Math.Clamp(s.Alpha, 0.65, 1.0);
        s.Hotkey ??= "Ctrl+Alt+M";
        s.MicMuteHotkey ??= "";
        s.CycleOutputHotkey ??= "";
        s.GameAudioDeviceId ??= "";
        s.GameAudioDeviceName ??= "";
        s.DesktopAudioDeviceId ??= "";
        s.DesktopAudioDeviceName ??= "";
        s.GameMicDeviceId ??= "";
        s.GameMicDeviceName ??= "";
        s.DesktopMicDeviceId ??= "";
        s.DesktopMicDeviceName ??= "";

        string mode = (s.AutoAudioResponseMode ?? "fast").Trim().ToLowerInvariant();
        s.AutoAudioResponseMode = mode is "fast" or "balanced" or "eco" ? mode : "fast";
        s.AutoAudioCallGraceSeconds = s.AutoAudioCallGraceSeconds is 0 or 1 or 2 or 5 ? s.AutoAudioCallGraceSeconds : 1;
        s.GameProfileMasterVolume = s.GameProfileMasterVolume >= 0f ? Math.Clamp(s.GameProfileMasterVolume, 0f, 1f) : -1f;
        s.DesktopProfileMasterVolume = s.DesktopProfileMasterVolume >= 0f ? Math.Clamp(s.DesktopProfileMasterVolume, 0f, 1f) : -1f;

        if (s.WatchedVoiceCallProcesses == null)
        {
            s.WatchedVoiceCallProcesses = UserSettings.CreateDefaultWatchedVoiceApps();
        }
        else
        {
            var calls = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string c in s.WatchedVoiceCallProcesses)
            {
                if (!string.IsNullOrWhiteSpace(c))
                    calls.Add(c.Trim());
            }
            s.WatchedVoiceCallProcesses = calls;
        }

        if (s.WatchedGameProcesses == null)
        {
            s.WatchedGameProcesses = UserSettings.CreateDefaultWatchedGames();
        }
        else
        {
            var games = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string g in s.WatchedGameProcesses)
            {
                if (!string.IsNullOrWhiteSpace(g))
                    games.Add(g.Trim());
            }
            s.WatchedGameProcesses = games;
        }

        // Preserva comparadores case-insensitive após JsonSerializer.Deserialize
        var vols = new Dictionary<string, float>(StringComparer.OrdinalIgnoreCase);
        if (s.SavedAppVolumes != null)
        {
            foreach (var (k, v) in s.SavedAppVolumes)
            {
                if (!string.IsNullOrWhiteSpace(k))
                    vols[k] = Math.Clamp(v, 0f, 1f);
            }
        }
        s.SavedAppVolumes = vols;

        var mutes = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
        if (s.SavedAppMutes != null)
        {
            foreach (var (k, v) in s.SavedAppMutes)
            {
                if (!string.IsNullOrWhiteSpace(k))
                    mutes[k] = v;
            }
        }
        s.SavedAppMutes = mutes;

        s.PinnedApps = s.PinnedApps != null
            ? new HashSet<string>(s.PinnedApps, StringComparer.OrdinalIgnoreCase)
            : new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        s.HiddenApps = s.HiddenApps != null
            ? new HashSet<string>(s.HiddenApps, StringComparer.OrdinalIgnoreCase)
            : new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    }

    public void SaveSettings()
    {
        try
        {
            Directory.CreateDirectory(_baseDir);
            File.WriteAllText(_settingsPath, JsonSerializer.Serialize(Settings, JsonOpts));
        }
        catch
        {
        }
    }
}
