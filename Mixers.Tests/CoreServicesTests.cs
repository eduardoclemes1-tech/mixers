using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Media;
using Xunit;
using Mixers.Services;

namespace Mixers.Tests;

public class CoreServicesTests
{
    [Fact]
    public void SettingsService_Load_PreservesCaseInsensitiveCollectionsAndClampsAlpha()
    {
        string tempDir = Path.Combine(Path.GetTempPath(), $"mixers_test_{Guid.NewGuid():N}");
        Directory.CreateDirectory(tempDir);
        try
        {
            string json = """
            {
              "Alpha": 0.1,
              "ShowOsdNotifications": true,
              "SavedAppVolumes": { "Spotify": 1.5, "Discord": 0.6 },
              "SavedAppMutes": { "Chrome": true },
              "PinnedApps": ["Spotify"],
              "HiddenApps": ["MsEdge"]
            }
            """;
            File.WriteAllText(Path.Combine(tempDir, "settings.json"), json);

            var svc = new SettingsService(tempDir);
            Assert.Equal(0.65, svc.Settings.Alpha, precision: 2);
            Assert.True(svc.Settings.SavedAppVolumes.TryGetValue("SPOTIFY", out float spotVol));
            Assert.Equal(1.0f, spotVol, precision: 3);
            Assert.True(svc.Settings.SavedAppMutes.TryGetValue("chrome", out bool chromeMuted));
            Assert.True(chromeMuted);
            Assert.Contains("spotify", svc.Settings.PinnedApps);
            Assert.Contains("msedge", svc.Settings.HiddenApps);
        }
        finally
        {
            try { Directory.Delete(tempDir, recursive: true); } catch { }
        }
    }

    [Fact]
    public void WindowsThemeService_BuildPalette_AdaptsContrastAndGlassAlpha()
    {
        var darkAccent = Color.FromRgb(0, 120, 212);
        var glass = WindowsThemeService.BuildPalette(darkAccent, transparentGlass: true);
        var opaque = WindowsThemeService.BuildPalette(darkAccent, transparentGlass: false);

        Assert.Equal(Colors.White, glass.AccentOnFill);
        Assert.True(opaque.HeaderBand.A > glass.HeaderBand.A);
        Assert.True(opaque.CardBg.A > glass.CardBg.A);

        var brightAccent = Color.FromRgb(250, 220, 60);
        var bright = WindowsThemeService.BuildPalette(brightAccent, transparentGlass: true);
        Assert.True(bright.AccentOnFill.R < 40 && bright.AccentOnFill.G < 40);
    }

    [Theory]
    [InlineData("Ctrl+Alt+M", "Ctrl+Alt+M")]
    [InlineData("shift+f2", "Shift+F2")]
    [InlineData("VK_0xB3", "VK_0xB3")]
    public void HotkeyService_TryParseHotkey_ValidCombos(string input, string expected)
    {
        bool ok = HotkeyService.TryParseHotkey(input, out _, out uint vk, out string norm);
        Assert.True(ok);
        Assert.True(vk > 0);
        Assert.Equal(expected, norm);
    }

    [Theory]
    [InlineData("WhatsApp.Root.exe", "whatsapp", "WhatsApp")]
    [InlineData("vesktop", "vesktop", "Vesktop")]
    [InlineData("ts5client_win64", "ts5client_win64", "TeamSpeak 5")]
    [InlineData("Spotify.exe", "spotify", "Spotify")]
    public void OpenAppsService_NormalizeAppIdentity_MapsFriendlyNames(string raw, string expectedId, string expectedName)
    {
        var (id, name) = OpenAppsService.NormalizeAppIdentity(raw);
        Assert.Equal(expectedId, id);
        Assert.Equal(expectedName, name);
    }

    [Fact]
    public void OpenAppsService_IsHostedAudioHelper_DetectsWebViewAndSteamHelper()
    {
        Assert.True(OpenAppsService.IsHostedAudioHelper("msedgewebview2"));
        Assert.True(OpenAppsService.IsHostedAudioHelper("steamwebhelper"));
        Assert.False(OpenAppsService.IsHostedAudioHelper("spotify"));
    }

    [Fact]
    public void AudioService_ClassifyMicQuality_ReturnsExpectedBands()
    {
        Assert.Equal("Mutado", AudioService.ClassifyMicQuality(0.5f, muted: true).Label);
        Assert.Equal("Silêncio", AudioService.ClassifyMicQuality(0.005f, muted: false).Label);
        Assert.Equal("Baixo", AudioService.ClassifyMicQuality(0.08f, muted: false).Label);
        Assert.Equal("Ideal", AudioService.ClassifyMicQuality(0.45f, muted: false).Label);
        Assert.Equal("Alto!", AudioService.ClassifyMicQuality(0.95f, muted: false).Label);
    }

    [Fact]
    public void InstallationService_BuildUninstallEntryValues_ProducesValidControlPanelMetadata()
    {
        string fakeExe = @"C:\Users\Player\AppData\Local\Programs\Mixers\Mixers.exe";
        var vals = InstallationService.BuildUninstallEntryValues(
            fakeExe,
            version: "3.0.0",
            exeSizeBytes: 64L * 1024 * 1024,
            installDateLocal: new DateTime(2026, 12, 16));

        Assert.Equal("Mixers", vals["DisplayName"]);
        Assert.Equal("3.0.0", vals["DisplayVersion"]);
        Assert.Equal($"{fakeExe},0", vals["DisplayIcon"]);
        Assert.Equal($"\"{fakeExe}\" --uninstall", vals["UninstallString"]);
        Assert.Equal($"\"{fakeExe}\" --uninstall --quiet", vals["QuietUninstallString"]);
        Assert.Equal("20261216", vals["InstallDate"]);
        Assert.Equal(65536, vals["EstimatedSize"]);
        Assert.True(InstallationService.IsPathInsideDir(fakeExe, @"C:\Users\Player\AppData\Local\Programs\Mixers"));
        Assert.False(InstallationService.IsPathInsideDir(@"C:\Users\Player\Downloads\Mixers.exe", @"C:\Users\Player\AppData\Local\Programs\Mixers"));
    }

    [Fact]
    public void SettingsService_Load_PreservesAutoAudioSettingsAndCaseInsensitiveWatchedGames()
    {
        string tempDir = Path.Combine(Path.GetTempPath(), $"mixers_autoaudio_test_{Guid.NewGuid():N}");
        Directory.CreateDirectory(tempDir);
        try
        {
            string json = """
            {
              "AutoAudioSwitchOnGame": true,
              "AutoAudioSwitchOnVoiceCall": true,
              "AutoAudioOnlyRestoreIfSwitched": false,
              "GameAudioDeviceId": "{0.0.0.00000000}.{headset}",
              "GameAudioDeviceName": "HyperX Cloud",
              "DesktopAudioDeviceId": "{0.0.0.00000000}.{speakers}",
              "DesktopAudioDeviceName": "Alto-falantes",
              "WatchedGameProcesses": ["CS2", "Valorant", " "]
            }
            """;
            File.WriteAllText(Path.Combine(tempDir, "settings.json"), json);

            var svc = new SettingsService(tempDir);
            Assert.True(svc.Settings.AutoAudioSwitchOnGame);
            Assert.True(svc.Settings.AutoAudioSwitchOnVoiceCall);
            Assert.False(svc.Settings.AutoAudioOnlyRestoreIfSwitched);
            Assert.Equal("HyperX Cloud", svc.Settings.GameAudioDeviceName);
            Assert.Equal(2, svc.Settings.WatchedGameProcesses.Count);
            Assert.Contains("cs2", svc.Settings.WatchedGameProcesses);
            Assert.Contains("VALORANT", svc.Settings.WatchedGameProcesses);
        }
        finally
        {
            try { Directory.Delete(tempDir, recursive: true); } catch { }
        }
    }

    [Fact]
    public void AutoAudioSwitchService_FindRunningWatchedGame_MatchesExactAliasesAndFiveM()
    {
        var watched = UserSettings.CreateDefaultWatchedGames();

        var procsAlias = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "explorer", "r5apex_dx12" };
        Assert.Equal("r5apex", AutoAudioSwitchService.FindRunningWatchedGame(procsAlias, watched));

        var procsFiveM = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "Discord", "FiveM_b3258_GTAProcess" };
        Assert.Equal("FiveM_GTAProcess", AutoAudioSwitchService.FindRunningWatchedGame(procsFiveM, watched));

        var procsZefir = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "CustomIndieGame" };
        Assert.Equal("CustomIndieGame", AutoAudioSwitchService.FindRunningWatchedGame(procsZefir, watched, "CustomIndieGame.exe"));

        var procsIdle = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "chrome", "spotify" };
        Assert.Null(AutoAudioSwitchService.FindRunningWatchedGame(procsIdle, watched));
    }

    [Theory]
    [InlineData("Headset (WH-1000XM4 Hands-Free AG Audio)", true)]
    [InlineData("Fones Bluetooth Stereo (HFP)", true)]
    [InlineData("HyperX QuadCast", false)]
    [InlineData("Microfone (Realtek Audio)", false)]
    public void AutoAudioSwitchService_IsLikelyBluetoothHandsFree_DetectsHandsFreeProfiles(string deviceName, bool expected)
    {
        Assert.Equal(expected, AutoAudioSwitchService.IsLikelyBluetoothHandsFree(deviceName));
    }

    [Fact]
    public void AutoAudioSwitchService_BuildComboList_IncludesNoneAndDisconnectedPlaceholder()
    {
        var active = new[]
        {
            new AudioEndpointOption { DeviceId = "id-1", Name = "Fones USB", IsDefault = true, IsCapture = true }
        };

        var combo = AutoAudioSwitchService.BuildComboList(
            active,
            savedId: "id-old",
            savedName: "Microfone Mesa",
            isCapture: true,
            includeNone: true);

        Assert.Equal(3, combo.Count);
        Assert.Equal("", combo[0].DeviceId);
        Assert.Equal("Não alterar", combo[0].Name);
        Assert.Equal("✓ Fones USB", combo[1].DisplayLabel);
        Assert.True(combo[2].IsDisconnectedPlaceholder);
        Assert.Equal("Microfone Mesa (desconectado)", combo[2].DisplayLabel);
    }

    [Theory]
    [InlineData("cs2.exe", "cs2")]
    [InlineData("  \"C:\\Games\\VALORANT\\VALORANT-Win64-Shipping.exe\"  ", "VALORANT-Win64-Shipping")]
    [InlineData("r5apex_dx12", "r5apex_dx12")]
    [InlineData("   ", "")]
    public void AutoAudioSwitchService_NormalizeProcessName_CleansPathAndExe(string input, string expected)
    {
        Assert.Equal(expected, AutoAudioSwitchService.NormalizeProcessName(input));
    }

    [Fact]
    public void SettingsService_Load_ValidatesAutoAudioSpeedGraceVolumesAndVoiceApps()
    {
        string tempDir = Path.Combine(Path.GetTempPath(), $"mixers_voice_test_{Guid.NewGuid():N}");
        Directory.CreateDirectory(tempDir);
        try
        {
            string json = """
            {
              "AutoAudioResponseMode": "INVALID",
              "AutoAudioCallGraceSeconds": 99,
              "AutoAudioRememberProfileVolume": true,
              "GameProfileMasterVolume": 1.4,
              "DesktopProfileMasterVolume": -0.5,
              "WatchedVoiceCallProcesses": ["Discord", "Zoom", " "]
            }
            """;
            File.WriteAllText(Path.Combine(tempDir, "settings.json"), json);

            var svc = new SettingsService(tempDir);
            Assert.Equal("fast", svc.Settings.AutoAudioResponseMode);
            Assert.Equal(1, svc.Settings.AutoAudioCallGraceSeconds);
            Assert.True(svc.Settings.AutoAudioRememberProfileVolume);
            Assert.Equal(1.0f, svc.Settings.GameProfileMasterVolume, precision: 3);
            Assert.Equal(-1.0f, svc.Settings.DesktopProfileMasterVolume, precision: 3);
            Assert.Equal(2, svc.Settings.WatchedVoiceCallProcesses.Count);
            Assert.Contains("discord", svc.Settings.WatchedVoiceCallProcesses);
            Assert.Contains("ZOOM", svc.Settings.WatchedVoiceCallProcesses);
        }
        finally
        {
            try { Directory.Delete(tempDir, recursive: true); } catch { }
        }
    }

    [Theory]
    [InlineData("fast", 500)]
    [InlineData("balanced", 1500)]
    [InlineData("eco", 2500)]
    [InlineData("unknown", 500)]
    [InlineData(null, 500)]
    public void AutoAudioSwitchService_GetResponseIntervalMs_ReturnsExpectedIntervals(string? mode, int expectedMs)
    {
        Assert.Equal(expectedMs, AutoAudioSwitchService.GetResponseIntervalMs(mode));
    }

    [Theory]
    [InlineData("Discord", "Discord")]
    [InlineData("DiscordSystemHelper", "Discord")]
    [InlineData("DiscordPTB", "Discord PTB")]
    [InlineData("ts3client_win64", "TeamSpeak 3")]
    [InlineData("WhatsApp.Root.exe", "WhatsApp")]
    [InlineData("CustomVoiceApp", "CustomVoiceApp")]
    public void AutoAudioSwitchService_GetFriendlyVoiceAppName_MapsKnownApps(string raw, string expected)
    {
        Assert.Equal(expected, AutoAudioSwitchService.GetFriendlyVoiceAppName(raw));
    }

    [Fact]
    public void AutoAudioSwitchService_IsVoiceCallActive_RunsWithoutComInvalidCast()
    {
        // Short-circuit com lista vazia
        bool emptyActive = AutoAudioSwitchService.IsVoiceCallActive(
            procSnapshot: null,
            runningProcessNames: new HashSet<string>(StringComparer.OrdinalIgnoreCase),
            out string? emptyLabel);
        Assert.False(emptyActive);
        Assert.Null(emptyLabel);

        // Execução real contra NAudio.CoreAudioApi.MMDeviceEnumerator (sem InvalidCastException)
        var ex = Record.Exception(() =>
        {
            AutoAudioSwitchService.IsVoiceCallActive(
                procSnapshot: null,
                runningProcessNames: null,
                out _,
                UserSettings.CreateDefaultWatchedVoiceApps());
        });
        Assert.Null(ex);
    }

    [Theory]
    [InlineData("{0.0.1.00000000}.{abc}|\\Device\\HarddiskVolume3\\Apps\\100%Test\\Discord.exe%b{guid}", "Discord")]
    [InlineData("{0.0.1.00000000}.{abc}|C:\\Users\\D\\AppData\\Local\\Discord\\app-1.0.9275\\Discord.exe%b{123}", "Discord")]
    [InlineData("", null)]
    [InlineData("sem-separador", null)]
    public void AutoAudioSwitchService_ExtractProcessNameFromSessionId_HandlesPercentInPathAndPercentB(
        string sessionId,
        string? expected)
    {
        Assert.Equal(expected, AutoAudioSwitchService.ExtractProcessNameFromSessionId(sessionId));
    }

    [Fact]
    public void AutoAudioSwitchService_IsVoiceCallActive_RepeatedCallsDoNotThrowOrLeak()
    {
        var watched = UserSettings.CreateDefaultWatchedVoiceApps();
        var ex = Record.Exception(() =>
        {
            for (int i = 0; i < 20; i++)
            {
                AutoAudioSwitchService.IsVoiceCallActive(null, null, out _, watched);
            }
        });
        Assert.Null(ex);
    }

    [Fact]
    public void ZefirBridgeService_StartAndDispose_DoesNotThrow()
    {
        var ex = Record.Exception(() =>
        {
            using var bridge = new ZefirBridgeService();
            bridge.Start();
        });
        Assert.Null(ex);
    }
}
