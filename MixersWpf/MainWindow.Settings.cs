using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media.Animation;
using Mixers.Controls;
using Mixers.Services;

namespace Mixers;

public partial class MainWindow
{
    // ------------------------------------------------------------------
    // Troca suave GPU entre Mixer e Ajustes
    // ------------------------------------------------------------------
    private void SwitchToSettingsView()
    {
        CloseOutputDevicesPanel();
        UpdateInstallStatusUi();
        RefreshAutoAudioDevicesUi();
        _settingsOpen = true;
        MixerView.Visibility = Visibility.Collapsed;
        SettingsView.Visibility = Visibility.Visible;
        if (_settings.Settings.Animations)
        {
            SettingsView.BeginAnimation(OpacityProperty, new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(120)));
        }
        else
        {
            SettingsView.BeginAnimation(OpacityProperty, null);
            SettingsView.Opacity = 1;
        }
    }

    private void SwitchToMixerView(bool instant = false)
    {
        _settingsOpen = false;
        CancelRecordHotkey();
        CloseConfirmOverlay();
        SettingsView.Visibility = Visibility.Collapsed;
        MixerView.Visibility = Visibility.Visible;
        if (!instant && _settings.Settings.Animations)
        {
            MixerView.BeginAnimation(OpacityProperty, new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(120)));
        }
        else
        {
            MixerView.BeginAnimation(OpacityProperty, null);
            MixerView.Opacity = 1;
        }
    }

    private void SettingsBtn_Click(object sender, RoutedEventArgs e) => SwitchToSettingsView();
    private void BackToMixerBtn_Click(object sender, RoutedEventArgs e) => SwitchToMixerView();
    private void HideBtn_Click(object sender, RoutedEventArgs e) => HideFlyout();

    // ------------------------------------------------------------------
    // Switches & Preferências
    // ------------------------------------------------------------------
    private void OnOpacityChanged(int pct)
    {
        int clamped = Math.Clamp(pct, 65, 100);
        OpacityPercentText.Text = $"{clamped}%";
        _settings.Settings.Alpha = clamped / 100.0;
        BeginAnimation(OpacityProperty, null);
        Opacity = _settings.Settings.Alpha;
        ScheduleSaveSettings();
    }

    private void TransparentGlassCheck_Click(object sender, RoutedEventArgs e)
    {
        bool glass = TransparentGlassCheck.IsChecked == true;
        _settings.Settings.TransparentGlass = glass;
        if (!glass && _settings.Settings.Alpha < 0.96)
        {
            _settings.Settings.Alpha = 0.98;
            OpacitySlider.Value = 98;
            OpacityPercentText.Text = "98%";
            BeginAnimation(OpacityProperty, null);
            Opacity = 0.98;
        }
        _theme = WindowsThemeService.BuildPalette(WindowsThemeService.GetWindowsAccentColor(), glass);
        ApplyTheme();
        _settings.SaveSettings();
        StatusText.Text = glass ? "Vidro transparente ativado." : "Fundo mais opaco e visível.";
    }

    private void ShowOsdCheck_Click(object sender, RoutedEventArgs e)
    {
        bool enabled = ShowOsdCheck.IsChecked == true;
        _settings.Settings.ShowOsdNotifications = enabled;
        _osd.NotificationsEnabled = enabled;
        _settings.SaveSettings();
        StatusText.Text = enabled ? "Notificações OSD ativadas." : "Notificações OSD desativadas.";
        if (enabled)
            _osd.ShowNotification("\uE7F6", "Notificações OSD ativas", "Avisos discretos de volume, microfone e saída", OsdTone.Success);
    }

    private void ShowInTaskbarCheck_Click(object sender, RoutedEventArgs e)
    {
        bool show = ShowInTaskbarCheck.IsChecked == true;
        _settings.Settings.ShowInTaskbar = show;
        ShowInTaskbar = show;
        _settings.SaveSettings();
        StatusText.Text = show
            ? "Ícone na barra de tarefas ativo (clique direito lá para fixar)."
            : "Ocultado da barra de tarefas.";
    }

    private void ShowAllOpenAppsCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.ShowAllOpenApps = ShowAllOpenAppsCheck.IsChecked == true;
        _settings.SaveSettings();
        UpdateWindowWatcherState();
        _ = RefreshAudioStateAsync(forceRebuild: true);
        StatusText.Text = _settings.Settings.ShowAllOpenApps
            ? "Mostrando todos os apps abertos."
            : "Mostrando só apps com sessão de áudio ativa.";
    }

    private void OnlyActiveCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.OnlyActiveApps = OnlyActiveCheck.IsChecked == true;
        _settings.SaveSettings();
        UpdateWindowWatcherState();
        _ = RefreshAudioStateAsync(forceRebuild: true);
        StatusText.Text = _settings.Settings.OnlyActiveApps
            ? "Mostrando só apps tocando agora."
            : "Mostrando todos os apps.";
    }

    private void UpdateRestoreHiddenButton()
    {
        int count = _settings.Settings.HiddenApps.Count;
        if (count > 0)
        {
            RestoreHiddenBtn.Content = $"Restaurar apps ocultos ({count})";
            RestoreHiddenBtn.Visibility = Visibility.Visible;
        }
        else
        {
            RestoreHiddenBtn.Visibility = Visibility.Collapsed;
        }
    }

    private void RestoreHiddenBtn_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.HiddenApps.Clear();
        _settings.SaveSettings();
        UpdateRestoreHiddenButton();
        RefreshAudioState(forceRebuild: true);
        StatusText.Text = "Apps ocultos restaurados.";
    }

    private void AnimationsCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.Animations = AnimationsCheck.IsChecked == true;
        _settings.SaveSettings();
        StatusText.Text = _settings.Settings.Animations ? "Animações ativadas." : "Modo sequinho ativo.";
    }

    private void MediaControlsCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.ShowMediaControls = MediaControlsCheck.IsChecked == true;
        MediaBar.Visibility = _settings.Settings.ShowMediaControls ? Visibility.Visible : Visibility.Collapsed;
        _settings.SaveSettings();
        StatusText.Text = _settings.Settings.ShowMediaControls ? "Controle de mídia exibido." : "Controle de mídia oculto.";
    }

    private void RememberVolCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.RememberAppVolumes = RememberVolCheck.IsChecked == true;
        _settings.SaveSettings();
        StatusText.Text = _settings.Settings.RememberAppVolumes ? "Lembrar volume ativado." : "Lembrar volume desativado.";
    }

    private void AutoDuckCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.AutoDuckOnCall = AutoDuckCheck.IsChecked == true;
        if (!_settings.Settings.AutoDuckOnCall) RestoreDuckedVolumes();
        _settings.SaveSettings();
        StatusText.Text = _settings.Settings.AutoDuckOnCall ? "Modo Call ativado." : "Modo Call desativado.";
    }

    private void SyncZefirCheck_Click(object sender, RoutedEventArgs e)
    {
        _settings.Settings.SyncWithZefir = SyncZefirCheck.IsChecked == true;
        if (!_settings.Settings.SyncWithZefir) RestoreZefirDuckedVolumes();
        _settings.SaveSettings();
        StatusText.Text = _settings.Settings.SyncWithZefir
            ? "Sincronização com Zefir ativada (opcional)."
            : "Sincronização com Zefir desativada.";
    }

    private void AutostartCheck_Click(object sender, RoutedEventArgs e)
    {
        bool desired = AutostartCheck.IsChecked == true;
        if (!WindowsThemeService.SetAutostart(desired))
        {
            AutostartCheck.IsChecked = WindowsThemeService.IsAutostartEnabled();
            StatusText.Text = "Erro ao alterar autostart.";
        }
        else
        {
            StatusText.Text = desired ? "Iniciar com Windows ativado." : "Autostart desativado.";
        }
    }

    private void ToggleAutostartFromTray()
    {
        bool newVal = !WindowsThemeService.IsAutostartEnabled();
        if (WindowsThemeService.SetAutostart(newVal))
            AutostartCheck.IsChecked = newVal;
    }

    private void PinCheck_Click(object sender, RoutedEventArgs e)
    {
        _pinned = PinCheck.IsChecked == true;
        StatusText.Text = _pinned ? "Painel fixado." : "Oculta ao clicar fora.";
    }

    // ------------------------------------------------------------------
    // Atalhos Globais
    // ------------------------------------------------------------------
    private void OpenHotkeyBtn_Click(object sender, RoutedEventArgs e) => StartRecordingHotkey(HotkeyService.OpenHotkeyId);
    private void MicHotkeyBtn_Click(object sender, RoutedEventArgs e) => StartRecordingHotkey(HotkeyService.MicMuteHotkeyId);
    private void CycleOutputHotkeyBtn_Click(object sender, RoutedEventArgs e) => StartRecordingHotkey(HotkeyService.CycleOutputHotkeyId);

    private Button GetHotkeyButton(int id) => id switch
    {
        HotkeyService.OpenHotkeyId => OpenHotkeyBtn,
        HotkeyService.MicMuteHotkeyId => MicHotkeyBtn,
        _ => CycleOutputHotkeyBtn
    };

    private Action GetHotkeyCallback(int id) => id switch
    {
        HotkeyService.OpenHotkeyId => () => Dispatcher.Invoke(ToggleFlyout),
        HotkeyService.MicMuteHotkeyId => () => Dispatcher.Invoke(ToggleGlobalMicMute),
        _ => () => Dispatcher.Invoke(CycleOutputDevice)
    };

    private void StartRecordingHotkey(int hotkeyId)
    {
        if (_recordingHotkeyId == hotkeyId)
        {
            CancelRecordHotkey();
            return;
        }
        if (_recordingHotkeyId != 0) CancelRecordHotkey();

        _hotkey.Unregister(hotkeyId);
        _recordingHotkeyId = hotkeyId;
        var btn = GetHotkeyButton(hotkeyId);
        btn.Content = "Pressione a tecla...";
        btn.Background = CreateFrozenBrush(_theme.Accent);
        btn.Foreground = AccentForegroundBrush();
        StatusText.Text = "Pressione 1 botão especial ou combinação (Esc cancela).";
    }

    private void CancelRecordHotkey()
    {
        if (_recordingHotkeyId == 0) return;
        int id = _recordingHotkeyId;
        _recordingHotkeyId = 0;

        string prev = id switch
        {
            HotkeyService.OpenHotkeyId => _settings.Settings.Hotkey,
            HotkeyService.MicMuteHotkeyId => _settings.Settings.MicMuteHotkey,
            _ => _settings.Settings.CycleOutputHotkey
        };
        if (!string.IsNullOrEmpty(prev))
            _hotkey.Register(id, prev, GetHotkeyCallback(id));

        RefreshHotkeyButtons();
    }

    private void ClearOpenHotkeyBtn_Click(object sender, RoutedEventArgs e)
    {
        _recordingHotkeyId = 0;
        _hotkey.Unregister(HotkeyService.OpenHotkeyId);
        _settings.Settings.Hotkey = "";
        _settings.SaveSettings();
        RefreshHotkeyButtons();
        StatusText.Text = "Atalho de abrir desativado.";
    }

    private void ClearMicHotkeyBtn_Click(object sender, RoutedEventArgs e)
    {
        _recordingHotkeyId = 0;
        _hotkey.Unregister(HotkeyService.MicMuteHotkeyId);
        _settings.Settings.MicMuteHotkey = "";
        _settings.SaveSettings();
        RefreshHotkeyButtons();
        StatusText.Text = "Atalho de microfone desativado.";
    }

    private void ClearCycleOutputHotkeyBtn_Click(object sender, RoutedEventArgs e)
    {
        _recordingHotkeyId = 0;
        _hotkey.Unregister(HotkeyService.CycleOutputHotkeyId);
        _settings.Settings.CycleOutputHotkey = "";
        _settings.SaveSettings();
        RefreshHotkeyButtons();
        StatusText.Text = "Atalho de troca de saída desativado.";
    }

    private void OnWindowKeyDown(object sender, KeyEventArgs e)
    {
        Key key = e.Key == Key.System ? e.SystemKey : e.Key;

        if (_recordingHotkeyId == 0)
        {
            if (key == Key.Escape)
            {
                if (_confirmOpen) CloseConfirmOverlay();
                else if (_settingsOpen) SwitchToMixerView();
                else HideFlyout();
                e.Handled = true;
            }
            return;
        }

        e.Handled = true;
        if (key == Key.Escape)
        {
            CancelRecordHotkey();
            StatusText.Text = "Gravação cancelada.";
            return;
        }

        if (key is Key.LeftCtrl or Key.RightCtrl or Key.LeftAlt or Key.RightAlt
            or Key.LeftShift or Key.RightShift or Key.LWin or Key.RWin)
        {
            return;
        }

        var mods = new List<string>();
        if (Keyboard.Modifiers.HasFlag(ModifierKeys.Control)) mods.Add("Ctrl");
        if (Keyboard.Modifiers.HasFlag(ModifierKeys.Alt)) mods.Add("Alt");
        if (Keyboard.Modifiers.HasFlag(ModifierKeys.Shift)) mods.Add("Shift");

        string keyName = key.ToString();
        if (keyName.Length == 2 && keyName[0] == 'D' && char.IsDigit(keyName[1]))
            keyName = keyName[1].ToString();

        int vk = KeyInterop.VirtualKeyFromKey(key);
        if (key == Key.None && vk > 0)
            keyName = $"VK_0x{vk:X2}";

        mods.Add(keyName);
        string combo = string.Join("+", mods);

        int id = _recordingHotkeyId;
        _recordingHotkeyId = 0;
        Action callback = GetHotkeyCallback(id);

        var (ok, msg) = _hotkey.Register(id, combo, callback);
        if (ok)
        {
            string saved = _hotkey.GetHotkeyLabel(id);
            if (id == HotkeyService.OpenHotkeyId) _settings.Settings.Hotkey = saved;
            else if (id == HotkeyService.MicMuteHotkeyId) _settings.Settings.MicMuteHotkey = saved;
            else _settings.Settings.CycleOutputHotkey = saved;
            _settings.SaveSettings();
            StatusText.Text = $"✓ Salvo: {saved}";
            _osd.ShowNotification("\uE765", $"Atalho salvo: {saved}", null, OsdTone.Success);
        }
        else
        {
            string prev = id switch
            {
                HotkeyService.OpenHotkeyId => _settings.Settings.Hotkey,
                HotkeyService.MicMuteHotkeyId => _settings.Settings.MicMuteHotkey,
                _ => _settings.Settings.CycleOutputHotkey
            };
            if (!string.IsNullOrEmpty(prev)) _hotkey.Register(id, prev, callback);
            StatusText.Text = msg;
        }
        RefreshHotkeyButtons();
    }

    private void RefreshHotkeyButtons()
    {
        string openLbl = _hotkey.GetHotkeyLabel(HotkeyService.OpenHotkeyId);
        OpenHotkeyBtn.Background = SubtleButtonBrush;
        OpenHotkeyBtn.Foreground = PrimaryTextBrush;
        OpenHotkeyBtn.Content = string.IsNullOrEmpty(openLbl) ? "Clique para definir" : openLbl;

        string micLbl = _hotkey.GetHotkeyLabel(HotkeyService.MicMuteHotkeyId);
        MicHotkeyBtn.Background = SubtleButtonBrush;
        MicHotkeyBtn.Foreground = PrimaryTextBrush;
        MicHotkeyBtn.Content = string.IsNullOrEmpty(micLbl) ? "Clique para definir" : micLbl;

        string cycleLbl = _hotkey.GetHotkeyLabel(HotkeyService.CycleOutputHotkeyId);
        CycleOutputHotkeyBtn.Background = SubtleButtonBrush;
        CycleOutputHotkeyBtn.Foreground = PrimaryTextBrush;
        CycleOutputHotkeyBtn.Content = string.IsNullOrEmpty(cycleLbl) ? "Clique para definir" : cycleLbl;
        AutoAudioShortcutBtn.Content = string.IsNullOrEmpty(cycleLbl)
            ? "Atalho Fone ↔ Caixa: definir"
            : $"Atalho Fone ↔ Caixa: {cycleLbl}";
    }

    // ------------------------------------------------------------------
    // Instalação & Desinstalação no Windows (Menu Iniciar + Painel de Controle)
    // ------------------------------------------------------------------
    private void UpdateInstallStatusUi()
    {
        var st = InstallationService.GetInstallStatus();
        if (st.IsInstalled)
        {
            InstallModeBadgeText.Text = st.IsInnoSetup ? "Instalado (Setup)" : "Instalado";
            InstallModeBadgeText.Foreground = EmeraldBrush;
            InstallStatusDetailText.Text = $"Registrado no Menu Iniciar e Painel de Controle ({st.InstallDir}).";

            InstallWindowsBtn.Content = "Recriar Atalhos";
            InstallWindowsBtn.Background = SubtleButtonBrush;
            InstallWindowsBtn.Foreground = PrimaryTextBrush;
            InstallWindowsBtn.BorderThickness = new Thickness(1);

            UninstallWindowsBtn.Content = "Desinstalar Mixers";
            UninstallWindowsBtn.Foreground = AmberBrush;
        }
        else
        {
            InstallModeBadgeText.Text = "Modo Portátil";
            InstallModeBadgeText.Foreground = MutedTextBrush;
            InstallStatusDetailText.Text = "Instale no Menu Iniciar, Área de Trabalho e Painel de Controle (Programas e Recursos) sem precisar de Admin.";

            InstallWindowsBtn.Content = "Instalar no Windows";
            InstallWindowsBtn.Background = CreateFrozenBrush(_theme.Accent);
            InstallWindowsBtn.Foreground = AccentForegroundBrush();
            InstallWindowsBtn.BorderThickness = new Thickness(0);

            UninstallWindowsBtn.Content = st.HasDesktopShortcut ? "Atualizar Atalhos" : "Atalho Área Trab.";
            UninstallWindowsBtn.Foreground = PrimaryTextBrush;
        }
    }

    private async void InstallWindowsBtn_Click(object sender, RoutedEventArgs e)
    {
        var st = InstallationService.GetInstallStatus();
        if (st.IsInstalled)
        {
            var (ok, msg) = InstallationService.CreateShortcuts(startMenu: true, desktop: true, exePathOverride: st.InstalledExePath);
            UpdateInstallStatusUi();
            _osd.ShowNotification(ok ? "\uE73E" : "\uE7BA", msg, null, ok ? OsdTone.Success : OsdTone.Warning);
            return;
        }

        InstallWindowsBtn.IsEnabled = false;
        try
        {
            var (ok, msg, shouldRelaunch, installedExe) = await Task.Run(() =>
                InstallationService.InstallFromCurrentExecutable(createDesktopShortcut: true));

            UpdateInstallStatusUi();
            if (ok)
            {
                _osd.ShowNotification("\uE896", "Mixers instalado no Windows!", "Disponível no Menu Iniciar, Área de Trabalho e Painel de Controle", OsdTone.Success);
                if (shouldRelaunch && File.Exists(installedExe))
                {
                    try
                    {
                        Process.Start(new ProcessStartInfo(installedExe, "--install-handoff") { UseShellExecute = true });
                        QuitApplication();
                    }
                    catch { }
                }
            }
            else
            {
                _osd.ShowNotification("\uE7BA", "Falha ao instalar", msg, OsdTone.Warning);
            }
        }
        finally
        {
            InstallWindowsBtn.IsEnabled = true;
        }
    }

    private void UninstallOrShortcutBtn_Click(object sender, RoutedEventArgs e)
    {
        var st = InstallationService.GetInstallStatus();
        if (!st.IsInstalled)
        {
            var (ok, msg) = InstallationService.CreateShortcuts(startMenu: true, desktop: true);
            UpdateInstallStatusUi();
            _osd.ShowNotification(ok ? "\uE73E" : "\uE7BA", msg, null, ok ? OsdTone.Success : OsdTone.Warning);
            return;
        }

        if (st.IsInnoSetup && !string.IsNullOrEmpty(st.InnoUninstallerPath))
        {
            string uninsPath = st.InnoUninstallerPath!;
            ShowConfirmOverlay(
                "Desinstalar Mixers?",
                "Abre o desinstalador oficial do Windows para remover o Mixers, atalhos do Menu Iniciar/Área de Trabalho, inicialização automática e entrada no Painel de Controle.",
                "Desinstalar agora",
                () =>
                {
                    if (InstallationService.LaunchInnoUninstaller(uninsPath))
                        QuitApplication();
                });
            return;
        }

        ShowConfirmOverlay(
            "Desinstalar Mixers?",
            "Remove o Mixers de %LOCALAPPDATA%\\Programs\\Mixers, exclui atalhos do Menu Iniciar e Área de Trabalho, remove inicialização automática, entrada do Painel de Controle e dados salvos.",
            "Desinstalar limpo",
            () =>
            {
                InstallationService.UninstallClean(removeUserData: true);
                QuitApplication();
            });
    }

    private void ShowConfirmOverlay(string title, string body, string confirmLabel, Action onConfirm)
    {
        ConfirmTitleText.Text = title;
        ConfirmBodyText.Text = body;
        ConfirmOkBtn.Content = confirmLabel;
        _pendingConfirmAction = onConfirm;
        _confirmOpen = true;
        ConfirmOverlay.Visibility = Visibility.Visible;
    }

    private void CloseConfirmOverlay()
    {
        _confirmOpen = false;
        _pendingConfirmAction = null;
        ConfirmOverlay.Visibility = Visibility.Collapsed;
    }

    private void ConfirmCancelBtn_Click(object sender, RoutedEventArgs e) => CloseConfirmOverlay();

    private void ConfirmOkBtn_Click(object sender, RoutedEventArgs e)
    {
        var act = _pendingConfirmAction;
        CloseConfirmOverlay();
        act?.Invoke();
    }

    // ------------------------------------------------------------------
    // Auto-Updater via GitHub Releases
    // ------------------------------------------------------------------
    private void CheckUpdatesBtn_Click(object sender, RoutedEventArgs e) => _ = CheckUpdatesAsync(manual: true);

    private async Task CheckUpdatesAsync(bool manual)
    {
        if (_updating) return;
        if (manual)
        {
            if (!_isVisible) ShowFlyout();
            StatusText.Text = "Verificando atualizações...";
        }

        try
        {
            var info = await UpdateService.CheckForUpdateAsync();
            if (info != null)
            {
                _pendingUpdate = info;
                UpdateBannerText.Text = $"Nova versão v{info.Version} disponível!";
                UpdateBanner.Visibility = Visibility.Visible;
                if (_isVisible && !_settingsOpen) PositionBottomRight();
                StatusText.Text = $"v{info.Version} disponível.";
            }
            else if (manual)
            {
                StatusText.Text = $"Atualizado (v{App.AppVersion}).";
            }
        }
        catch (Exception ex)
        {
            if (manual)
            {
                StatusText.Text = $"Erro: {ex.Message}";
                StatusText.ToolTip = ex.Message;
            }
        }
    }

    private async void UpdateNowBtn_Click(object sender, RoutedEventArgs e)
    {
        if (_pendingUpdate == null || _updating) return;
        _updating = true;
        UpdateNowBtn.IsEnabled = false;
        UpdateNowBtn.Content = "Baixando...";

        try
        {
            bool shouldExit = await UpdateService.DownloadAndApplyAsync(
                _pendingUpdate,
                pct => Dispatcher.Invoke(() => UpdateNowBtn.Content = $"{pct}%"));

            if (shouldExit)
            {
                QuitApplication();
            }
            else
            {
                UpdateNowBtn.IsEnabled = true;
                UpdateNowBtn.Content = "Abrir";
            }
        }
        catch (Exception ex)
        {
            UpdateNowBtn.IsEnabled = true;
            UpdateNowBtn.Content = "Atualizar";
            StatusText.Text = $"Erro: {ex.Message}";
            StatusText.ToolTip = ex.Message;
        }
        finally
        {
            _updating = false;
        }
    }
}
