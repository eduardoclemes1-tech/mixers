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
    public Dictionary<string, float> SavedAppVolumes { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public Dictionary<string, bool> SavedAppMutes { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public HashSet<string> PinnedApps { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public HashSet<string> HiddenApps { get; set; } = new(StringComparer.OrdinalIgnoreCase);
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
