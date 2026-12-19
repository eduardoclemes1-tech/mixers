using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using Mixers.Controls;
using Mixers.Services;

namespace Mixers;

public partial class MainWindow
{
    private const string VoiceCallTriggerKey = "__voice_call__";
    private static readonly SolidColorBrush InactiveDotBrush = CreateFrozenBrush(Color.FromRgb(110, 110, 122));

    private bool _suppressAutoAudioComboEvents;
    private string? _autoAudioSwitchedReason;
    private bool _autoAudioRestorable;
    private string? _manualAudioOverrideReason;
    private DateTime? _voiceCallEndedUtc;
    private bool _forceVoiceCallCheck = true;
    private DateTime _lastVoiceCallPollUtc = DateTime.MinValue;
    private bool _lastVoiceCallDetected;
    private string? _lastVoiceCallAppLabel;

    // ------------------------------------------------------------------
    // Troca Automática de Áudio (Headset <-> Caixa + Mic opcional)
    // ------------------------------------------------------------------
    private void InitializeAutoAudioUi()
    {
        var s = _settings.Settings;
        AutoAudioGameCheck.IsChecked = s.AutoAudioSwitchOnGame;
        AutoAudioCallCheck.IsChecked = s.AutoAudioSwitchOnVoiceCall;
        AutoAudioOnlyRestoreCheck.IsChecked = s.AutoAudioOnlyRestoreIfSwitched;
        AutoAudioRememberVolCheck.IsChecked = s.AutoAudioRememberProfileVolume;

        if (!string.IsNullOrWhiteSpace(s.GameMicDeviceId) || !string.IsNullOrWhiteSpace(s.DesktopMicDeviceId))
        {
            MicSwitchRow.Visibility = Visibility.Visible;
            ToggleMicSwitchRowBtn.Content = "Ocultar mic";
        }

        RefreshAutoAudioDevicesUi();
        RenderWatchedGamesChips();
        RenderWatchedCallsChips();
        UpdateAutoAudioOptionsUi();
        UpdateBackgroundMonitorInterval();
        UpdateVoiceCallStatusUi();

        if (s.AutoAudioSwitchOnGame || s.AutoAudioSwitchOnVoiceCall)
        {
            AudioAccordionBody.Visibility = Visibility.Visible;
            AudioAccordionChevron.Text = "\uE70E";
        }
    }

    private void OnCaptureActivityChanged()
    {
        if (!_settings.Settings.AutoAudioSwitchOnVoiceCall &&
            !_settings.Settings.AutoDuckOnCall &&
            _autoAudioSwitchedReason != VoiceCallTriggerKey)
        {
            return;
        }

        Dispatcher.BeginInvoke(() =>
        {
            if (Dispatcher.HasShutdownStarted || Dispatcher.HasShutdownFinished) return;
            _forceVoiceCallCheck = true;
            _captureAutoAudioTimer.Stop();
            _captureAutoAudioTimer.Start();
        });
    }

    private void UpdateBackgroundMonitorInterval()
    {
        bool autoActive = _settings.Settings.AutoAudioSwitchOnGame || _settings.Settings.AutoAudioSwitchOnVoiceCall;
        int ms = autoActive ? AutoAudioSwitchService.GetResponseIntervalMs(_settings.Settings.AutoAudioResponseMode) : 5000;
        _bgMonitorTimer.Interval = TimeSpan.FromMilliseconds(ms);
    }

    private void UpdateAutoAudioOptionsUi()
    {
        var s = _settings.Settings;
        AutoAudioSpeedBtn.Content = (s.AutoAudioResponseMode ?? "fast").ToLowerInvariant() switch
        {
            "balanced" => "⚖️ Normal (1,5s)",
            "eco" => "🌿 Leve (2,5s)",
            _ => "⚡ Rápido (0,5s)"
        };

        AutoAudioGraceBtn.Content = s.AutoAudioCallGraceSeconds == 0
            ? "0s (na hora)"
            : $"{s.AutoAudioCallGraceSeconds}s";

        if (s.AutoAudioRememberProfileVolume)
        {
            string foneTxt = s.GameProfileMasterVolume >= 0f ? $"{Math.Round(s.GameProfileMasterVolume * 100):0}%" : "--";
            string caixaTxt = s.DesktopProfileMasterVolume >= 0f ? $"{Math.Round(s.DesktopProfileMasterVolume * 100):0}%" : "--";
            ProfileVolumesHintText.Text = $"Salvo: Fone {foneTxt} · Caixa {caixaTxt}";
            ProfileVolumesHintText.Visibility = Visibility.Visible;
        }
        else
        {
            ProfileVolumesHintText.Visibility = Visibility.Collapsed;
        }

        string cycleLbl = _hotkey.GetHotkeyLabel(HotkeyService.CycleOutputHotkeyId);
        AutoAudioShortcutBtn.Content = string.IsNullOrEmpty(cycleLbl)
            ? "Atalho Fone ↔ Caixa: definir"
            : $"Atalho Fone ↔ Caixa: {cycleLbl}";
    }

    private (bool Ok, string Message, string? AppliedName) ApplyProfileAndVolume(
        UserSettings s,
        bool toHeadset,
        bool saveSettings = true)
    {
        string outgoingId = toHeadset ? s.DesktopAudioDeviceId : s.GameAudioDeviceId;
        string outgoingName = toHeadset ? s.DesktopAudioDeviceName : s.GameAudioDeviceName;
        string targetId = toHeadset ? s.GameAudioDeviceId : s.DesktopAudioDeviceId;
        string targetName = toHeadset ? s.GameAudioDeviceName : s.DesktopAudioDeviceName;

        bool leavingOutgoing = false;
        bool alreadyOnTarget = false;
        if (s.AutoAudioRememberProfileVolume)
        {
            leavingOutgoing = AutoAudioSwitchService.IsDeviceCurrentlyDefault(outgoingId, outgoingName, isCapture: false);
            alreadyOnTarget = AutoAudioSwitchService.IsDeviceCurrentlyDefault(targetId, targetName, isCapture: false);

            if (leavingOutgoing && !alreadyOnTarget)
            {
                float? outVol = AutoAudioSwitchService.GetDeviceMasterVolume(outgoingId, outgoingName);
                if (outVol.HasValue)
                {
                    if (toHeadset) s.DesktopProfileMasterVolume = outVol.Value;
                    else s.GameProfileMasterVolume = outVol.Value;
                    if (saveSettings) _settings.SaveSettings();
                }
            }
        }

        var res = AutoAudioSwitchService.ApplyAudioProfile(s, toHeadset);
        if (res.Ok && s.AutoAudioRememberProfileVolume && (leavingOutgoing || !alreadyOnTarget))
        {
            float targetVol = toHeadset ? s.GameProfileMasterVolume : s.DesktopProfileMasterVolume;
            if (targetVol >= 0f)
            {
                AutoAudioSwitchService.SetDeviceMasterVolume(targetId, targetName, targetVol);
            }
        }

        return res;
    }

    private bool HandleManualHeaderDeviceSwitch(string targetId, string targetName)
    {
        var s = _settings.Settings;
        bool saveVols = s.AutoAudioRememberProfileVolume;
        bool isChangingDevice = false;

        if (saveVols)
        {
            var currentDef = AutoAudioSwitchService.GetDefaultPlaybackDevice();
            isChangingDevice = currentDef == null || !currentDef.DeviceId.Equals(targetId, StringComparison.OrdinalIgnoreCase);

            if (isChangingDevice && currentDef != null)
            {
                bool curIsGame = IsMatchingConfiguredDevice(currentDef.DeviceId, currentDef.Name, s.GameAudioDeviceId, s.GameAudioDeviceName);
                bool curIsDesk = IsMatchingConfiguredDevice(currentDef.DeviceId, currentDef.Name, s.DesktopAudioDeviceId, s.DesktopAudioDeviceName);
                if (curIsGame || curIsDesk)
                {
                    float? curVol = AutoAudioSwitchService.GetDeviceMasterVolume(currentDef.DeviceId, currentDef.Name);
                    if (curVol.HasValue)
                    {
                        if (curIsGame) s.GameProfileMasterVolume = curVol.Value;
                        else s.DesktopProfileMasterVolume = curVol.Value;
                        _settings.SaveSettings();
                    }
                }
            }
        }

        if (!_audio.SetDefaultOutputDevice(targetId))
            return false;

        if (saveVols && isChangingDevice)
        {
            bool dstIsGame = IsMatchingConfiguredDevice(targetId, targetName, s.GameAudioDeviceId, s.GameAudioDeviceName);
            bool dstIsDesk = IsMatchingConfiguredDevice(targetId, targetName, s.DesktopAudioDeviceId, s.DesktopAudioDeviceName);
            if (dstIsGame && s.GameProfileMasterVolume >= 0f)
            {
                AutoAudioSwitchService.SetDeviceMasterVolume(targetId, targetName, s.GameProfileMasterVolume);
            }
            else if (dstIsDesk && s.DesktopProfileMasterVolume >= 0f)
            {
                AutoAudioSwitchService.SetDeviceMasterVolume(targetId, targetName, s.DesktopProfileMasterVolume);
            }
            UpdateAutoAudioOptionsUi();
        }

        RecordManualOutputSwitch(targetId, targetName);
        return true;
    }

    private static bool IsMatchingConfiguredDevice(string id, string name, string? savedId, string? savedName)
    {
        if (!string.IsNullOrWhiteSpace(savedId) && id.Equals(savedId, StringComparison.OrdinalIgnoreCase))
            return true;
        if (!string.IsNullOrWhiteSpace(savedName) && name.Equals(savedName, StringComparison.OrdinalIgnoreCase))
            return true;
        return false;
    }

    private bool IsAnyAutoAudioDropDownOpen()
    {
        return GameAudioDeviceCombo.IsDropDownOpen ||
               DesktopAudioDeviceCombo.IsDropDownOpen ||
               GameMicDeviceCombo.IsDropDownOpen ||
               DesktopMicDeviceCombo.IsDropDownOpen;
    }

    private void AudioAccordionBtn_Click(object sender, RoutedEventArgs e)
    {
        bool show = AudioAccordionBody.Visibility != Visibility.Visible;
        AudioAccordionBody.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        AudioAccordionChevron.Text = show ? "\uE70E" : "\uE70D";
        if (show)
        {
            RefreshAutoAudioDevicesUi();
        }
    }

    private void RefreshAutoAudioDevicesUi()
    {
        _suppressAutoAudioComboEvents = true;
        try
        {
            var s = _settings.Settings;
            var playback = AutoAudioSwitchService.GetPlaybackDevices();
            var capture = AutoAudioSwitchService.GetCaptureDevices();

            var defOut = playback.FirstOrDefault(d => d.IsDefault) ?? playback.FirstOrDefault();
            CurrentAudioDeviceText.Text = defOut != null
                ? $"Saída atual: {defOut.Name}"
                : "Saída atual: nenhuma detectada";

            // Auto-preenche padrões inteligentes na primeira configuração
            bool autoFilled = false;
            if (string.IsNullOrWhiteSpace(s.DesktopAudioDeviceId) && defOut != null)
            {
                s.DesktopAudioDeviceId = defOut.DeviceId;
                s.DesktopAudioDeviceName = defOut.Name;
                autoFilled = true;
            }
            if (string.IsNullOrWhiteSpace(s.GameAudioDeviceId) && playback.Count > 0)
            {
                var other = playback.FirstOrDefault(d => !d.DeviceId.Equals(s.DesktopAudioDeviceId, StringComparison.OrdinalIgnoreCase)) ?? defOut;
                if (other != null)
                {
                    s.GameAudioDeviceId = other.DeviceId;
                    s.GameAudioDeviceName = other.Name;
                    autoFilled = true;
                }
            }
            if (autoFilled) _settings.SaveSettings();

            var gameOutList = AutoAudioSwitchService.BuildComboList(
                playback, s.GameAudioDeviceId, s.GameAudioDeviceName, isCapture: false, includeNone: false);
            var deskOutList = AutoAudioSwitchService.BuildComboList(
                playback, s.DesktopAudioDeviceId, s.DesktopAudioDeviceName, isCapture: false, includeNone: false);

            GameAudioDeviceCombo.ItemsSource = gameOutList;
            DesktopAudioDeviceCombo.ItemsSource = deskOutList;
            if (!string.IsNullOrWhiteSpace(s.GameAudioDeviceId)) GameAudioDeviceCombo.SelectedValue = s.GameAudioDeviceId;
            if (!string.IsNullOrWhiteSpace(s.DesktopAudioDeviceId)) DesktopAudioDeviceCombo.SelectedValue = s.DesktopAudioDeviceId;

            var gameMicList = AutoAudioSwitchService.BuildComboList(
                capture, s.GameMicDeviceId, s.GameMicDeviceName, isCapture: true, includeNone: true);
            var deskMicList = AutoAudioSwitchService.BuildComboList(
                capture, s.DesktopMicDeviceId, s.DesktopMicDeviceName, isCapture: true, includeNone: true);

            GameMicDeviceCombo.ItemsSource = gameMicList;
            DesktopMicDeviceCombo.ItemsSource = deskMicList;
            GameMicDeviceCombo.SelectedValue = s.GameMicDeviceId ?? "";
            DesktopMicDeviceCombo.SelectedValue = s.DesktopMicDeviceId ?? "";

            AudioSwitchHintText.Visibility = playback.Count <= 1 ? Visibility.Visible : Visibility.Collapsed;
            UpdateBluetoothMicWarningUi();
            UpdateAutoAudioSummaryUi();
        }
        finally
        {
            _suppressAutoAudioComboEvents = false;
        }
    }

    private void UpdateAutoAudioSummaryUi()
    {
        var s = _settings.Settings;
        bool onGames = s.AutoAudioSwitchOnGame;
        bool onCalls = s.AutoAudioSwitchOnVoiceCall;
        bool active = onGames || onCalls;

        AudioAccordionDot.Fill = active ? EmeraldBrush : InactiveDotBrush;
        ZefirCoexistHintText.Visibility = active ? Visibility.Visible : Visibility.Collapsed;

        if (_lastVoiceCallDetected && onCalls)
        {
            string appLabel = string.IsNullOrWhiteSpace(_lastVoiceCallAppLabel) ? "Call" : _lastVoiceCallAppLabel;
            AudioAccordionStatusText.Text = $"Em call ({appLabel}) · Fone ativo";
            AudioAccordionStatusText.Foreground = EmeraldBrush;
        }
        else if (!string.IsNullOrEmpty(_autoAudioSwitchedReason) && _autoAudioSwitchedReason != VoiceCallTriggerKey && onGames)
        {
            string gameLabel = AutoAudioSwitchService.GetFriendlyGameName(_autoAudioSwitchedReason);
            AudioAccordionStatusText.Text = $"Em jogo ({gameLabel}) · Fone ativo";
            AudioAccordionStatusText.Foreground = EmeraldBrush;
        }
        else if (onGames && onCalls)
        {
            AudioAccordionStatusText.Text = "Ativo · Jogos + Calls";
            AudioAccordionStatusText.Foreground = SecondaryTextBrush;
        }
        else if (onGames)
        {
            AudioAccordionStatusText.Text = $"Ativo · Jogos ({s.WatchedGameProcesses.Count})";
            AudioAccordionStatusText.Foreground = SecondaryTextBrush;
        }
        else if (onCalls)
        {
            AudioAccordionStatusText.Text = "Ativo · Calls (Discord/TS)";
            AudioAccordionStatusText.Foreground = SecondaryTextBrush;
        }
        else
        {
            AudioAccordionStatusText.Text = "Inativo · toque para configurar";
            AudioAccordionStatusText.Foreground = MutedTextBrush;
        }
    }

    private void UpdateVoiceCallStatusUi()
    {
        if (!_settings.Settings.AutoAudioSwitchOnVoiceCall)
        {
            VoiceCallAudioStatusText.Visibility = Visibility.Collapsed;
            UpdateAutoAudioSummaryUi();
            return;
        }

        VoiceCallAudioStatusText.Visibility = Visibility.Visible;
        if (_lastVoiceCallDetected)
        {
            string appLabel = string.IsNullOrWhiteSpace(_lastVoiceCallAppLabel) ? "Discord" : _lastVoiceCallAppLabel;
            VoiceCallAudioStatusText.Text = $"Call no {appLabel} detectada — fone ativo";
            VoiceCallAudioStatusText.Foreground = EmeraldBrush;
        }
        else
        {
            VoiceCallAudioStatusText.Text = "No Discord/TeamSpeak, deixe Saída/Entrada em 'Padrão'.";
            VoiceCallAudioStatusText.Foreground = MutedTextBrush;
        }

        UpdateAutoAudioSummaryUi();
    }

    private void UpdateBluetoothMicWarningUi()
    {
        var s = _settings.Settings;
        bool hasBtMic =
            (!string.IsNullOrWhiteSpace(s.GameMicDeviceId) && AutoAudioSwitchService.IsLikelyBluetoothHandsFree(s.GameMicDeviceName)) ||
            (!string.IsNullOrWhiteSpace(s.DesktopMicDeviceId) && AutoAudioSwitchService.IsLikelyBluetoothHandsFree(s.DesktopMicDeviceName));
        BluetoothMicWarningText.Visibility = hasBtMic ? Visibility.Visible : Visibility.Collapsed;
    }

    private void RefreshAudioDevicesBtn_Click(object sender, RoutedEventArgs e)
    {
        RefreshAutoAudioDevicesUi();
        _osd.ShowMessage("\uE72C", "Dispositivos de áudio atualizados", groupKey: "output");
    }

    private void QuickAudioToggleBtn_Click(object sender, RoutedEventArgs e)
        => ToggleConfiguredOrCycleOutputDevice(allowCycleFallback: false);

    private void ToggleMicSwitchRowBtn_Click(object sender, RoutedEventArgs e)
    {
        bool show = MicSwitchRow.Visibility != Visibility.Visible;
        MicSwitchRow.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        ToggleMicSwitchRowBtn.Content = show ? "Ocultar mic" : "Microfone";
    }

    private void ToggleWatchedGamesBtn_Click(object sender, RoutedEventArgs e)
    {
        bool show = WatchedGamesRow.Visibility != Visibility.Visible;
        WatchedGamesRow.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        if (show)
        {
            WatchedCallsRow.Visibility = Visibility.Collapsed;
            RenderWatchedGamesChips();
        }
    }

    private void ToggleWatchedCallsBtn_Click(object sender, RoutedEventArgs e)
    {
        bool show = WatchedCallsRow.Visibility != Visibility.Visible;
        WatchedCallsRow.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
        if (show)
        {
            WatchedGamesRow.Visibility = Visibility.Collapsed;
            RenderWatchedCallsChips();
        }
    }

    private void AutoAudioSpeedBtn_Click(object sender, RoutedEventArgs e)
    {
        var s = _settings.Settings;
        s.AutoAudioResponseMode = (s.AutoAudioResponseMode ?? "fast").ToLowerInvariant() switch
        {
            "fast" => "balanced",
            "balanced" => "eco",
            _ => "fast"
        };
        _settings.SaveSettings();
        UpdateBackgroundMonitorInterval();
        UpdateAutoAudioOptionsUi();
        string desc = s.AutoAudioResponseMode switch
        {
            "balanced" => "Normal (1,5s)",
            "eco" => "Leve (2,5s)",
            _ => "Rápido (0,5s + eventos)"
        };
        _osd.ShowNotification("\uE7F6", "Velocidade da troca automática", desc, OsdTone.Audio, groupKey: "output");
    }

    private void AutoAudioGraceBtn_Click(object sender, RoutedEventArgs e)
    {
        var s = _settings.Settings;
        s.AutoAudioCallGraceSeconds = s.AutoAudioCallGraceSeconds switch
        {
            0 => 1,
            1 => 2,
            2 => 5,
            _ => 0
        };
        _voiceCallEndedUtc = null;
        _settings.SaveSettings();
        UpdateAutoAudioOptionsUi();
        string desc = s.AutoAudioCallGraceSeconds == 0
            ? "Volta na hora ao sair da call"
            : $"Aguarda {s.AutoAudioCallGraceSeconds}s antes de voltar";
        _osd.ShowNotification("\uE7F6", "Retorno após call", desc, OsdTone.Audio, groupKey: "output");
    }

    private void AutoAudioRememberVolCheck_Click(object sender, RoutedEventArgs e)
    {
        var s = _settings.Settings;
        bool on = AutoAudioRememberVolCheck.IsChecked == true;
        s.AutoAudioRememberProfileVolume = on;
        if (on)
        {
            // Captura imediatamente o volume atual do dispositivo ativo como ponto de partida
            var def = AutoAudioSwitchService.GetDefaultPlaybackDevice();
            if (def != null)
            {
                bool onHeadset = !string.IsNullOrWhiteSpace(s.GameAudioDeviceId) &&
                    def.DeviceId.Equals(s.GameAudioDeviceId, StringComparison.OrdinalIgnoreCase);
                float? curVol = AutoAudioSwitchService.GetDeviceMasterVolume(def.DeviceId, def.Name);
                if (curVol.HasValue)
                {
                    if (onHeadset && s.GameProfileMasterVolume < 0f) s.GameProfileMasterVolume = curVol.Value;
                    else if (!onHeadset && s.DesktopProfileMasterVolume < 0f) s.DesktopProfileMasterVolume = curVol.Value;
                }
            }
        }
        _settings.SaveSettings();
        UpdateAutoAudioOptionsUi();
    }

    private void AutoAudioShortcutBtn_Click(object sender, RoutedEventArgs e)
    {
        CycleOutputHotkeyBtn_Click(sender, e);
        CycleOutputHotkeyBtn.BringIntoView();
    }

    private static HashSet<string> BuildRunningProcessNamesSet(Dictionary<uint, ProcessSnapEntry> procSnap)
    {
        var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var entry in procSnap.Values)
        {
            if (!string.IsNullOrWhiteSpace(entry.ExeName))
                set.Add(entry.ExeName);
        }
        return set;
    }

    private string? GetActiveAutoAudioTrigger(Dictionary<uint, ProcessSnapEntry> procSnap, out string? voiceAppLabel)
    {
        voiceAppLabel = null;
        var s = _settings.Settings;
        var runningProcs = BuildRunningProcessNamesSet(procSnap);

        if (s.AutoAudioSwitchOnGame)
        {
            string? zefirGame = (s.SyncWithZefir && _zefirGameModeActive) ? _zefirActiveGameId : null;
            string? activeGame = AutoAudioSwitchService.FindRunningWatchedGame(
                runningProcs, s.WatchedGameProcesses, zefirGame);
            if (!string.IsNullOrEmpty(activeGame))
                return activeGame;
        }

        if (s.AutoAudioSwitchOnVoiceCall &&
            AutoAudioSwitchService.IsVoiceCallActive(procSnap, runningProcs, out voiceAppLabel, s.WatchedVoiceCallProcesses))
        {
            return VoiceCallTriggerKey;
        }

        return null;
    }

    private async void AutoAudioGameCheck_Click(object sender, RoutedEventArgs e)
    {
        var s = _settings.Settings;
        s.AutoAudioSwitchOnGame = AutoAudioGameCheck.IsChecked == true;
        _manualAudioOverrideReason = null;
        _voiceCallEndedUtc = null;

        if (!s.AutoAudioSwitchOnGame &&
            _autoAudioSwitchedReason != null &&
            _autoAudioSwitchedReason != VoiceCallTriggerKey)
        {
            _autoAudioSwitchedReason = null;
            _autoAudioRestorable = false;
        }

        _settings.SaveSettings();
        UpdateBackgroundMonitorInterval();
        UpdateAutoAudioSummaryUi();

        if (s.AutoAudioSwitchOnGame && !string.IsNullOrWhiteSpace(s.GameAudioDeviceId))
        {
            var procSnap = await Task.Run(OpenAppsService.CaptureProcessSnapshot);
            var runningProcs = BuildRunningProcessNamesSet(procSnap);
            string? zefirGame = (s.SyncWithZefir && _zefirGameModeActive) ? _zefirActiveGameId : null;
            string? audioGame = AutoAudioSwitchService.FindRunningWatchedGame(runningProcs, s.WatchedGameProcesses, zefirGame);

            if (!string.IsNullOrEmpty(audioGame))
            {
                bool alreadyOnHeadset = await Task.Run(() =>
                    AutoAudioSwitchService.IsDeviceCurrentlyDefault(s.GameAudioDeviceId, s.GameAudioDeviceName, isCapture: false));
                var (ok, msg, appliedName) = await Task.Run(() => ApplyProfileAndVolume(s, toHeadset: true));
                if (ok)
                {
                    _audio.MarkEndpointsDirty();
                    _autoAudioSwitchedReason = audioGame;
                    _autoAudioRestorable = !alreadyOnHeadset || !s.AutoAudioOnlyRestoreIfSwitched;
                    UpdateAutoAudioOptionsUi();
                    RefreshAutoAudioDevicesUi();
                    if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: true);
                    _osd.ShowNotification(
                        "\uE7F6",
                        "Troca automática (Jogos) ATIVADA",
                        $"Fone ativo agora: {appliedName}",
                        OsdTone.Audio,
                        groupKey: "output");
                    return;
                }

                _osd.ShowNotification("\uE7BA", "Falha ao trocar áudio", msg, OsdTone.Warning, groupKey: "output");
                return;
            }

            _osd.ShowNotification(
                "\uE7F6",
                "Troca automática (Jogos) ATIVADA",
                $"Mudará para {s.GameAudioDeviceName} ao abrir jogos",
                OsdTone.Audio,
                groupKey: "output");
        }
        else
        {
            _osd.ShowNotification(
                "\uE767",
                "Troca automática (Jogos) DESATIVADA",
                "Jogos não trocarão mais a saída de áudio",
                OsdTone.Warning,
                groupKey: "output");
        }
    }

    private async void AutoAudioCallCheck_Click(object sender, RoutedEventArgs e)
    {
        var s = _settings.Settings;
        s.AutoAudioSwitchOnVoiceCall = AutoAudioCallCheck.IsChecked == true;
        _manualAudioOverrideReason = null;
        _voiceCallEndedUtc = null;
        _forceVoiceCallCheck = true;

        if (!s.AutoAudioSwitchOnVoiceCall)
        {
            _lastVoiceCallDetected = false;
            _lastVoiceCallAppLabel = null;
            if (_autoAudioSwitchedReason == VoiceCallTriggerKey)
            {
                _autoAudioSwitchedReason = null;
                _autoAudioRestorable = false;
            }
            _settings.SaveSettings();
            UpdateBackgroundMonitorInterval();
            UpdateVoiceCallStatusUi();
            _osd.ShowNotification(
                "\uE767",
                "Troca automática em Calls DESATIVADA",
                "Discord / Vesktop / TeamSpeak não trocarão o áudio",
                OsdTone.Warning,
                groupKey: "output");
            return;
        }

        _settings.SaveSettings();
        UpdateBackgroundMonitorInterval();

        var procSnap = await Task.Run(OpenAppsService.CaptureProcessSnapshot);
        var runningProcs = BuildRunningProcessNamesSet(procSnap);
        var callCheck = await Task.Run(() =>
        {
            bool active = AutoAudioSwitchService.IsVoiceCallActive(procSnap, runningProcs, out string? label, s.WatchedVoiceCallProcesses);
            return (active, label);
        });

        _lastVoiceCallDetected = callCheck.active;
        _lastVoiceCallAppLabel = callCheck.label;
        UpdateVoiceCallStatusUi();

        if (_lastVoiceCallDetected && !string.IsNullOrWhiteSpace(s.GameAudioDeviceId))
        {
            bool alreadyOnHeadset = await Task.Run(() =>
                AutoAudioSwitchService.IsDeviceCurrentlyDefault(s.GameAudioDeviceId, s.GameAudioDeviceName, isCapture: false));
            var (ok, msg, appliedName) = await Task.Run(() => ApplyProfileAndVolume(s, toHeadset: true));
            if (ok)
            {
                _audio.MarkEndpointsDirty();
                _autoAudioSwitchedReason = VoiceCallTriggerKey;
                _autoAudioRestorable = !alreadyOnHeadset || !s.AutoAudioOnlyRestoreIfSwitched;
                string voiceLabel = string.IsNullOrWhiteSpace(callCheck.label) ? "Discord" : callCheck.label;
                UpdateAutoAudioOptionsUi();
                RefreshAutoAudioDevicesUi();
                if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: true);
                _osd.ShowNotification(
                    "\uE7F6",
                    $"Call no {voiceLabel} — Fone ativado",
                    $"Saída: {appliedName}",
                    OsdTone.Audio,
                    groupKey: "output");
                return;
            }

            _osd.ShowNotification("\uE7BA", "Falha ao trocar áudio", msg, OsdTone.Warning, groupKey: "output");
            return;
        }

        _osd.ShowNotification(
            "\uE7F6",
            "Troca automática em Calls ATIVADA",
            "Monitorando Discord / Vesktop / TeamSpeak",
            OsdTone.Audio,
            groupKey: "output");
    }

    private void AutoAudioOnlyRestoreCheck_Click(object sender, RoutedEventArgs e)
    {
        bool on = AutoAudioOnlyRestoreCheck.IsChecked == true;
        _settings.Settings.AutoAudioOnlyRestoreIfSwitched = on;
        _settings.SaveSettings();
        _osd.ShowNotification(
            "\uE7F6",
            on ? "Restauração inteligente ATIVADA" : "Restauração automática sempre ativa",
            on ? "Só volta para a caixa se o Mixers tiver trocado" : "Sempre volta para a caixa ao fechar jogo/call",
            on ? OsdTone.Audio : OsdTone.Warning,
            groupKey: "output");
    }

    private void AutoAudioDeviceCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_suppressAutoAudioComboEvents) return;
        var s = _settings.Settings;

        if (GameAudioDeviceCombo.SelectedItem is AudioEndpointOption gOut)
        {
            s.GameAudioDeviceId = gOut.DeviceId;
            s.GameAudioDeviceName = gOut.Name;
        }
        if (DesktopAudioDeviceCombo.SelectedItem is AudioEndpointOption dOut)
        {
            s.DesktopAudioDeviceId = dOut.DeviceId;
            s.DesktopAudioDeviceName = dOut.Name;
        }
        if (GameMicDeviceCombo.SelectedItem is AudioEndpointOption gMic)
        {
            s.GameMicDeviceId = gMic.DeviceId;
            s.GameMicDeviceName = string.IsNullOrEmpty(gMic.DeviceId) ? "" : gMic.Name;
        }
        if (DesktopMicDeviceCombo.SelectedItem is AudioEndpointOption dMic)
        {
            s.DesktopMicDeviceId = dMic.DeviceId;
            s.DesktopMicDeviceName = string.IsNullOrEmpty(dMic.DeviceId) ? "" : dMic.Name;
        }

        _manualAudioOverrideReason = null;
        _settings.SaveSettings();
        UpdateBluetoothMicWarningUi();
    }

    private async Task EvaluateAutoAudioSwitchAsync(Dictionary<uint, ProcessSnapEntry> procSnap)
    {
        var s = _settings.Settings;
        bool wantGame = s.AutoAudioSwitchOnGame;
        bool wantCall = s.AutoAudioSwitchOnVoiceCall;
        var runningProcs = BuildRunningProcessNamesSet(procSnap);

        bool inVoiceCall = false;
        string? detectedVoiceApp = null;
        if (wantCall)
        {
            bool shouldPollCall = _forceVoiceCallCheck ||
                _voiceCallEndedUtc != null ||
                (DateTime.UtcNow - _lastVoiceCallPollUtc).TotalMilliseconds >= 1500;

            if (shouldPollCall)
            {
                var voiceResult = await Task.Run(() =>
                {
                    bool active = AutoAudioSwitchService.IsVoiceCallActive(procSnap, runningProcs, out string? label, s.WatchedVoiceCallProcesses);
                    return (active, label);
                });
                _forceVoiceCallCheck = false;
                _lastVoiceCallPollUtc = DateTime.UtcNow;
                inVoiceCall = voiceResult.active;
                detectedVoiceApp = voiceResult.label;
            }
            else
            {
                inVoiceCall = _lastVoiceCallDetected;
                detectedVoiceApp = _lastVoiceCallAppLabel;
            }
        }

        if (inVoiceCall != _lastVoiceCallDetected ||
            !string.Equals(detectedVoiceApp, _lastVoiceCallAppLabel, StringComparison.OrdinalIgnoreCase))
        {
            _lastVoiceCallDetected = inVoiceCall;
            _lastVoiceCallAppLabel = detectedVoiceApp;
            UpdateVoiceCallStatusUi();
        }

        if (!wantGame && !wantCall)
        {
            _autoAudioSwitchedReason = null;
            _autoAudioRestorable = false;
            _manualAudioOverrideReason = null;
            _voiceCallEndedUtc = null;
            return;
        }

        if (string.IsNullOrWhiteSpace(s.GameAudioDeviceId))
            return;

        string? zefirGame = (s.SyncWithZefir && _zefirGameModeActive) ? _zefirActiveGameId : null;
        string? activeGame = wantGame
            ? AutoAudioSwitchService.FindRunningWatchedGame(runningProcs, s.WatchedGameProcesses, zefirGame)
            : null;
        string? activeTrigger = !string.IsNullOrEmpty(activeGame)
            ? activeGame
            : (inVoiceCall ? VoiceCallTriggerKey : null);

        if (activeTrigger != null)
        {
            _voiceCallEndedUtc = null;
            if (_autoAudioSwitchedReason != null)
            {
                if (!string.Equals(_autoAudioSwitchedReason, activeTrigger, StringComparison.OrdinalIgnoreCase))
                {
                    _autoAudioSwitchedReason = activeTrigger;
                    UpdateAutoAudioSummaryUi();
                }
                return;
            }

            if (string.Equals(_manualAudioOverrideReason, activeTrigger, StringComparison.OrdinalIgnoreCase))
                return;

            bool alreadyOnHeadset = await Task.Run(() =>
                AutoAudioSwitchService.IsDeviceCurrentlyDefault(s.GameAudioDeviceId, s.GameAudioDeviceName, isCapture: false));

            if (alreadyOnHeadset)
            {
                // Usuário já estava usando o fone: evita estalo de áudio e respeita escolha ao encerrar
                _autoAudioSwitchedReason = activeTrigger;
                _autoAudioRestorable = !s.AutoAudioOnlyRestoreIfSwitched;
                UpdateAutoAudioSummaryUi();
            }
            else
            {
                var (aOk, _, appliedName) = await Task.Run(() => ApplyProfileAndVolume(s, toHeadset: true));
                if (aOk)
                {
                    _audio.MarkEndpointsDirty();
                    _autoAudioSwitchedReason = activeTrigger;
                    _autoAudioRestorable = true;
                    UpdateAutoAudioOptionsUi();
                    RefreshAutoAudioDevicesUi();
                    if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: true);

                    bool isCall = activeTrigger == VoiceCallTriggerKey;
                    string voiceLabel = string.IsNullOrWhiteSpace(_lastVoiceCallAppLabel) ? "Discord" : _lastVoiceCallAppLabel;
                    string title = isCall
                        ? $"Call no {voiceLabel} — Fone ativado"
                        : $"Fone ativado ({AutoAudioSwitchService.GetFriendlyGameName(activeTrigger)})";

                    _osd.ShowNotification(
                        "\uE7F6",
                        title,
                        $"Saída: {appliedName}",
                        OsdTone.Audio,
                        groupKey: "output",
                        suppressInExclusiveFullscreen: true);
                }
            }
        }
        else if (_autoAudioSwitchedReason != null)
        {
            // Tolerância real em segundos (configurável: 0s, 1s, 2s ou 5s) para evitar oscilação ao trocar de sala no Discord
            bool readyToRestore = true;
            if (_autoAudioSwitchedReason == VoiceCallTriggerKey && s.AutoAudioCallGraceSeconds > 0)
            {
                _voiceCallEndedUtc ??= DateTime.UtcNow;
                readyToRestore = (DateTime.UtcNow - _voiceCallEndedUtc.Value).TotalSeconds >= s.AutoAudioCallGraceSeconds;
            }
            if (!readyToRestore) return;

            string prevReason = _autoAudioSwitchedReason;
            bool shouldRestore = _autoAudioRestorable || !s.AutoAudioOnlyRestoreIfSwitched;
            _autoAudioSwitchedReason = null;
            _autoAudioRestorable = false;
            _manualAudioOverrideReason = null;
            _voiceCallEndedUtc = null;

            if (shouldRestore && !string.IsNullOrWhiteSpace(s.DesktopAudioDeviceId))
            {
                var (dOk, _, deskName) = await Task.Run(() => ApplyProfileAndVolume(s, toHeadset: false));
                if (dOk)
                {
                    _audio.MarkEndpointsDirty();
                    UpdateAutoAudioOptionsUi();
                    RefreshAutoAudioDevicesUi();
                    if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: true);

                    bool wasCall = prevReason == VoiceCallTriggerKey;
                    _osd.ShowNotification(
                        "\uE767",
                        wasCall ? "Call encerrada — Áudio restaurado" : "Jogo fechado — Áudio restaurado",
                        $"Saída: {deskName}",
                        OsdTone.Audio,
                        groupKey: "output",
                        suppressInExclusiveFullscreen: true);
                    return;
                }
            }

            UpdateAutoAudioSummaryUi();
        }
        else
        {
            _voiceCallEndedUtc = null;
            _manualAudioOverrideReason = null;
        }
    }

    private void RecordManualOutputSwitch(string targetDeviceId, string targetDeviceName)
    {
        var s = _settings.Settings;
        _voiceCallEndedUtc = null;

        if (!s.AutoAudioSwitchOnGame && !s.AutoAudioSwitchOnVoiceCall)
        {
            _manualAudioOverrideReason = null;
            _autoAudioSwitchedReason = null;
            _autoAudioRestorable = false;
            RefreshAutoAudioDevicesUi();
            return;
        }

        var procSnap = OpenAppsService.CaptureProcessSnapshot();
        string? activeTrigger = GetActiveAutoAudioTrigger(procSnap, out string? voiceLabel);
        if (voiceLabel != null)
        {
            _lastVoiceCallDetected = true;
            _lastVoiceCallAppLabel = voiceLabel;
        }

        if (!string.IsNullOrEmpty(activeTrigger))
        {
            bool switchedToHeadset = !string.IsNullOrWhiteSpace(s.GameAudioDeviceId) &&
                (targetDeviceId.Equals(s.GameAudioDeviceId, StringComparison.OrdinalIgnoreCase) ||
                 (!string.IsNullOrWhiteSpace(s.GameAudioDeviceName) &&
                  targetDeviceName.Equals(s.GameAudioDeviceName, StringComparison.OrdinalIgnoreCase)));

            _manualAudioOverrideReason = activeTrigger;
            _autoAudioSwitchedReason = switchedToHeadset ? activeTrigger : null;
            _autoAudioRestorable = switchedToHeadset;
        }
        else
        {
            _manualAudioOverrideReason = null;
            _autoAudioSwitchedReason = null;
            _autoAudioRestorable = false;
        }

        RefreshAutoAudioDevicesUi();
    }

    private void ToggleConfiguredOrCycleOutputDevice(bool allowCycleFallback = true)
    {
        var s = _settings.Settings;
        var playback = AutoAudioSwitchService.GetPlaybackDevices();
        if (playback.Count == 0)
        {
            _osd.ShowNotification(
                "\uE7BA",
                "Sem saída de áudio",
                "Nenhum dispositivo de áudio conectado",
                OsdTone.Warning,
                groupKey: "output",
                suppressInExclusiveFullscreen: true);
            return;
        }

        var currentDef = playback.FirstOrDefault(d => d.IsDefault);
        bool hasDistinctProfiles =
            !string.IsNullOrWhiteSpace(s.GameAudioDeviceId) &&
            !string.IsNullOrWhiteSpace(s.DesktopAudioDeviceId) &&
            !s.GameAudioDeviceId.Equals(s.DesktopAudioDeviceId, StringComparison.OrdinalIgnoreCase);

        if (hasDistinctProfiles)
        {
            bool currentlyOnGame = currentDef != null &&
                (currentDef.DeviceId.Equals(s.GameAudioDeviceId, StringComparison.OrdinalIgnoreCase) ||
                 (!string.IsNullOrWhiteSpace(s.GameAudioDeviceName) &&
                  currentDef.Name.Equals(s.GameAudioDeviceName, StringComparison.OrdinalIgnoreCase)));

            bool goingToGame = !currentlyOnGame;
            string targetId = goingToGame ? s.GameAudioDeviceId : s.DesktopAudioDeviceId;
            string targetName = goingToGame ? s.GameAudioDeviceName : s.DesktopAudioDeviceName;

            bool targetConnected = playback.Any(d =>
                d.DeviceId.Equals(targetId, StringComparison.OrdinalIgnoreCase) ||
                (!string.IsNullOrWhiteSpace(targetName) && d.Name.Equals(targetName, StringComparison.OrdinalIgnoreCase)));

            if (targetConnected || !allowCycleFallback)
            {
                var (ok, msg, appliedName) = ApplyProfileAndVolume(s, goingToGame);
                if (!ok)
                {
                    _osd.ShowNotification("\uE7BA", "Não foi possível alternar", msg, OsdTone.Warning, groupKey: "output", suppressInExclusiveFullscreen: true);
                    return;
                }

                _audio.MarkEndpointsDirty();
                UpdateAutoAudioOptionsUi();
                string finalName = appliedName ?? targetName;
                RecordManualOutputSwitch(targetId, finalName);
                _osd.ShowNotification(
                    goingToGame ? "\uE7F6" : "\uE767",
                    goingToGame ? "Áudio → Fone (Jogo/Call)" : "Áudio → Caixa / Padrão",
                    finalName,
                    OsdTone.Audio,
                    groupKey: "output",
                    suppressInExclusiveFullscreen: true);
                if (_isVisible) RefreshAudioState(forceRebuild: true);
                return;
            }
        }

        if (playback.Count < 2)
        {
            _osd.ShowNotification("\uE767", playback[0].Name, "Apenas 1 dispositivo conectado", OsdTone.Warning, groupKey: "output", suppressInExclusiveFullscreen: true);
            return;
        }

        int curIdx = currentDef != null ? playback.FindIndex(d => d.DeviceId == currentDef.DeviceId) : 0;
        var next = playback[(curIdx + 1) % playback.Count];
        if (_audio.SetDefaultOutputDevice(next.DeviceId))
        {
            RecordManualOutputSwitch(next.DeviceId, next.Name);
            _osd.ShowNotification("\uE7F6", "Saída de áudio alterada", next.Name, OsdTone.Audio, groupKey: "output", suppressInExclusiveFullscreen: true);
            if (_isVisible) RefreshAudioState(forceRebuild: true);
        }
    }

    // ------------------------------------------------------------------
    // Listas Editáveis (Jogos e Apps de Call)
    // ------------------------------------------------------------------
    private void RenderProcessChipsPanel(
        WrapPanel panel,
        IEnumerable<string> items,
        Func<string, string> friendlyNameResolver,
        Action<string> onRemove)
    {
        panel.Children.Clear();
        foreach (string proc in items)
        {
            string procCopy = proc;
            var chip = new Border
            {
                Background = CreateFrozenBrush(_theme.AccentSoft),
                BorderBrush = CreateFrozenBrush(_theme.AccentBorder),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(11),
                Padding = new Thickness(8, 2.5, 4, 2.5),
                Margin = new Thickness(0, 0, 5, 5)
            };

            var row = new StackPanel { Orientation = Orientation.Horizontal };
            string friendly = friendlyNameResolver(procCopy);
            string labelText = !string.Equals(friendly, procCopy, StringComparison.OrdinalIgnoreCase)
                ? friendly
                : procCopy;

            row.Children.Add(new TextBlock
            {
                Text = labelText,
                ToolTip = $"{procCopy}.exe",
                Foreground = PrimaryTextBrush,
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 9.4,
                VerticalAlignment = VerticalAlignment.Center
            });

            var removeBtn = new Button
            {
                Content = "✕",
                Style = (Style)FindResource("IconButtonStyle"),
                Foreground = MutedTextBrush,
                FontSize = 8.5,
                Width = 16,
                Height = 16,
                Padding = new Thickness(0),
                Margin = new Thickness(4, 0, 0, 0),
                ToolTip = $"Remover {procCopy}"
            };
            removeBtn.Click += (_, _) => onRemove(procCopy);

            row.Children.Add(removeBtn);
            chip.Child = row;
            panel.Children.Add(chip);
        }
    }

    private void RenderWatchedGamesChips()
    {
        var games = _settings.Settings.WatchedGameProcesses
            .OrderBy(g => g, StringComparer.OrdinalIgnoreCase)
            .ToList();

        ToggleWatchedGamesBtn.Content = $"Jogos ({games.Count})";
        RenderProcessChipsPanel(
            WatchedGamesChipsPanel,
            games,
            AutoAudioSwitchService.GetFriendlyGameName,
            procCopy =>
            {
                _settings.Settings.WatchedGameProcesses.Remove(procCopy);
                _settings.SaveSettings();
                RenderWatchedGamesChips();
                UpdateAutoAudioSummaryUi();
            });
    }

    private void AddWatchedGameFromInput()
    {
        string norm = AutoAudioSwitchService.NormalizeProcessName(NewWatchedGameBox.Text);
        if (string.IsNullOrWhiteSpace(norm))
        {
            StatusText.Text = "Digite o nome do processo (ex: cs2, valorant).";
            return;
        }

        if (_settings.Settings.WatchedGameProcesses.Add(norm))
        {
            _settings.SaveSettings();
            RenderWatchedGamesChips();
            UpdateAutoAudioSummaryUi();
            StatusText.Text = $"✓ Adicionado: {norm}.exe";
        }
        else
        {
            StatusText.Text = $"{norm} já está na lista.";
        }

        NewWatchedGameBox.Text = "";
    }

    private void AddWatchedGameBtn_Click(object sender, RoutedEventArgs e) => AddWatchedGameFromInput();

    private void NewWatchedGameBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
        {
            AddWatchedGameFromInput();
            e.Handled = true;
        }
    }

    private void ResetWatchedGamesBtn_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.WatchedGameProcesses = UserSettings.CreateDefaultWatchedGames();
        _settings.SaveSettings();
        RenderWatchedGamesChips();
        UpdateAutoAudioSummaryUi();
        StatusText.Text = "Lista de jogos restaurada ao padrão.";
    }

    private void RenderWatchedCallsChips()
    {
        var calls = _settings.Settings.WatchedVoiceCallProcesses
            .OrderBy(c => c, StringComparer.OrdinalIgnoreCase)
            .ToList();

        ToggleWatchedCallsBtn.Content = $"Calls ({calls.Count})";
        RenderProcessChipsPanel(
            WatchedCallsChipsPanel,
            calls,
            AutoAudioSwitchService.GetFriendlyVoiceAppName,
            procCopy =>
            {
                _settings.Settings.WatchedVoiceCallProcesses.Remove(procCopy);
                _settings.SaveSettings();
                _forceVoiceCallCheck = true;
                RenderWatchedCallsChips();
            });
    }

    private void AddWatchedCallFromInput()
    {
        string norm = AutoAudioSwitchService.NormalizeProcessName(NewWatchedCallBox.Text);
        if (string.IsNullOrWhiteSpace(norm))
        {
            StatusText.Text = "Digite o nome do app (ex: Discord, WhatsApp, Zoom).";
            return;
        }

        if (_settings.Settings.WatchedVoiceCallProcesses.Add(norm))
        {
            _settings.SaveSettings();
            _forceVoiceCallCheck = true;
            RenderWatchedCallsChips();
            StatusText.Text = $"✓ Call adicionada: {norm}.exe";
        }
        else
        {
            StatusText.Text = $"{norm} já está na lista de calls.";
        }

        NewWatchedCallBox.Text = "";
    }

    private void AddWatchedCallBtn_Click(object sender, RoutedEventArgs e) => AddWatchedCallFromInput();

    private void NewWatchedCallBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
        {
            AddWatchedCallFromInput();
            e.Handled = true;
        }
    }

    private void ResetWatchedCallsBtn_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.WatchedVoiceCallProcesses = UserSettings.CreateDefaultWatchedVoiceApps();
        _settings.SaveSettings();
        _forceVoiceCallCheck = true;
        RenderWatchedCallsChips();
        StatusText.Text = "Lista de apps de call restaurada ao padrão.";
    }
}
