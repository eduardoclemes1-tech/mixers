#pragma once

#include "controls/FlowLayout.h"
#include "controls/OsdWindow.h"
#include "controls/VolumeSliderControl.h"
#include "services/AudioService.h"
#include "services/AutoAudioSwitchService.h"
#include "services/HotkeyService.h"
#include "services/OpenAppsService.h"
#include "services/SettingsService.h"
#include "services/ThemeService.h"
#include "services/TrayService.h"
#include "services/UpdateService.h"
#include "services/ZefirBridgeService.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include <optional>
#include <set>
#include <vector>

namespace Mixers {

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(bool startMinimized, QWidget* parent = nullptr);
    ~MainWindow() override;

    void toggleFlyout();
    void showFlyout();
    void hideFlyout(bool byDeactivate = false);
    void toggleGlobalMicMute();
    void cycleOutputDevice();
    void quitApplication();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    struct AppRowWidgets {
        AppSessionInfo session;
        QPushButton* iconBtn = nullptr;
        QLabel* nameLabel = nullptr;
        VolumeSliderControl* slider = nullptr;
        QLabel* percentLabel = nullptr;
        bool lastMuted = false;
        int lastVolumePct = -1;
    };

    struct MicRowWidgets {
        MicrophoneInfo mic;
        QPushButton* iconBtn = nullptr;
        QLabel* nameLabel = nullptr;
        QLabel* qualityLabel = nullptr;
        VolumeSliderControl* slider = nullptr;
        QLabel* percentLabel = nullptr;
        bool lastMuted = false;
        int lastVolumePct = -1;
        QString lastQualityLabel;
    };

    // Core UI build & theme (MainWindow.cpp)
    void buildUi();
    QWidget* buildMixerView();
    QWidget* buildSettingsView();
    QWidget* buildConfirmOverlay();
    void applyTheme();
    void applySliderPalette(VolumeSliderControl* slider);
    void scheduleSaveSettings();
    void positionBottomRight();
    int computeDesiredHeight() const;
    void updateWindowWatcherState();
    void handleZefirBridgeState(const ZefirBridgeService::BridgeState& state);
    void restoreZefirDuckedVolumes();

    // Audio & Mixer view (MainWindow_Audio.cpp)
    void syncSavedStatesToAudioService();
    void onAudioSessionsChanged();
    void onAudioDevicesChanged();
    void onOpenWindowsChanged();
    void onDeviceSwitchClicked();
    void updateActiveOutputDeviceUi(const QString& name, const QString& deviceId);
    void closeOutputDevicesPanel();
    void updateMediaPlayPauseGlyph();
    void refreshMediaTitle();
    void applySessionPolicies(std::vector<AppSessionInfo>& rawSessions, const CaseInsensitiveSet* openAppIds);
    void runBackgroundAudioAutomations(bool forceSessionScan);
    void restoreDuckedVolumes();
    void onTrayWheelVolume(int deltaPct);
    void refreshAudioState(bool forceRebuild);
    void updateLiveMeters();
    void buildAppRows();
    void syncAppRows();
    void showAppContextMenu(const AppSessionInfo& session, const QPoint& globalPos);
    void updateAppIconButton(QPushButton* btn, const AppSessionInfo& session);
    void buildMicRows();
    void syncMicRows();
    void applyMasterMuteVisual(bool muted);
    void onMasterSliderChanged(int pct);
    void onMasterMuteClicked();
    void onAppSliderChanged(const QString& appId, int pct);
    void toggleAppMute(const QString& appId);
    void onMicSliderChanged(const QString& deviceId, int pct);
    void toggleMicMute(const QString& deviceId);
    void toggleMicsExpanded();
    void updateMicsVisibilityVisual();
    void onMicTestClicked();
    void stopMicTest();

    // Auto Audio Switch (MainWindow_AutoAudio.cpp)
    QWidget* buildAutoAudioCard(QWidget* parent);
    void initializeAutoAudioUi();
    void onCaptureActivityChanged();
    void updateBackgroundMonitorInterval();
    void updateAutoAudioOptionsUi();
    ProfileSwitchResult applyProfileAndVolume(UserSettings& s, bool toHeadset, bool saveSettings = true);
    bool handleManualHeaderDeviceSwitch(const QString& targetId, const QString& targetName);
    bool isAnyAutoAudioDropDownOpen() const;
    void refreshAutoAudioDevicesUi();
    void updateAutoAudioSummaryUi();
    void updateVoiceCallStatusUi();
    void updateBluetoothMicWarningUi();
    void evaluateAutoAudioSwitch(const ProcessSnapshot& procSnap);
    void recordManualOutputSwitch(const QString& targetDeviceId, const QString& targetDeviceName);
    void toggleConfiguredOrCycleOutputDevice(bool allowCycleFallback = true);
    QString getActiveAutoAudioTrigger(const ProcessSnapshot& procSnap, QString& outVoiceAppLabel);
    void renderProcessChips(FlowLayout* layout,
                            QWidget* container,
                            const std::vector<QString>& items,
                            const std::function<QString(const QString&)>& friendlyResolver,
                            const std::function<void(const QString&)>& onRemove);
    void renderWatchedGamesChips();
    void addWatchedGameFromInput();
    void renderWatchedCallsChips();
    void addWatchedCallFromInput();

    // Settings, Hotkeys, Install & Update (MainWindow_Settings.cpp)
    void switchToSettingsView();
    void switchToMixerView(bool instant = false);
    void onOpacityChanged(int pct);
    void updateRestoreHiddenButton();
    void toggleAutostartFromTray();
    QPushButton* getHotkeyButton(int id) const;
    std::function<void()> getHotkeyCallback(int id);
    void startRecordingHotkey(int hotkeyId);
    void cancelRecordHotkey();
    void clearHotkey(int hotkeyId);
    void refreshHotkeyButtons();
    void updateInstallStatusUi();
    void onInstallLinuxClicked();
    void onUninstallOrShortcutClicked();
    void showConfirmOverlay(const QString& title, const QString& body, const QString& confirmLabel, std::function<void()> onConfirm);
    void closeConfirmOverlay();
    void checkUpdates(bool manual);
    void onUpdateNowClicked();

    // Services
    AudioService m_audio;
    SettingsService m_settings;
    HotkeyService m_hotkey;
    ThemeService m_themeService;
    ZefirBridgeService m_zefirBridge;
    UpdateService m_updateService;
    TrayService* m_tray = nullptr;
    WindowEventWatcher m_windowWatcher;
    OsdWindow m_osd;
    FluentThemePalette m_theme;

    // Timers
    QTimer m_sessionTimer;
    QTimer m_meterTimer;
    QTimer m_bgMonitorTimer;
    QTimer m_captureAutoAudioTimer;
    QTimer m_settingsSaveTimer;
    QTimer m_realtimeRefreshTimer;

    // State
    CaseInsensitiveMap<AppRowWidgets> m_appRows;
    CaseInsensitiveMap<MicRowWidgets> m_micRows;
    CaseInsensitiveSet m_seenSessionInstances;
    CaseInsensitiveSet m_knownAppIds;
    CaseInsensitiveMap<std::pair<float, bool>> m_activeAppOverrides;
    CaseInsensitiveMap<QDateTime> m_lastAppActiveUtc;
    CaseInsensitiveMap<float> m_duckedOriginalVolumes;
    CaseInsensitiveMap<float> m_zefirDuckedOriginalVolumes;

    bool m_zefirGameModeActive = false;
    int m_zefirSenderPid = 0;
    float m_zefirDuckTargetVol = 0.20f;
    QString m_zefirActiveGameId;
    QDateTime m_lastCallSoundUtc;
    QDateTime m_lastTrayIconSyncUtc;
    bool m_pendingDevicesRebuild = false;
    bool m_isMediaPlaying = false;

    std::vector<AppSessionInfo> m_sessions;
    std::vector<MicrophoneInfo> m_mics;

    bool m_isVisible = false;
    bool m_isWayland = false;
    bool m_activatedSinceShow = false;
    QDateTime m_lastShownUtc;
    QDateTime m_lastHiddenByDeactivateUtc;
    QPointer<QPropertyAnimation> m_fadeAnim;
    bool m_settingsOpen = false;
    bool m_devicesOpen = false;
    bool m_pinned = false;
    bool m_confirmOpen = false;
    bool m_shuttingDown = false;
    std::function<void()> m_pendingConfirmAction;
    int m_recordingHotkeyId = 0;
    std::optional<UpdateInfo> m_pendingUpdate;
    QDateTime m_lastSliderEdit;
    bool m_isBgMonitorRunning = false;

    // Auto audio state
    bool m_suppressAutoAudioComboEvents = false;
    QString m_autoAudioSwitchedReason;
    bool m_autoAudioRestorable = false;
    QString m_manualAudioOverrideReason;
    std::optional<QDateTime> m_voiceCallEndedUtc;
    bool m_forceVoiceCallCheck = true;
    QDateTime m_lastVoiceCallPollUtc;
    bool m_lastVoiceCallDetected = false;
    QString m_lastVoiceCallAppLabel;
    std::vector<AudioEndpointOption> m_gameOutOptions;
    std::vector<AudioEndpointOption> m_deskOutOptions;
    std::vector<AudioEndpointOption> m_gameMicOptions;
    std::vector<AudioEndpointOption> m_deskMicOptions;

    // Root / Mixer widgets
    QFrame* m_rootBorder = nullptr;
    QStackedWidget* m_viewStack = nullptr;
    QWidget* m_mixerView = nullptr;
    QWidget* m_settingsView = nullptr;
    QWidget* m_confirmOverlay = nullptr;

    QFrame* m_masterBand = nullptr;
    QFrame* m_emblemBox = nullptr;
    QLabel* m_emblemIcon = nullptr;
    QPushButton* m_deviceSwitchBtn = nullptr;
    QString m_activeOutputName = QStringLiteral("Alto-falante");
    QString m_activeOutputId;
    QPushButton* m_settingsBtn = nullptr;
    QPushButton* m_hideBtn = nullptr;
    QPushButton* m_masterMuteBtn = nullptr;
    VolumeSliderControl* m_masterSlider = nullptr;
    QLabel* m_masterPercentLabel = nullptr;
    QFrame* m_mediaBar = nullptr;
    QLabel* m_mediaTitleLabel = nullptr;
    QPushButton* m_mediaPrevBtn = nullptr;
    QPushButton* m_mediaPlayPauseBtn = nullptr;
    QPushButton* m_mediaNextBtn = nullptr;

    QFrame* m_outputDevicesBand = nullptr;
    QVBoxLayout* m_outputDevicesLayout = nullptr;
    QFrame* m_updateBanner = nullptr;
    QLabel* m_updateBannerLabel = nullptr;
    QPushButton* m_updateNowBtn = nullptr;

    QFrame* m_appsListBand = nullptr;
    QWidget* m_appsContainer = nullptr;
    QVBoxLayout* m_appsLayout = nullptr;

    QFrame* m_micsHeaderBand = nullptr;
    QLabel* m_micsHeaderIcon = nullptr;
    QPushButton* m_micTestBtn = nullptr;
    QLabel* m_micsChevron = nullptr;
    QFrame* m_micsListBand = nullptr;
    QWidget* m_micsContainer = nullptr;
    QVBoxLayout* m_micsLayout = nullptr;

    // Settings widgets
    QFrame* m_settingsHeaderBand = nullptr;
    QPushButton* m_backToMixerBtn = nullptr;
    QLabel* m_versionBadgeLabel = nullptr;
    QFrame* m_settingsBodyBand = nullptr;
    QFrame* m_settingsFooterBand = nullptr;
    QLabel* m_statusLabel = nullptr;

    VolumeSliderControl* m_opacitySlider = nullptr;
    QLabel* m_opacityPercentLabel = nullptr;
    QCheckBox* m_transparentGlassCheck = nullptr;
    QCheckBox* m_animationsCheck = nullptr;
    QCheckBox* m_showOsdCheck = nullptr;
    QCheckBox* m_showInTaskbarCheck = nullptr;
    QCheckBox* m_autostartCheck = nullptr;
    QCheckBox* m_pinCheck = nullptr;

    // Auto audio card widgets
    QPushButton* m_audioAccordionBtn = nullptr;
    QLabel* m_audioAccordionIcon = nullptr;
    QWidget* m_audioAccordionDot = nullptr;
    QLabel* m_audioAccordionStatusLabel = nullptr;
    QLabel* m_audioAccordionChevron = nullptr;
    QFrame* m_audioAccordionBody = nullptr;
    QLabel* m_currentAudioDeviceLabel = nullptr;
    QPushButton* m_refreshAudioDevicesBtn = nullptr;
    QPushButton* m_quickAudioToggleBtn = nullptr;
    QCheckBox* m_autoAudioGameCheck = nullptr;
    QCheckBox* m_autoAudioCallCheck = nullptr;
    QCheckBox* m_autoAudioOnlyRestoreCheck = nullptr;
    QCheckBox* m_autoAudioRememberVolCheck = nullptr;
    QLabel* m_profileVolumesHintLabel = nullptr;
    QPushButton* m_autoAudioSpeedBtn = nullptr;
    QPushButton* m_autoAudioGraceBtn = nullptr;
    QComboBox* m_gameAudioDeviceCombo = nullptr;
    QComboBox* m_desktopAudioDeviceCombo = nullptr;
    QPushButton* m_toggleMicSwitchRowBtn = nullptr;
    QPushButton* m_toggleWatchedGamesBtn = nullptr;
    QPushButton* m_toggleWatchedCallsBtn = nullptr;
    QPushButton* m_autoAudioShortcutBtn = nullptr;
    QWidget* m_micSwitchRow = nullptr;
    QComboBox* m_gameMicDeviceCombo = nullptr;
    QComboBox* m_desktopMicDeviceCombo = nullptr;
    QWidget* m_watchedGamesRow = nullptr;
    QLineEdit* m_newWatchedGameBox = nullptr;
    QPushButton* m_addWatchedGameBtn = nullptr;
    QPushButton* m_resetWatchedGamesBtn = nullptr;
    QWidget* m_watchedGamesChipsWidget = nullptr;
    FlowLayout* m_watchedGamesChipsLayout = nullptr;
    QWidget* m_watchedCallsRow = nullptr;
    QLineEdit* m_newWatchedCallBox = nullptr;
    QPushButton* m_addWatchedCallBtn = nullptr;
    QPushButton* m_resetWatchedCallsBtn = nullptr;
    QWidget* m_watchedCallsChipsWidget = nullptr;
    FlowLayout* m_watchedCallsChipsLayout = nullptr;
    QLabel* m_audioSwitchHintLabel = nullptr;
    QLabel* m_bluetoothMicWarningLabel = nullptr;
    QLabel* m_voiceCallAudioStatusLabel = nullptr;
    QLabel* m_zefirCoexistHintLabel = nullptr;

    // Audio & Automation card widgets
    QCheckBox* m_mediaControlsCheck = nullptr;
    QCheckBox* m_showAllOpenAppsCheck = nullptr;
    QCheckBox* m_onlyActiveCheck = nullptr;
    QCheckBox* m_rememberVolCheck = nullptr;
    QCheckBox* m_autoDuckCheck = nullptr;
    QCheckBox* m_syncZefirCheck = nullptr;
    QPushButton* m_restoreHiddenBtn = nullptr;

    // Hotkey card widgets
    QPushButton* m_openHotkeyBtn = nullptr;
    QPushButton* m_micHotkeyBtn = nullptr;
    QPushButton* m_cycleOutputHotkeyBtn = nullptr;

    // Install card widgets
    QLabel* m_installIconLabel = nullptr;
    QLabel* m_installModeBadgeLabel = nullptr;
    QLabel* m_installStatusDetailLabel = nullptr;
    QPushButton* m_installLinuxBtn = nullptr;
    QPushButton* m_uninstallLinuxBtn = nullptr;

    // Confirm overlay widgets
    QLabel* m_confirmTitleLabel = nullptr;
    QLabel* m_confirmBodyLabel = nullptr;
    QPushButton* m_confirmOkBtn = nullptr;
};

} // namespace Mixers
