using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using Microsoft.Win32;
using Mixers.Controls;
using Mixers.Services;

namespace Mixers;

public partial class MainWindow : Window
{
    private const double BaseWindowWidth = 372;
    private const double MinWindowHeight = 420;
    private const double MaxWindowHeight = 670;

    private static readonly SolidColorBrush PrimaryTextBrush = CreateFrozenBrush(Color.FromRgb(242, 242, 245));
    private static readonly SolidColorBrush SecondaryTextBrush = CreateFrozenBrush(Color.FromRgb(200, 200, 212));
    private static readonly SolidColorBrush MutedTextBrush = CreateFrozenBrush(Color.FromRgb(154, 154, 166));
    private static readonly SolidColorBrush EmeraldBrush = CreateFrozenBrush(Color.FromRgb(16, 185, 129));
    private static readonly SolidColorBrush AmberBrush = CreateFrozenBrush(Color.FromRgb(251, 191, 36));
    private static readonly SolidColorBrush SubtleButtonBrush = CreateFrozenBrush(Color.FromArgb(24, 255, 255, 255));
    private static readonly SolidColorBrush DangerActiveBrush = CreateFrozenBrush(Color.FromRgb(158, 42, 68));

    private static readonly HashSet<string> CallApps = new(StringComparer.OrdinalIgnoreCase)
    {
        "discord", "discordptb", "discordcanary", "vesktop", "armcord",
        "ts3client_win64", "ts5client_win64",
        "teams", "ms-teams", "zoom", "skype", "slack", "webex", "obs64"
    };

    private static readonly HashSet<string> MediaApps = new(StringComparer.OrdinalIgnoreCase)
    {
        "spotify", "vlc", "chrome", "msedge", "firefox", "opera", "brave", "applemusic", "tidal", "music.ui"
    };

    private static SolidColorBrush CreateFrozenBrush(Color c)
    {
        var b = new SolidColorBrush(c);
        b.Freeze();
        return b;
    }

    private SolidColorBrush AccentForegroundBrush() => CreateFrozenBrush(_theme.AccentOnFill);

    private readonly AudioService _audio = new();
    private readonly SettingsService _settings = new();
    private readonly HotkeyService _hotkey = new();
    private readonly ZefirBridgeService _zefirBridge = new();
    private readonly TrayService _tray;
    private readonly WindowEventWatcher _windowWatcher;
    private readonly OsdWindow _osd = new();
    private FluentThemePalette _theme;

    private readonly DispatcherTimer _sessionTimer;
    private readonly DispatcherTimer _meterTimer;
    private readonly DispatcherTimer _bgMonitorTimer;
    private readonly DispatcherTimer _captureAutoAudioTimer;
    private readonly DispatcherTimer _settingsSaveTimer;
    private readonly DispatcherTimer _realtimeRefreshTimer;

    private readonly Dictionary<string, AppRowWidgets> _appRows = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, MicRowWidgets> _micRows = new(StringComparer.OrdinalIgnoreCase);
    private readonly HashSet<string> _seenSessionInstances = new(StringComparer.OrdinalIgnoreCase);
    private readonly HashSet<string> _knownAppIds = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, (float Volume, bool Muted)> _activeAppOverrides = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, DateTime> _lastAppActiveUtc = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, float> _duckedOriginalVolumes = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, float> _zefirDuckedOriginalVolumes = new(StringComparer.OrdinalIgnoreCase);
    private bool _zefirGameModeActive;
    private int _zefirSenderPid;
    private float _zefirDuckTargetVol = 0.20f;
    private string _zefirActiveGameId = "";
    private DateTime _lastCallSoundUtc = DateTime.MinValue;
    private DateTime _lastTrayIconSyncUtc = DateTime.MinValue;
    private bool _pendingDevicesRebuild;
    private bool _isMediaPlaying;

    private List<AppSessionInfo> _sessions = new();
    private List<MicrophoneInfo> _mics = new();

    private bool _isVisible;
    private bool _settingsOpen;
    private bool _devicesOpen;
    private bool _pinned;
    private bool _confirmOpen;
    private Action? _pendingConfirmAction;
    private int _recordingHotkeyId;
    private bool _updating;
    private bool _isRefreshingAudio;
    private bool _isBgMonitorRunning;
    private UpdateInfo? _pendingUpdate;
    private DateTime _lastSliderEdit = DateTime.MinValue;

    private sealed class AppRowWidgets
    {
        public required AppSessionInfo Session { get; set; }
        public required Button IconBtn { get; init; }
        public required VolumeSliderControl Slider { get; init; }
        public required TextBlock PercentText { get; init; }
        public bool LastMuted { get; set; }
        public int LastVolumePct { get; set; }
    }

    private sealed class MicRowWidgets
    {
        public required MicrophoneInfo Mic { get; set; }
        public required Button IconBtn { get; init; }
        public required TextBlock IconGlyph { get; init; }
        public required VolumeSliderControl Slider { get; init; }
        public required TextBlock PercentText { get; init; }
        public bool LastMuted { get; set; }
        public int LastVolumePct { get; set; }
        public string LastQualityLabel { get; set; } = "";
    }

    public MainWindow(bool startMinimized)
    {
        InitializeComponent();

        Icon = TrayService.CreateWindowIconSource();
        ShowInTaskbar = _settings.Settings.ShowInTaskbar;
        _osd.NotificationsEnabled = _settings.Settings.ShowOsdNotifications;

        _tray = new TrayService(
            onToggle: () => Dispatcher.Invoke(ToggleFlyout),
            onToggleMicMute: () => Dispatcher.Invoke(ToggleGlobalMicMute),
            onCycleOutput: () => Dispatcher.Invoke(CycleOutputDevice),
            onToggleAutostart: () => Dispatcher.Invoke(ToggleAutostartFromTray),
            isAutostart: WindowsThemeService.IsAutostartEnabled,
            onCheckUpdates: () => Dispatcher.Invoke(() => _ = CheckUpdatesAsync(manual: true)),
            onQuit: () => Dispatcher.Invoke(QuitApplication),
            onTrayWheelDelta: step => Dispatcher.BeginInvoke(() => OnTrayWheelVolume(step)));

        _theme = WindowsThemeService.BuildPalette(
            WindowsThemeService.GetWindowsAccentColor(),
            _settings.Settings.TransparentGlass);
        ApplyTheme();

        VersionBadgeText.Text = $"v{App.AppVersion}";
        StatusText.Text = $"Mixers v{App.AppVersion}";
        TransparentGlassCheck.IsChecked = _settings.Settings.TransparentGlass;
        ShowInTaskbarCheck.IsChecked = _settings.Settings.ShowInTaskbar;
        AnimationsCheck.IsChecked = _settings.Settings.Animations;
        ShowOsdCheck.IsChecked = _settings.Settings.ShowOsdNotifications;
        MediaControlsCheck.IsChecked = _settings.Settings.ShowMediaControls;
        ShowAllOpenAppsCheck.IsChecked = _settings.Settings.ShowAllOpenApps;
        OnlyActiveCheck.IsChecked = _settings.Settings.OnlyActiveApps;
        RememberVolCheck.IsChecked = _settings.Settings.RememberAppVolumes;
        SyncSavedStatesToAudioService();
        AutoDuckCheck.IsChecked = _settings.Settings.AutoDuckOnCall;
        SyncZefirCheck.IsChecked = _settings.Settings.SyncWithZefir;
        AutostartCheck.IsChecked = WindowsThemeService.IsAutostartEnabled();
        PinCheck.IsChecked = false;
        MediaBar.Visibility = _settings.Settings.ShowMediaControls ? Visibility.Visible : Visibility.Collapsed;
        UpdateRestoreHiddenButton();
        UpdateInstallStatusUi();

        int savedAlphaPct = (int)Math.Clamp(Math.Round(_settings.Settings.Alpha * 100), 65, 100);
        OpacitySlider.Value = savedAlphaPct;
        OpacityPercentText.Text = $"{savedAlphaPct}%";
        OpacitySlider.ValueChanged += OnOpacityChanged;

        MasterSlider.ValueChanged += OnMasterSliderChanged;

        _hotkey.Attach(this);
        _hotkey.Register(HotkeyService.OpenHotkeyId, _settings.Settings.Hotkey, () => Dispatcher.Invoke(ToggleFlyout));
        _hotkey.Register(HotkeyService.MicMuteHotkeyId, _settings.Settings.MicMuteHotkey, () => Dispatcher.Invoke(ToggleGlobalMicMute));
        _hotkey.Register(HotkeyService.CycleOutputHotkeyId, _settings.Settings.CycleOutputHotkey, () => Dispatcher.Invoke(CycleOutputDevice));
        RefreshHotkeyButtons();

        _sessionTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1.8) };
        _sessionTimer.Tick += (_, _) =>
        {
            if (_isVisible && (DateTime.UtcNow - _lastSliderEdit).TotalMilliseconds > 600)
            {
                _ = RefreshAudioStateAsync(forceRebuild: false);
            }
        };

        _realtimeRefreshTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(220) };
        _realtimeRefreshTimer.Tick += (_, _) =>
        {
            _realtimeRefreshTimer.Stop();
            if ((DateTime.UtcNow - _lastSliderEdit).TotalMilliseconds <= 350)
            {
                _realtimeRefreshTimer.Start();
                return;
            }

            bool rebuildDevices = _pendingDevicesRebuild;
            _pendingDevicesRebuild = false;
            if (rebuildDevices)
            {
                _audio.MarkEndpointsDirty();
                _audio.EnsureCaptureEndpointsReady();
                RefreshAutoAudioDevicesUi();
            }

            if (_isVisible)
            {
                _ = RefreshAudioStateAsync(forceRebuild: rebuildDevices);
            }
            else
            {
                _ = RunBackgroundAudioAutomationsAsync(forceSessionScan: true);
            }
        };

        _audio.SessionsChanged += OnAudioSessionsChanged;
        _audio.DevicesChanged += OnAudioDevicesChanged;
        _audio.CaptureActivityChanged += OnCaptureActivityChanged;
        _windowWatcher = new WindowEventWatcher(OnOpenWindowsChanged);

        _captureAutoAudioTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(160) };
        _captureAutoAudioTimer.Tick += (_, _) =>
        {
            _captureAutoAudioTimer.Stop();
            _ = RunBackgroundAudioAutomationsAsync(forceSessionScan: false);
        };

        _meterTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(55) };
        _meterTimer.Tick += (_, _) =>
        {
            if (_isVisible && !_settingsOpen)
            {
                UpdateLiveMeters();
            }
        };

        _bgMonitorTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(5) };
        _bgMonitorTimer.Tick += (_, _) => _ = RunBackgroundAudioAutomationsAsync(forceSessionScan: false);
        _bgMonitorTimer.Start();

        InitializeAutoAudioUi();

        _settingsSaveTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(400) };
        _settingsSaveTimer.Tick += (_, _) =>
        {
            _settingsSaveTimer.Stop();
            _settings.SaveSettings();
        };

        SystemEvents.DisplaySettingsChanged += OnSystemDisplayChanged;
        SystemEvents.UserPreferenceChanged += OnSystemUserPreferenceChanged;

        SourceInitialized += (_, _) => WindowsThemeService.SetAcrylicBlur(this, _settings.Settings.TransparentGlass);
        Deactivated += (_, _) => OnWindowDeactivated();
        PreviewKeyDown += OnWindowKeyDown;

        UpdateMicsVisibilityVisual();
        if (!startMinimized)
        {
            RefreshAudioState(forceRebuild: true);
        }
        else
        {
            // Carrega microfones mesmo ao iniciar minimizado para exibir o ícone real de mute na bandeja
            _ = _audio.RefreshMicrophones();
            _tray.UpdateIconState(_audio.GetMasterMute(), _audio.AreAllMicsMuted());
        }

        // Ponte opcional Zefir <-> Mixers (0% CPU se Zefir não estiver instalado)
        _zefirBridge.StateChanged += state => Dispatcher.BeginInvoke(() => _ = HandleZefirBridgeStateAsync(state));
        _zefirBridge.Start();
        var initialZefir = ZefirBridgeService.ReadCurrentState();
        if (initialZefir != null && initialZefir.GameModeActive)
        {
            _ = HandleZefirBridgeStateAsync(initialZefir);
        }

        if (startMinimized)
        {
            Hide();
            _isVisible = false;
        }

        _ = Task.Delay(3000).ContinueWith(_ =>
        {
            if (!Dispatcher.HasShutdownStarted && !Dispatcher.HasShutdownFinished)
                Dispatcher.BeginInvoke(() => _ = CheckUpdatesAsync(manual: false));
        });
    }

    // ------------------------------------------------------------------
    // Tema dinâmico do Windows 11 Fluent Grafite (idêntico ao Zefir)
    // ------------------------------------------------------------------
    private void ApplyTheme()
    {
        var accentBrush = CreateFrozenBrush(_theme.Accent);
        var accentHoverBrush = CreateFrozenBrush(_theme.AccentHover);
        var accentSoftBrush = CreateFrozenBrush(_theme.AccentSoft);
        var accentBorderBrush = CreateFrozenBrush(_theme.AccentBorder);
        var accentTextBrush = CreateFrozenBrush(_theme.AccentText);
        var accentOnFillBrush = CreateFrozenBrush(_theme.AccentOnFill);
        var cardBrush = CreateFrozenBrush(_theme.CardBg);
        var subCardBrush = CreateFrozenBrush(_theme.CardSubBg);
        var cardBorderBrush = CreateFrozenBrush(_theme.CardBorder);

        var res = Application.Current.Resources;
        res["AccentBrush"] = accentBrush;
        res["AccentHoverBrush"] = accentHoverBrush;
        res["AccentSoftBrush"] = accentSoftBrush;
        res["AccentBorderBrush"] = accentBorderBrush;
        res["AccentTextBrush"] = accentTextBrush;
        res["AccentOnFillBrush"] = accentOnFillBrush;
        res["SurfaceCardBrush"] = cardBrush;
        res["SurfaceSubCardBrush"] = subCardBrush;
        res["SurfaceBorderBrush"] = cardBorderBrush;

        RootBorder.BorderBrush = CreateFrozenBrush(_theme.PanelBorder);
        var headerBrush = CreateFrozenBrush(_theme.HeaderBand);
        var listBrush = CreateFrozenBrush(_theme.ListBand);

        MasterBand.Background = headerBrush;
        MicsHeaderBand.Background = headerBrush;
        SettingsHeaderBand.Background = headerBrush;
        SettingsFooterBand.Background = headerBrush;

        AppsListBand.Background = listBrush;
        MicsListBand.Background = listBrush;
        SettingsBodyBand.Background = listBrush;

        ApplySliderPalette(MasterSlider);
        ApplySliderPalette(OpacitySlider);
        foreach (var row in _appRows.Values) ApplySliderPalette(row.Slider);
        foreach (var row in _micRows.Values) ApplySliderPalette(row.Slider);
        _osd.ApplyTheme(_theme);
        _tray?.RefreshAccentColors();

        if (IsLoaded)
        {
            WindowsThemeService.SetAcrylicBlur(this, _settings.Settings.TransparentGlass);
            UpdateInstallStatusUi();
            RenderWatchedGamesChips();
        }
    }

    private void ApplySliderPalette(VolumeSliderControl slider)
    {
        slider.ApplyColors(
            _theme.Accent,
            _theme.AccentHover,
            _theme.TrackUnfilled,
            _theme.TrackMuted,
            _theme.ThumbMuted);
    }

    private void OnSystemDisplayChanged(object? sender, EventArgs e)
    {
        Dispatcher.BeginInvoke(() =>
        {
            if (_isVisible) PositionBottomRight();
        });
    }

    private void OnSystemUserPreferenceChanged(object sender, UserPreferenceChangedEventArgs e)
    {
        if (e.Category is UserPreferenceCategory.General or UserPreferenceCategory.Color or UserPreferenceCategory.VisualStyle)
        {
            Dispatcher.BeginInvoke(() =>
            {
                _theme = WindowsThemeService.BuildPalette(
                    WindowsThemeService.GetWindowsAccentColor(),
                    _settings.Settings.TransparentGlass);
                ApplyTheme();
            });
        }
    }

    private void ScheduleSaveSettings()
    {
        _settingsSaveTimer.Stop();
        _settingsSaveTimer.Start();
    }

    // ------------------------------------------------------------------
    // Posicionamento responsivo + animações GPU
    // ------------------------------------------------------------------
    private void PositionBottomRight()
    {
        Rect workArea = SystemParameters.WorkArea;
        const double margin = 12;

        double maxAllowedW = Math.Max(300, workArea.Width - margin * 2);
        Width = Math.Min(BaseWindowWidth, maxAllowedW);

        double maxAllowedH = Math.Min(MaxWindowHeight, Math.Max(340, workArea.Height - margin * 2));
        double minAllowedH = Math.Min(MinWindowHeight, maxAllowedH);
        Height = Math.Clamp(ComputeDesiredHeight(), minAllowedH, maxAllowedH);

        Left = Math.Max(workArea.Left + margin, workArea.Right - Width - margin);
        Top = Math.Max(workArea.Top + margin, workArea.Bottom - Height - margin);
    }

    private double ComputeDesiredHeight()
    {
        double h = _settings.Settings.ShowMediaControls ? 132 : 96;
        if (_devicesOpen) h += 110;
        if (UpdateBanner.Visibility == Visibility.Visible) h += 36;

        int appCount = Math.Max(1, _sessions.Count);
        h += Math.Min(appCount, 7) * 44 + 12;

        h += 40;
        if (_settings.Settings.MicsExpanded)
        {
            int micCount = Math.Max(1, _mics.Count);
            h += Math.Min(micCount, 2) * 44 + 8;
        }

        return h;
    }

    public void ToggleFlyout()
    {
        if (_isVisible) HideFlyout();
        else ShowFlyout();
    }

    public void ShowFlyout()
    {
        _isVisible = true;
        CloseOutputDevicesPanel();
        CloseConfirmOverlay();
        SwitchToMixerView(instant: true);
        RefreshAudioState(forceRebuild: false);
        PositionBottomRight();

        double targetAlpha = Math.Clamp(_settings.Settings.Alpha, 0.65, 1.0);

        if (_settings.Settings.Animations)
        {
            Opacity = 0;
            RootTranslate.Y = 12;
            Show();
            Activate();

            var ease = new CubicEase { EasingMode = EasingMode.EaseOut };
            var fade = new DoubleAnimation(0, targetAlpha, TimeSpan.FromMilliseconds(145)) { EasingFunction = ease };
            var slide = new DoubleAnimation(12, 0, TimeSpan.FromMilliseconds(155)) { EasingFunction = ease };
            BeginAnimation(OpacityProperty, fade);
            RootTranslate.BeginAnimation(TranslateTransform.YProperty, slide);
        }
        else
        {
            BeginAnimation(OpacityProperty, null);
            RootTranslate.BeginAnimation(TranslateTransform.YProperty, null);
            Opacity = targetAlpha;
            RootTranslate.Y = 0;
            Show();
            Activate();
        }

        _sessionTimer.Start();
        _meterTimer.Start();
        UpdateWindowWatcherState();
    }

    private void UpdateWindowWatcherState()
    {
        if (_isVisible && _settings.Settings.ShowAllOpenApps && !_settings.Settings.OnlyActiveApps)
        {
            _windowWatcher.Start();
        }
        else
        {
            _windowWatcher.Stop();
        }
    }

    public void HideFlyout()
    {
        if (!_isVisible) return;
        _isVisible = false;
        CancelRecordHotkey();
        CloseOutputDevicesPanel();
        CloseConfirmOverlay();
        StopMicTest();
        _sessionTimer.Stop();
        _meterTimer.Stop();
        UpdateWindowWatcherState();

        if (_settings.Settings.Animations)
        {
            var ease = new CubicEase { EasingMode = EasingMode.EaseIn };
            var fade = new DoubleAnimation(Opacity, 0, TimeSpan.FromMilliseconds(100)) { EasingFunction = ease };
            var slide = new DoubleAnimation(0, 8, TimeSpan.FromMilliseconds(100)) { EasingFunction = ease };
            fade.Completed += (_, _) =>
            {
                if (!_isVisible) Hide();
            };
            BeginAnimation(OpacityProperty, fade);
            RootTranslate.BeginAnimation(TranslateTransform.YProperty, slide);
        }
        else
        {
            BeginAnimation(OpacityProperty, null);
            RootTranslate.BeginAnimation(TranslateTransform.YProperty, null);
            Hide();
        }
    }

    private void OnWindowDeactivated()
    {
        if (_pinned || _recordingHotkeyId != 0 || _confirmOpen || !_isVisible || IsAnyAutoAudioDropDownOpen()) return;
        Dispatcher.BeginInvoke(DispatcherPriority.Background, async () =>
        {
            await Task.Delay(120);
            if (!_pinned && _recordingHotkeyId == 0 && !_confirmOpen && _isVisible && !IsAnyAutoAudioDropDownOpen() && !WindowsThemeService.IsOurProcessForeground())
            {
                HideFlyout();
            }
        });
    }

    // ------------------------------------------------------------------
    // Ponte opcional Zefir <-> Mixers
    // ------------------------------------------------------------------
    private async Task HandleZefirBridgeStateAsync(ZefirBridgeService.BridgeState state)
    {
        if (!_settings.Settings.SyncWithZefir)
        {
            if (_zefirDuckedOriginalVolumes.Count > 0) RestoreZefirDuckedVolumes();
            return;
        }

        if (state.GameModeActive)
        {
            _zefirGameModeActive = true;
            _zefirSenderPid = state.SenderPid;
            _zefirDuckTargetVol = Math.Clamp(state.DuckBackgroundPercent / 100f, 0f, 1f);
            _zefirActiveGameId = (state.ActiveGameProcess ?? "").ToLowerInvariant();

            var procSnap = await Task.Run(OpenAppsService.CaptureProcessSnapshot);
            var sessions = _audio.RefreshAppSessions(procSnap);
            foreach (var s in sessions)
            {
                if (s.IsSystemSounds || s.Muted) continue;
                if (!string.IsNullOrEmpty(_zefirActiveGameId) && s.AppId.Equals(_zefirActiveGameId, StringComparison.OrdinalIgnoreCase)) continue;
                if (CallApps.Contains(s.AppId)) continue;
                if (!MediaApps.Contains(s.AppId)) continue;

                if (!_zefirDuckedOriginalVolumes.ContainsKey(s.AppId) && s.Volume > _zefirDuckTargetVol + 0.02f)
                {
                    _zefirDuckedOriginalVolumes[s.AppId] = s.Volume;
                    _audio.SetAppVolume(s.AppId, _zefirDuckTargetVol);
                }
            }
            if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: false);
        }
        else
        {
            RestoreZefirDuckedVolumes();
        }
    }

    private void RestoreZefirDuckedVolumes()
    {
        _zefirGameModeActive = false;
        _zefirSenderPid = 0;
        _zefirActiveGameId = "";
        if (_zefirDuckedOriginalVolumes.Count == 0) return;

        foreach (var (appId, origVol) in _zefirDuckedOriginalVolumes)
        {
            _audio.SetAppVolume(appId, origVol);
        }
        _zefirDuckedOriginalVolumes.Clear();
        if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: false);
    }

    private void QuitBtn_Click(object sender, RoutedEventArgs e) => QuitApplication();

    private void QuitApplication()
    {
        SystemEvents.DisplaySettingsChanged -= OnSystemDisplayChanged;
        SystemEvents.UserPreferenceChanged -= OnSystemUserPreferenceChanged;
        _audio.SessionsChanged -= OnAudioSessionsChanged;
        _audio.DevicesChanged -= OnAudioDevicesChanged;
        _audio.CaptureActivityChanged -= OnCaptureActivityChanged;
        _windowWatcher.Dispose();
        _realtimeRefreshTimer.Stop();
        _captureAutoAudioTimer.Stop();
        _settingsSaveTimer.Stop();
        _bgMonitorTimer.Stop();
        _sessionTimer.Stop();
        _meterTimer.Stop();
        if (_autoAudioSwitchedReason != null &&
            (_autoAudioRestorable || !_settings.Settings.AutoAudioOnlyRestoreIfSwitched) &&
            !string.IsNullOrWhiteSpace(_settings.Settings.DesktopAudioDeviceId))
        {
            ApplyProfileAndVolume(_settings.Settings, toHeadset: false, saveSettings: false);
        }
        RestoreDuckedVolumes();
        RestoreZefirDuckedVolumes();
        _zefirBridge.Dispose();
        _hotkey.Dispose();
        _tray.Dispose();
        _audio.Dispose();
        try { _osd.Close(); } catch { }
        Application.Current.Shutdown();
    }
}
