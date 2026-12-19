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
    // ------------------------------------------------------------------
    // Seletor de Dispositivo de Saída com 1 clique
    // ------------------------------------------------------------------
    private void DeviceSwitchBtn_Click(object sender, RoutedEventArgs e)
    {
        if (_devicesOpen)
        {
            CloseOutputDevicesPanel();
            PositionBottomRight();
            return;
        }

        OutputDevicesPanel.Children.Clear();
        var devices = _audio.ListOutputDevices();
        if (devices.Count == 0)
        {
            OutputDevicesPanel.Children.Add(new TextBlock
            {
                Text = "Nenhuma saída encontrada.",
                Foreground = MutedTextBrush,
                FontSize = 11.2,
                Margin = new Thickness(8, 4, 8, 4)
            });
        }
        else
        {
            foreach (var dev in devices)
            {
                var btn = new Button
                {
                    Style = (Style)FindResource("IconButtonStyle"),
                    HorizontalContentAlignment = HorizontalAlignment.Left,
                    Padding = new Thickness(9, 6, 9, 6),
                    Margin = new Thickness(0, 1.5, 0, 1.5),
                    Background = dev.IsDefault
                        ? CreateFrozenBrush(_theme.AccentSoft)
                        : Brushes.Transparent,
                    Content = new TextBlock
                    {
                        Text = dev.IsDefault ? $"✓  {dev.Name}" : $"    {dev.Name}",
                        Foreground = dev.IsDefault ? CreateFrozenBrush(_theme.AccentText) : PrimaryTextBrush,
                        FontFamily = new FontFamily("Segoe UI"),
                        FontSize = 11.2,
                        FontWeight = dev.IsDefault ? FontWeights.SemiBold : FontWeights.Normal,
                        TextTrimming = TextTrimming.CharacterEllipsis
                    }
                };
                string targetId = dev.DeviceId;
                string targetName = dev.Name;
                btn.Click += (_, _) =>
                {
                    if (HandleManualHeaderDeviceSwitch(targetId, targetName))
                    {
                        _osd.ShowNotification("\uE7F6", "Saída de áudio alterada", targetName, OsdTone.Audio, groupKey: "output");
                    }
                    CloseOutputDevicesPanel();
                    RefreshAudioState(forceRebuild: true);
                    PositionBottomRight();
                };
                OutputDevicesPanel.Children.Add(btn);
            }
        }

        _devicesOpen = true;
        OutputDevicesBand.Visibility = Visibility.Visible;
        PositionBottomRight();
    }

    private void CloseOutputDevicesPanel()
    {
        _devicesOpen = false;
        OutputDevicesBand.Visibility = Visibility.Collapsed;
    }

    // ------------------------------------------------------------------
    // Mini Controle de Mídia (SMTC)
    // ------------------------------------------------------------------
    private void MediaPrevBtn_Click(object sender, RoutedEventArgs e)
    {
        AudioService.SendMediaKey(AudioService.VkMediaPrevTrack);
        _ = RefreshMediaAfterDelayAsync(350);
    }

    private void MediaPlayPauseBtn_Click(object sender, RoutedEventArgs e)
    {
        AudioService.SendMediaKey(AudioService.VkMediaPlayPause);
        _isMediaPlaying = !_isMediaPlaying;
        UpdateMediaPlayPauseGlyph();
        _ = RefreshMediaAfterDelayAsync(280);
    }

    private void MediaNextBtn_Click(object sender, RoutedEventArgs e)
    {
        AudioService.SendMediaKey(AudioService.VkMediaNextTrack);
        _ = RefreshMediaAfterDelayAsync(350);
    }

    private void UpdateMediaPlayPauseGlyph()
    {
        MediaPlayPauseGlyph.Text = _isMediaPlaying ? "\uE769" : "\uE768";
        MediaPlayPauseBtn.ToolTip = _isMediaPlaying ? "Pausar" : "Tocar";
    }

    private async Task RefreshMediaAfterDelayAsync(int delayMs)
    {
        await Task.Delay(delayMs);
        await RefreshMediaTitleAsync();
    }

    private async Task RefreshMediaTitleAsync()
    {
        if (!_settings.Settings.ShowMediaControls || !_isVisible) return;
        var state = await MediaInfoService.GetCurrentMediaStateAsync();
        _isMediaPlaying = state.IsPlaying;
        UpdateMediaPlayPauseGlyph();

        if (string.IsNullOrWhiteSpace(state.Title))
        {
            MediaTitleText.Visibility = Visibility.Collapsed;
        }
        else
        {
            MediaTitleText.Text = state.Title;
            MediaTitleText.Visibility = Visibility.Visible;
        }
    }

    // ------------------------------------------------------------------
    // Notificações em tempo real (WASAPI) + Automações em segundo plano
    // ------------------------------------------------------------------
    private void SyncSavedStatesToAudioService()
    {
        if (!_settings.Settings.RememberAppVolumes) return;
        foreach (var (appId, vol) in _settings.Settings.SavedAppVolumes)
        {
            bool? muted = _settings.Settings.SavedAppMutes.TryGetValue(appId, out bool m) ? m : null;
            _audio.SetDesiredAppState(appId, vol, muted);
        }
        foreach (var (appId, muted) in _settings.Settings.SavedAppMutes)
        {
            if (!_settings.Settings.SavedAppVolumes.ContainsKey(appId))
                _audio.SetDesiredAppState(appId, null, muted);
        }
    }

    private void OnAudioSessionsChanged()
    {
        Dispatcher.BeginInvoke(() =>
        {
            _realtimeRefreshTimer.Stop();
            _realtimeRefreshTimer.Start();
        });
    }

    private void OnOpenWindowsChanged()
    {
        if (!_isVisible || !_settings.Settings.ShowAllOpenApps || _settings.Settings.OnlyActiveApps) return;
        Dispatcher.BeginInvoke(() =>
        {
            if (_isVisible && !_realtimeRefreshTimer.IsEnabled)
                _realtimeRefreshTimer.Start();
        });
    }

    private void OnAudioDevicesChanged()
    {
        Dispatcher.BeginInvoke(() =>
        {
            _pendingDevicesRebuild = true;
            _forceVoiceCallCheck = true;
            _realtimeRefreshTimer.Stop();
            _realtimeRefreshTimer.Start();
        });
    }

    private void ApplySessionPolicies(List<AppSessionInfo> rawSessions, HashSet<string>? openAppIds = null)
    {
        var currentInstances = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var currentApps = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var s in rawSessions)
        {
            currentApps.Add(s.AppId);
            foreach (var inst in s.SessionInstanceIds)
                currentInstances.Add(inst);
        }

        _seenSessionInstances.IntersectWith(currentInstances);
        var aliveApps = openAppIds != null
            ? new HashSet<string>(currentApps.Concat(openAppIds), StringComparer.OrdinalIgnoreCase)
            : currentApps;
        _knownAppIds.IntersectWith(aliveApps);
        foreach (var staleApp in _activeAppOverrides.Keys.Where(k => !aliveApps.Contains(k)).ToList())
        {
            _activeAppOverrides.Remove(staleApp);
            if (!_settings.Settings.RememberAppVolumes)
                _audio.ClearDesiredAppState(staleApp);
        }

        var nowUtc = DateTime.UtcNow;
        foreach (var s in rawSessions)
        {
            if (!s.HasAudioSession) continue;
            if (s.PeakLevel > 0.005f) _lastAppActiveUtc[s.AppId] = nowUtc;

            bool hasNewInstance = false;
            foreach (var inst in s.SessionInstanceIds)
            {
                if (_seenSessionInstances.Add(inst))
                    hasNewInstance = true;
            }

            if (!s.IsSystemSounds && hasNewInstance)
            {
                if (_duckedOriginalVolumes.ContainsKey(s.AppId))
                {
                    _audio.SetAppVolume(s.AppId, 0.20f);
                    s.Volume = 0.20f;
                }
                else if (_zefirGameModeActive && _settings.Settings.SyncWithZefir &&
                         !s.Muted &&
                         MediaApps.Contains(s.AppId) &&
                         !CallApps.Contains(s.AppId) &&
                         (string.IsNullOrEmpty(_zefirActiveGameId) || !s.AppId.Equals(_zefirActiveGameId, StringComparison.OrdinalIgnoreCase)))
                {
                    // Aplica ducking do Zefir também a apps de mídia abertos durante o Modo Game
                    if (!_zefirDuckedOriginalVolumes.ContainsKey(s.AppId) && s.Volume > _zefirDuckTargetVol + 0.02f)
                        _zefirDuckedOriginalVolumes[s.AppId] = s.Volume;
                    if (_zefirDuckedOriginalVolumes.ContainsKey(s.AppId))
                    {
                        _audio.SetAppVolume(s.AppId, _zefirDuckTargetVol);
                        s.Volume = _zefirDuckTargetVol;
                    }
                }
                else if (_activeAppOverrides.TryGetValue(s.AppId, out var activeOverride))
                {
                    _audio.SetAppVolume(s.AppId, activeOverride.Volume);
                    s.Volume = activeOverride.Volume;
                    _audio.SetAppMute(s.AppId, activeOverride.Muted);
                    s.Muted = activeOverride.Muted;
                }
                else if (_settings.Settings.RememberAppVolumes)
                {
                    if (_settings.Settings.SavedAppVolumes.TryGetValue(s.AppId, out float savedVol))
                    {
                        _audio.SetAppVolume(s.AppId, savedVol);
                        s.Volume = savedVol;
                    }
                    if (_settings.Settings.SavedAppMutes.TryGetValue(s.AppId, out bool savedMute) && savedMute)
                    {
                        _audio.SetAppMute(s.AppId, true);
                        s.Muted = true;
                    }
                }
            }

            _knownAppIds.Add(s.AppId);
        }
    }

    private async Task RunBackgroundAudioAutomationsAsync(bool forceSessionScan)
    {
        if (_isBgMonitorRunning) return;
        _isBgMonitorRunning = true;
        try
        {
            if (forceSessionScan || (DateTime.UtcNow - _lastTrayIconSyncUtc).TotalMilliseconds >= 2000)
            {
                _lastTrayIconSyncUtc = DateTime.UtcNow;
                bool masterMuted = _audio.GetMasterMute();
                bool micsMuted = _audio.AreAllMicsMuted();
                _tray.UpdateIconState(masterMuted, micsMuted);
            }

            if (_zefirGameModeActive && _zefirSenderPid > 0)
            {
                int senderPid = _zefirSenderPid;
                bool alive = await Task.Run(() => ZefirBridgeService.IsProcessAlive(senderPid));
                if (!alive)
                {
                    RestoreZefirDuckedVolumes();
                }
            }

            bool needAutoAudio = _settings.Settings.AutoAudioSwitchOnGame ||
                _settings.Settings.AutoAudioSwitchOnVoiceCall ||
                _autoAudioSwitchedReason != null;
            bool needCallCheckForDuck = _settings.Settings.AutoDuckOnCall && !_settings.Settings.AutoAudioSwitchOnVoiceCall;
            bool needSessionScan = _settings.Settings.AutoDuckOnCall ||
                (forceSessionScan && (_settings.Settings.RememberAppVolumes || _zefirGameModeActive));
            if (!needAutoAudio && !needSessionScan)
                return;

            Dictionary<uint, ProcessSnapEntry>? procSnap = null;
            if (needAutoAudio || needCallCheckForDuck || !_isVisible)
            {
                procSnap = await Task.Run(OpenAppsService.CaptureProcessSnapshot);
            }

            if (needAutoAudio && procSnap != null)
            {
                await EvaluateAutoAudioSwitchAsync(procSnap);
            }
            else if (needCallCheckForDuck && procSnap != null)
            {
                var runningProcs = BuildRunningProcessNamesSet(procSnap);
                var callCheck = await Task.Run(() =>
                {
                    bool active = AutoAudioSwitchService.IsVoiceCallActive(
                        procSnap, runningProcs, out string? label, _settings.Settings.WatchedVoiceCallProcesses);
                    return (active, label);
                });
                _lastVoiceCallDetected = callCheck.active;
                _lastVoiceCallAppLabel = callCheck.label;
            }

            if (!needSessionScan)
                return;

            List<AppSessionInfo> sessions;
            if (_isVisible)
            {
                sessions = _sessions;
            }
            else
            {
                sessions = _audio.RefreshAppSessions(procSnap);
                ApplySessionPolicies(sessions);
            }

            if (_settings.Settings.AutoDuckOnCall)
            {
                bool callActive = _lastVoiceCallDetected ||
                    sessions.Any(s =>
                        !s.Muted &&
                        CallApps.Contains(s.AppId) &&
                        s.PeakLevel > 0.02f);

                if (callActive)
                {
                    _lastCallSoundUtc = DateTime.UtcNow;
                    foreach (var s in sessions)
                    {
                        if (!MediaApps.Contains(s.AppId) || s.Muted) continue;
                        if (!_duckedOriginalVolumes.ContainsKey(s.AppId) && s.Volume > 0.22f)
                        {
                            _duckedOriginalVolumes[s.AppId] = s.Volume;
                            _audio.SetAppVolume(s.AppId, 0.20f);
                        }
                    }
                }
                else if (_duckedOriginalVolumes.Count > 0 &&
                         (DateTime.UtcNow - _lastCallSoundUtc).TotalSeconds > 4.0)
                {
                    RestoreDuckedVolumes();
                }
            }
            else if (_duckedOriginalVolumes.Count > 0)
            {
                RestoreDuckedVolumes();
            }
        }
        catch
        {
        }
        finally
        {
            _isBgMonitorRunning = false;
        }
    }

    private void RestoreDuckedVolumes()
    {
        foreach (var (appId, origVol) in _duckedOriginalVolumes)
        {
            _audio.SetAppVolume(appId, origVol);
        }
        _duckedOriginalVolumes.Clear();
        if (_isVisible) _ = RefreshAudioStateAsync(forceRebuild: false);
    }

    private void ToggleGlobalMicMute()
    {
        bool nowMuted = _audio.ToggleAllMicsMute();
        _tray.UpdateIconState(_audio.GetMasterMute(), nowMuted);
        _osd.ShowNotification(
            nowMuted ? "\uF781" : "\uE720",
            nowMuted ? "Microfone mutado" : "Microfone ativo",
            nowMuted ? "Todos os microfones silenciados" : "Captura de voz reativada",
            nowMuted ? OsdTone.Warning : OsdTone.Success,
            groupKey: "mic_mute",
            suppressInExclusiveFullscreen: true);
        if (_isVisible) RefreshAudioState(forceRebuild: false);
    }

    private void CycleOutputDevice() => ToggleConfiguredOrCycleOutputDevice();

    private void OnTrayWheelVolume(int deltaPct)
    {
        int cur = (int)Math.Round(_audio.GetMasterVolume() * 100);
        int next = Math.Clamp(cur + deltaPct, 0, 100);
        _audio.SetMasterVolume(next / 100f);
        if (next > 0 && _audio.GetMasterMute()) _audio.SetMasterMute(false);
        _osd.ShowMessage(next == 0 ? "\uE74F" : "\uE767", $"Volume: {next}%", groupKey: "master_vol", suppressInExclusiveFullscreen: true);
        if (_isVisible)
        {
            MasterSlider.Value = next;
            MasterPercentText.Text = next.ToString();
            ApplyMasterMuteVisual(false);
        }
    }

    // ------------------------------------------------------------------
    // Áudio, Medidores e Microfones
    // ------------------------------------------------------------------
    private async Task RefreshAudioStateAsync(bool forceRebuild)
    {
        if (_isRefreshingAudio) return;
        _isRefreshingAudio = true;
        try
        {
            bool includeOpenApps = _settings.Settings.ShowAllOpenApps && !_settings.Settings.OnlyActiveApps;
            var (procSnap, openApps) = await Task.Run(() =>
            {
                var snap = OpenAppsService.CaptureProcessSnapshot();
                var apps = includeOpenApps ? OpenAppsService.ListOpenApps(snap) : null;
                return (snap, apps);
            });

            ApplyRefreshedAudioState(forceRebuild, procSnap, openApps);
        }
        catch
        {
        }
        finally
        {
            _isRefreshingAudio = false;
        }
    }

    private void RefreshAudioState(bool forceRebuild)
    {
        var procSnap = OpenAppsService.CaptureProcessSnapshot();
        var openApps = (_settings.Settings.ShowAllOpenApps && !_settings.Settings.OnlyActiveApps)
            ? OpenAppsService.ListOpenApps(procSnap)
            : null;
        ApplyRefreshedAudioState(forceRebuild, procSnap, openApps);
    }

    private void ApplyRefreshedAudioState(
        bool forceRebuild,
        Dictionary<uint, ProcessSnapEntry> procSnap,
        List<OpenAppInfo>? openApps)
    {
        DeviceNameText.Text = _audio.GetOutputDeviceName();

        int masterPct = (int)Math.Round(_audio.GetMasterVolume() * 100);
        bool masterMuted = _audio.GetMasterMute();
        MasterSlider.Value = masterPct;
        MasterPercentText.Text = masterPct.ToString();
        ApplyMasterMuteVisual(masterMuted);

        var rawSessions = _audio.RefreshAppSessions(procSnap);

        HashSet<string>? openAppIds = null;
        if (openApps != null)
        {
            openAppIds = new HashSet<string>(openApps.Select(a => a.AppId), StringComparer.OrdinalIgnoreCase);

            var existingIds = new HashSet<string>(rawSessions.Select(s => s.AppId), StringComparer.OrdinalIgnoreCase);
            foreach (var oa in openApps)
            {
                if (existingIds.Contains(oa.AppId)) continue;

                float vol = 1f;
                bool muted = false;
                if (_activeAppOverrides.TryGetValue(oa.AppId, out var ov))
                {
                    vol = ov.Volume;
                    muted = ov.Muted;
                }
                else if (_settings.Settings.RememberAppVolumes)
                {
                    if (_settings.Settings.SavedAppVolumes.TryGetValue(oa.AppId, out float savedVol))
                        vol = Math.Clamp(savedVol, 0f, 1f);
                    if (_settings.Settings.SavedAppMutes.TryGetValue(oa.AppId, out bool savedMute))
                        muted = savedMute;
                }

                rawSessions.Add(new AppSessionInfo
                {
                    AppId = oa.AppId,
                    DisplayName = oa.DisplayName,
                    ExePath = oa.ExePath,
                    Volume = vol,
                    Muted = muted,
                    PeakLevel = 0f,
                    IsActive = false,
                    HasAudioSession = false,
                    IsSystemSounds = false
                });
            }
        }

        ApplySessionPolicies(rawSessions, openAppIds);

        var nowUtc = DateTime.UtcNow;
        var newSessions = rawSessions
            .Where(s => !_settings.Settings.HiddenApps.Contains(s.AppId))
            .Where(s =>
                !_settings.Settings.OnlyActiveApps ||
                _settings.Settings.PinnedApps.Contains(s.AppId) ||
                s.IsActive ||
                s.PeakLevel > 0.005f ||
                (_lastAppActiveUtc.TryGetValue(s.AppId, out var t) && (nowUtc - t).TotalSeconds < 6.0))
            .OrderByDescending(s => _settings.Settings.PinnedApps.Contains(s.AppId))
            .ThenBy(s => !s.IsSystemSounds)
            .ThenBy(s => s.DisplayName, StringComparer.OrdinalIgnoreCase)
            .ToList();

        bool appsChanged = forceRebuild ||
            newSessions.Count != _sessions.Count ||
            !newSessions.Select(s => s.AppId).SequenceEqual(_sessions.Select(s => s.AppId), StringComparer.OrdinalIgnoreCase);
        _sessions = newSessions;

        if (appsChanged) BuildAppRows();
        else SyncAppRows();

        if (_settings.Settings.ShowMediaControls && _isVisible)
        {
            _ = RefreshMediaTitleAsync();
        }

        var newMics = _audio.RefreshMicrophones();
        bool micsChanged = forceRebuild ||
            newMics.Count != _mics.Count ||
            !newMics.Select(m => m.DeviceId).SequenceEqual(_mics.Select(m => m.DeviceId), StringComparer.OrdinalIgnoreCase);
        _mics = newMics;

        if (micsChanged) BuildMicRows();
        else SyncMicRows();

        _tray.UpdateIconState(masterMuted, _audio.AreAllMicsMuted());

        if ((appsChanged || micsChanged) && _isVisible && !_settingsOpen)
        {
            PositionBottomRight();
        }
    }

    private void UpdateLiveMeters()
    {
        MasterSlider.SetPeak(_audio.GetMasterPeak(), Colors.White);

        var appPeaks = _audio.GetAppPeaks();
        var nowUtc = DateTime.UtcNow;
        foreach (var (appId, row) in _appRows)
        {
            float p = row.Session.Muted ? 0f : appPeaks.GetValueOrDefault(appId, 0f);
            if (p > 0.005f) _lastAppActiveUtc[appId] = nowUtc;
            row.Slider.SetPeak(p, Colors.White);
        }

        if (_settings.Settings.MicsExpanded)
        {
            var micPeaks = _audio.GetMicPeaks();
            foreach (var (devId, row) in _micRows)
            {
                float p = row.Mic.Muted ? 0f : micPeaks.GetValueOrDefault(devId, 0f);
                var (label, col) = AudioService.ClassifyMicQuality(p, row.Mic.Muted);
                row.Slider.SetPeak(p, col);
                if (!string.Equals(row.LastQualityLabel, label, StringComparison.Ordinal))
                {
                    row.LastQualityLabel = label;
                    row.IconBtn.ToolTip = $"{row.Mic.Name}  •  {label}";
                }
            }
        }
    }

    private void BuildAppRows()
    {
        AppsPanel.Children.Clear();
        _appRows.Clear();

        if (_sessions.Count == 0)
        {
            AppsPanel.Children.Add(new TextBlock
            {
                Text = "Nenhum aplicativo reproduzindo áudio.",
                Foreground = MutedTextBrush,
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 11.5,
                Margin = new Thickness(16, 14, 16, 14)
            });
            return;
        }

        foreach (var session in _sessions)
        {
            var grid = new Grid { Height = 44, Margin = new Thickness(10, 0, 12, 0) };
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(36) });

            int pct = (int)Math.Round(session.Volume * 100);
            string baseTip = session.HasAudioSession
                ? $"{session.DisplayName} (botão direito para opções)"
                : $"{session.DisplayName} (aguardando áudio — ajuste aplica ao tocar)";

            var iconBtn = new Button
            {
                Style = (Style)FindResource("IconButtonStyle"),
                Width = 34,
                Height = 34,
                Margin = new Thickness(0, 0, 6, 0),
                ToolTip = _settings.Settings.PinnedApps.Contains(session.AppId) ? $"[Fixado] {baseTip}" : baseTip,
                Content = CreateAppIconContent(session),
                ContextMenu = CreateAppContextMenu(session)
            };
            iconBtn.Click += (_, _) => ToggleAppMute(session.AppId);
            Grid.SetColumn(iconBtn, 0);

            var slider = new VolumeSliderControl
            {
                Value = pct,
                IsMuted = session.Muted,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(2, 0, 4, 0)
            };
            ApplySliderPalette(slider);
            slider.SetPeak(session.Muted ? 0f : session.PeakLevel, Colors.White);
            slider.ValueChanged += val => OnAppSliderChanged(session.AppId, val);
            Grid.SetColumn(slider, 1);

            var pctText = new TextBlock
            {
                Text = pct.ToString(),
                Foreground = session.Muted ? MutedTextBrush : PrimaryTextBrush,
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 14.5,
                FontWeight = FontWeights.Medium,
                HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Center
            };
            Grid.SetColumn(pctText, 2);

            grid.Children.Add(iconBtn);
            grid.Children.Add(slider);
            grid.Children.Add(pctText);
            AppsPanel.Children.Add(grid);

            _appRows[session.AppId] = new AppRowWidgets
            {
                Session = session,
                IconBtn = iconBtn,
                Slider = slider,
                PercentText = pctText,
                LastMuted = session.Muted,
                LastVolumePct = pct
            };
        }
    }

    private ContextMenu CreateAppContextMenu(AppSessionInfo session)
    {
        string appId = session.AppId;
        bool isPinned = _settings.Settings.PinnedApps.Contains(appId);

        var menu = new ContextMenu();

        var pinItem = new MenuItem { Header = isPinned ? "Desafixar do topo" : "Fixar no topo" };
        pinItem.Click += (_, _) =>
        {
            if (!_settings.Settings.PinnedApps.Remove(appId))
                _settings.Settings.PinnedApps.Add(appId);
            _settings.SaveSettings();
            RefreshAudioState(forceRebuild: true);
        };
        menu.Items.Add(pinItem);

        var resetItem = new MenuItem { Header = "Restaurar 100%" };
        resetItem.Click += (_, _) =>
        {
            _audio.SetAppMute(appId, false);
            _audio.SetAppVolume(appId, 1f);
            if (!session.IsSystemSounds)
            {
                _activeAppOverrides[appId] = (1f, false);
                _audio.SetDesiredAppState(appId, 1f, false);
                if (_settings.Settings.RememberAppVolumes)
                {
                    _settings.Settings.SavedAppVolumes[appId] = 1f;
                    _settings.Settings.SavedAppMutes[appId] = false;
                    ScheduleSaveSettings();
                }
            }
            RefreshAudioState(forceRebuild: false);
        };
        menu.Items.Add(resetItem);

        var hideItem = new MenuItem { Header = "Ocultar aplicativo" };
        hideItem.Click += (_, _) =>
        {
            _settings.Settings.HiddenApps.Add(appId);
            _settings.SaveSettings();
            UpdateRestoreHiddenButton();
            RefreshAudioState(forceRebuild: true);
        };
        menu.Items.Add(hideItem);

        return menu;
    }

    private object CreateAppIconContent(AppSessionInfo session)
    {
        if (session.IsSystemSounds)
        {
            return new TextBlock
            {
                Text = session.Muted ? "\uE74F" : "\uE767",
                FontFamily = new FontFamily("Segoe MDL2 Assets"),
                FontSize = 16.5,
                Foreground = session.Muted ? MutedTextBrush : PrimaryTextBrush
            };
        }

        var exeIcon = IconService.GetAppIcon(session.ExePath, session.IconPath);
        if (exeIcon != null)
        {
            return new Image
            {
                Source = exeIcon,
                Width = 22,
                Height = 22,
                Opacity = session.Muted ? 0.42 : 1.0
            };
        }

        return new Border
        {
            Width = 22,
            Height = 22,
            CornerRadius = new CornerRadius(6),
            Background = CreateFrozenBrush(session.Muted ? Color.FromArgb(65, _theme.Accent.R, _theme.Accent.G, _theme.Accent.B) : _theme.AccentSoft),
            BorderBrush = CreateFrozenBrush(_theme.AccentBorder),
            BorderThickness = new Thickness(1),
            Child = new TextBlock
            {
                Text = string.IsNullOrEmpty(session.DisplayName) ? "A" : session.DisplayName[..1].ToUpperInvariant(),
                Foreground = CreateFrozenBrush(_theme.AccentText),
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 11,
                FontWeight = FontWeights.SemiBold,
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center
            }
        };
    }

    private void SyncAppRows()
    {
        foreach (var session in _sessions)
        {
            if (!_appRows.TryGetValue(session.AppId, out var row)) continue;
            bool audioStateChanged = row.Session.HasAudioSession != session.HasAudioSession;
            row.Session = session;
            if (audioStateChanged)
            {
                string baseTip = session.HasAudioSession
                    ? $"{session.DisplayName} (botão direito para opções)"
                    : $"{session.DisplayName} (aguardando áudio — ajuste aplica ao tocar)";
                row.IconBtn.ToolTip = _settings.Settings.PinnedApps.Contains(session.AppId) ? $"[Fixado] {baseTip}" : baseTip;
            }
            int pct = (int)Math.Round(session.Volume * 100);
            if (pct != row.LastVolumePct)
            {
                row.LastVolumePct = pct;
                row.Slider.Value = pct;
                row.PercentText.Text = pct.ToString();
            }
            if (session.Muted != row.LastMuted)
            {
                row.LastMuted = session.Muted;
                row.Slider.IsMuted = session.Muted;
                row.PercentText.Foreground = session.Muted ? MutedTextBrush : PrimaryTextBrush;
                row.IconBtn.Content = CreateAppIconContent(session);
            }
        }
    }

    private void BuildMicRows()
    {
        MicsPanel.Children.Clear();
        _micRows.Clear();

        if (_mics.Count == 0)
        {
            MicsPanel.Children.Add(new TextBlock
            {
                Text = "Nenhum microfone ativo.",
                Foreground = MutedTextBrush,
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 11.2,
                Margin = new Thickness(16, 10, 16, 10)
            });
            return;
        }

        foreach (var mic in _mics)
        {
            var grid = new Grid { Height = 44, Margin = new Thickness(10, 0, 12, 0) };
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(36) });

            int pct = (int)Math.Round(mic.Volume * 100);
            var (label, col) = AudioService.ClassifyMicQuality(mic.PeakLevel, mic.Muted);

            var glyph = new TextBlock
            {
                Text = mic.Muted ? "\uF781" : "\uE720",
                FontFamily = new FontFamily("Segoe MDL2 Assets"),
                FontSize = 15.5,
                Foreground = mic.Muted ? MutedTextBrush : PrimaryTextBrush
            };

            var iconBtn = new Button
            {
                Style = (Style)FindResource("IconButtonStyle"),
                Width = 34,
                Height = 34,
                Margin = new Thickness(0, 0, 6, 0),
                ToolTip = $"{mic.Name}  •  {label}",
                Content = glyph
            };
            iconBtn.Click += (_, _) => ToggleMicMute(mic.DeviceId);
            Grid.SetColumn(iconBtn, 0);

            var slider = new VolumeSliderControl
            {
                Value = pct,
                IsMuted = mic.Muted,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(2, 0, 4, 0)
            };
            ApplySliderPalette(slider);
            slider.SetPeak(mic.Muted ? 0f : mic.PeakLevel, col);
            slider.ValueChanged += val => OnMicSliderChanged(mic.DeviceId, val);
            Grid.SetColumn(slider, 1);

            var pctText = new TextBlock
            {
                Text = pct.ToString(),
                Foreground = mic.Muted ? MutedTextBrush : PrimaryTextBrush,
                FontFamily = new FontFamily("Segoe UI"),
                FontSize = 14.5,
                FontWeight = FontWeights.Medium,
                HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Center
            };
            Grid.SetColumn(pctText, 2);

            grid.Children.Add(iconBtn);
            grid.Children.Add(slider);
            grid.Children.Add(pctText);
            MicsPanel.Children.Add(grid);

            _micRows[mic.DeviceId] = new MicRowWidgets
            {
                Mic = mic,
                IconBtn = iconBtn,
                IconGlyph = glyph,
                Slider = slider,
                PercentText = pctText,
                LastMuted = mic.Muted,
                LastVolumePct = pct,
                LastQualityLabel = label
            };
        }
    }

    private void SyncMicRows()
    {
        foreach (var mic in _mics)
        {
            if (!_micRows.TryGetValue(mic.DeviceId, out var row)) continue;
            row.Mic = mic;
            int pct = (int)Math.Round(mic.Volume * 100);
            if (pct != row.LastVolumePct)
            {
                row.LastVolumePct = pct;
                row.Slider.Value = pct;
                row.PercentText.Text = pct.ToString();
            }
            if (mic.Muted != row.LastMuted)
            {
                row.LastMuted = mic.Muted;
                row.Slider.IsMuted = mic.Muted;
                row.PercentText.Foreground = mic.Muted ? MutedTextBrush : PrimaryTextBrush;
                row.IconGlyph.Text = mic.Muted ? "\uF781" : "\uE720";
                row.IconGlyph.Foreground = mic.Muted ? MutedTextBrush : PrimaryTextBrush;
            }
        }
    }

    private void ApplyMasterMuteVisual(bool muted)
    {
        MasterMuteGlyph.Text = muted ? "\uE74F" : "\uE767";
        MasterMuteGlyph.Foreground = muted ? MutedTextBrush : PrimaryTextBrush;
        MasterSlider.IsMuted = muted;
        MasterPercentText.Foreground = muted ? MutedTextBrush : PrimaryTextBrush;
    }

    private void OnMasterSliderChanged(int pct)
    {
        _lastSliderEdit = DateTime.UtcNow;
        MasterPercentText.Text = pct.ToString();
        _audio.SetMasterVolume(pct / 100f);
    }

    private void MasterMuteBtn_Click(object sender, RoutedEventArgs e)
    {
        bool newState = !_audio.GetMasterMute();
        _audio.SetMasterMute(newState);
        ApplyMasterMuteVisual(newState);
        _tray.UpdateIconState(newState, _audio.AreAllMicsMuted());
    }

    private void OnAppSliderChanged(string appId, int pct)
    {
        _lastSliderEdit = DateTime.UtcNow;
        float scalar = pct / 100f;
        if (_appRows.TryGetValue(appId, out var row))
        {
            row.LastVolumePct = pct;
            row.PercentText.Text = pct.ToString();
            row.Session.Volume = scalar;
            if (!row.Session.IsSystemSounds)
            {
                _activeAppOverrides[appId] = (scalar, row.Session.Muted);
                _audio.SetDesiredAppState(appId, scalar, row.Session.Muted);
                if (_settings.Settings.RememberAppVolumes)
                {
                    _settings.Settings.SavedAppVolumes[appId] = scalar;
                    ScheduleSaveSettings();
                }
            }
        }
        _audio.SetAppVolume(appId, scalar);
    }

    private void ToggleAppMute(string appId)
    {
        if (!_appRows.TryGetValue(appId, out var row)) return;
        bool newState = !row.Session.Muted;
        _audio.SetAppMute(appId, newState);
        row.Session.Muted = newState;
        row.LastMuted = newState;
        if (!row.Session.IsSystemSounds)
        {
            _activeAppOverrides[appId] = (row.Session.Volume, newState);
            _audio.SetDesiredAppState(appId, row.Session.Volume, newState);
            if (_settings.Settings.RememberAppVolumes)
            {
                _settings.Settings.SavedAppMutes[appId] = newState;
                ScheduleSaveSettings();
            }
        }
        row.Slider.IsMuted = newState;
        row.PercentText.Foreground = newState ? MutedTextBrush : PrimaryTextBrush;
        row.IconBtn.Content = CreateAppIconContent(row.Session);
    }

    private void OnMicSliderChanged(string deviceId, int pct)
    {
        _lastSliderEdit = DateTime.UtcNow;
        if (_micRows.TryGetValue(deviceId, out var row))
        {
            row.LastVolumePct = pct;
            row.PercentText.Text = pct.ToString();
            row.Mic.Volume = pct / 100f;
        }
        _audio.SetMicVolume(deviceId, pct / 100f);
    }

    private void ToggleMicMute(string deviceId)
    {
        if (!_micRows.TryGetValue(deviceId, out var row)) return;
        bool newState = !row.Mic.Muted;
        _audio.SetMicMute(deviceId, newState);
        row.Mic.Muted = newState;
        row.LastMuted = newState;
        row.Slider.IsMuted = newState;
        row.PercentText.Foreground = newState ? MutedTextBrush : PrimaryTextBrush;
        row.IconGlyph.Text = newState ? "\uF781" : "\uE720";
        row.IconGlyph.Foreground = newState ? MutedTextBrush : PrimaryTextBrush;
        _tray.UpdateIconState(_audio.GetMasterMute(), _audio.AreAllMicsMuted());
    }

    private void MicsHeader_Click(object sender, MouseButtonEventArgs e)
    {
        if (e.OriginalSource is DependencyObject dep && IsChildOf(dep, MicTestBtn)) return;
        _settings.Settings.MicsExpanded = !_settings.Settings.MicsExpanded;
        _settings.SaveSettings();
        if (!_settings.Settings.MicsExpanded) StopMicTest();
        UpdateMicsVisibilityVisual();
        PositionBottomRight();
    }

    private static bool IsChildOf(DependencyObject child, DependencyObject target)
    {
        DependencyObject? cur = child;
        while (cur != null)
        {
            if (cur == target) return true;
            cur = VisualTreeHelper.GetParent(cur);
        }
        return false;
    }

    private void UpdateMicsVisibilityVisual()
    {
        MicsListBand.Visibility = _settings.Settings.MicsExpanded ? Visibility.Visible : Visibility.Collapsed;
        MicsChevron.Text = _settings.Settings.MicsExpanded ? "\uE70E" : "\uE70D";
    }

    private void MicTestBtn_Click(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        if (_audio.IsMicTesting)
        {
            StopMicTest();
        }
        else
        {
            if (!_settings.Settings.MicsExpanded)
            {
                _settings.Settings.MicsExpanded = true;
                _settings.SaveSettings();
                UpdateMicsVisibilityVisual();
                PositionBottomRight();
            }
            if (_audio.StartMicTest())
            {
                MicTestBtn.Content = "Parar";
                MicTestBtn.Background = DangerActiveBrush;
            }
        }
    }

    private void StopMicTest()
    {
        _audio.StopMicTest();
        MicTestBtn.Content = "Testar";
        MicTestBtn.Background = SubtleButtonBrush;
    }
}
