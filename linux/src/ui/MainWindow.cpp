#include "ui/MainWindow.h"
#include "AppLog.h"
#include "controls/Icons.h"
#include "services/InstallationService.h"
#include "services/MediaInfoService.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>
#include <algorithm>
#include <cmath>

namespace Mixers {

namespace {
constexpr int kBaseWindowWidth = 448;
constexpr int kMinWindowWidth = 400;
constexpr int kMaxWindowWidth = 560;
constexpr int kMinWindowHeight = 460;
constexpr int kMaxWindowHeight = 780;
constexpr int kSettingsTargetHeight = 680;
} // namespace

MainWindow::MainWindow(bool startMinimized, QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("MixersMainWindow"));
    setWindowTitle(QStringLiteral("Mixers"));
    setMinimumSize(kMinWindowWidth, kMinWindowHeight);
    setMaximumSize(kMaxWindowWidth, kMaxWindowHeight);
    resize(kBaseWindowWidth, 520);
    setAttribute(Qt::WA_TranslucentBackground);

    m_isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint;
    if (!m_isWayland && !m_settings.settings().showInTaskbar) {
        flags |= Qt::Tool;
    }
    setWindowFlags(flags);

    m_theme = ThemeService::buildPalette(
        ThemeService::getSystemAccentColor(),
        m_settings.settings().transparentGlass);
    setWindowIcon(TrayService::createWindowIcon(m_theme.accent));
    m_osd.setNotificationsEnabled(m_settings.settings().showOsdNotifications);

    m_tray = new TrayService(
        [this]() { toggleFlyout(); },
        [this]() { toggleGlobalMicMute(); },
        [this]() { cycleOutputDevice(); },
        [this]() { toggleAutostartFromTray(); },
        []() { return InstallationService::isAutostartEnabled(); },
        [this]() { checkUpdates(true); },
        [this]() { quitApplication(); },
        [this](int step) { onTrayWheelVolume(step); },
        this);
    m_tray->refreshAccentColors(m_theme.accent);
    m_tray->show();

    buildUi();
    applyTheme();

    // Sync initial settings to widgets
    const auto& s = m_settings.settings();
    m_versionBadgeLabel->setText(QStringLiteral("v%1").arg(QLatin1String(AppVersion)));
    m_statusLabel->setText(QStringLiteral("Mixers v%1").arg(QLatin1String(AppVersion)));
    m_transparentGlassCheck->setChecked(s.transparentGlass);
    m_showInTaskbarCheck->setChecked(s.showInTaskbar);
    m_animationsCheck->setChecked(s.animations);
    m_showOsdCheck->setChecked(s.showOsdNotifications);
    m_mediaControlsCheck->setChecked(s.showMediaControls);
    m_showAllOpenAppsCheck->setChecked(s.showAllOpenApps);
    m_onlyActiveCheck->setChecked(s.onlyActiveApps);
    m_rememberVolCheck->setChecked(s.rememberAppVolumes);
    syncSavedStatesToAudioService();
    m_autoDuckCheck->setChecked(s.autoDuckOnCall);
    m_syncZefirCheck->setChecked(s.syncWithZefir);
    m_autostartCheck->setChecked(InstallationService::isAutostartEnabled());
    m_pinned = s.pinPanel;
    m_pinCheck->setChecked(m_pinned);
    m_mediaBar->setVisible(s.showMediaControls);
    updateRestoreHiddenButton();
    updateInstallStatusUi();

    const int savedAlphaPct = std::clamp(static_cast<int>(std::lround(s.alpha * 100.0)), 65, 100);
    m_opacitySlider->setValue(savedAlphaPct);
    m_opacityPercentLabel->setText(QStringLiteral("%1%").arg(savedAlphaPct));
    connect(m_opacitySlider, &VolumeSliderControl::valueChanged, this, &MainWindow::onOpacityChanged);
    connect(m_masterSlider, &VolumeSliderControl::valueChanged, this, &MainWindow::onMasterSliderChanged);

    // Hotkeys
    m_hotkey.attach();
    m_hotkey.registerHotkey(HotkeyService::OpenHotkeyId, s.hotkey, [this]() { toggleFlyout(); });
    m_hotkey.registerHotkey(HotkeyService::MicMuteHotkeyId, s.micMuteHotkey, [this]() { toggleGlobalMicMute(); });
    m_hotkey.registerHotkey(HotkeyService::CycleOutputHotkeyId, s.cycleOutputHotkey, [this]() { cycleOutputDevice(); });
    refreshHotkeyButtons();

    // Timers
    m_sessionTimer.setInterval(1800);
    connect(&m_sessionTimer, &QTimer::timeout, this, [this]() {
        if (m_isVisible && (!m_lastSliderEdit.isValid() || m_lastSliderEdit.msecsTo(QDateTime::currentDateTimeUtc()) > 600)) {
            refreshAudioState(false);
        }
    });

    m_realtimeRefreshTimer.setSingleShot(true);
    m_realtimeRefreshTimer.setInterval(220);
    connect(&m_realtimeRefreshTimer, &QTimer::timeout, this, [this]() {
        if (m_lastSliderEdit.isValid() && m_lastSliderEdit.msecsTo(QDateTime::currentDateTimeUtc()) <= 350) {
            m_realtimeRefreshTimer.start();
            return;
        }
        const bool rebuildDevices = m_pendingDevicesRebuild;
        m_pendingDevicesRebuild = false;
        if (rebuildDevices) {
            m_audio.markEndpointsDirty();
            m_audio.ensureCaptureEndpointsReady();
            refreshAutoAudioDevicesUi();
        }
        if (m_isVisible) {
            refreshAudioState(rebuildDevices);
        } else {
            runBackgroundAudioAutomations(true);
        }
    });

    connect(&m_audio, &AudioService::sessionsChanged, this, &MainWindow::onAudioSessionsChanged);
    connect(&m_audio, &AudioService::devicesChanged, this, &MainWindow::onAudioDevicesChanged);
    connect(&m_audio, &AudioService::captureActivityChanged, this, &MainWindow::onCaptureActivityChanged);
    connect(&m_windowWatcher, &WindowEventWatcher::appsChanged, this, &MainWindow::onOpenWindowsChanged);

    m_captureAutoAudioTimer.setSingleShot(true);
    m_captureAutoAudioTimer.setInterval(160);
    connect(&m_captureAutoAudioTimer, &QTimer::timeout, this, [this]() {
        runBackgroundAudioAutomations(false);
    });

    m_meterTimer.setInterval(55);
    connect(&m_meterTimer, &QTimer::timeout, this, [this]() {
        if (m_isVisible && !m_settingsOpen) {
            updateLiveMeters();
        }
    });

    m_bgMonitorTimer.setInterval(5000);
    connect(&m_bgMonitorTimer, &QTimer::timeout, this, [this]() {
        runBackgroundAudioAutomations(false);
    });
    m_bgMonitorTimer.start();

    initializeAutoAudioUi();

    m_settingsSaveTimer.setSingleShot(true);
    m_settingsSaveTimer.setInterval(400);
    connect(&m_settingsSaveTimer, &QTimer::timeout, this, [this]() {
        m_settings.saveSettings();
    });

    // Live system accent color sync
    connect(&m_themeService, &ThemeService::accentColorChanged, this, [this](const QColor& c) {
        m_theme = ThemeService::buildPalette(c, m_settings.settings().transparentGlass);
        applyTheme();
    });
    m_themeService.startWatching();

    // Update checker
    connect(&m_updateService, &UpdateService::updateAvailable, this, [this](const UpdateInfo& info) {
        m_pendingUpdate = info;
        m_updateBannerLabel->setText(QStringLiteral("Nova versão v%1 disponível!").arg(info.version));
        m_updateBanner->setVisible(true);
        if (m_isVisible && !m_settingsOpen) positionBottomRight();
        m_statusLabel->setText(QStringLiteral("v%1 disponível.").arg(info.version));
    });
    connect(&m_updateService, &UpdateService::upToDate, this, [this]() {
        m_statusLabel->setText(QStringLiteral("Atualizado (v%1).").arg(QLatin1String(AppVersion)));
    });
    connect(&m_updateService, &UpdateService::checkFailed, this, [this](const QString& err) {
        m_statusLabel->setText(QStringLiteral("Erro: %1").arg(err));
        m_statusLabel->setToolTip(err);
    });

    updateMicsVisibilityVisual();
    if (!startMinimized) {
        refreshAudioState(true);
    } else {
        m_audio.refreshMicrophones();
        m_tray->updateIconState(m_audio.getMasterMute(), m_audio.areAllMicsMuted());
    }

    // Optional Zefir bridge
    connect(&m_zefirBridge, &ZefirBridgeService::stateChanged, this, &MainWindow::handleZefirBridgeState);
    m_zefirBridge.start();
    if (auto initZefir = ZefirBridgeService::readCurrentState(); initZefir && initZefir->gameModeActive) {
        handleZefirBridgeState(*initZefir);
    }

    // Install event filter on self for auto-hide on deactivate
    installEventFilter(this);

    // Extra Wayland safeguard: hide when the application itself loses active focus
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState st) {
        if (st == Qt::ApplicationInactive && !m_pinned && m_activatedSinceShow &&
            m_recordingHotkeyId == 0 && !m_confirmOpen && m_isVisible &&
            !isAnyAutoAudioDropDownOpen()) {
            const qint64 elapsed = m_lastShownUtc.isValid() ? m_lastShownUtc.msecsTo(QDateTime::currentDateTimeUtc()) : 1000;
            if (elapsed > 350) {
                QTimer::singleShot(120, this, [this]() {
                    if (!m_pinned && m_activatedSinceShow && m_recordingHotkeyId == 0 && !m_confirmOpen &&
                        m_isVisible && !isAnyAutoAudioDropDownOpen() && !QApplication::activePopupWidget() &&
                        QGuiApplication::applicationState() != Qt::ApplicationActive && !isActiveWindow()) {
                        hideFlyout(true);
                    }
                });
            }
        }
    });

    if (startMinimized) {
        hide();
        m_isVisible = false;
    }

    QTimer::singleShot(3000, this, [this]() {
        if (!m_shuttingDown) checkUpdates(false);
    });
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_rootBorder = new QFrame(this);
    m_rootBorder->setObjectName(QStringLiteral("rootBorder"));
    outer->addWidget(m_rootBorder);

    auto* rootLayout = new QVBoxLayout(m_rootBorder);
    rootLayout->setContentsMargins(1, 1, 1, 1);
    rootLayout->setSpacing(0);

    m_viewStack = new QStackedWidget(m_rootBorder);
    m_mixerView = buildMixerView();
    m_settingsView = buildSettingsView();
    m_viewStack->addWidget(m_mixerView);
    m_viewStack->addWidget(m_settingsView);
    rootLayout->addWidget(m_viewStack);

    m_confirmOverlay = buildConfirmOverlay();
    m_confirmOverlay->setParent(m_rootBorder);
    m_confirmOverlay->hide();
}

QWidget* MainWindow::buildMixerView() {
    auto* view = new QWidget(this);
    auto* layout = new QVBoxLayout(view);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // ---- MasterBand ----
    m_masterBand = new QFrame(view);
    m_masterBand->setObjectName(QStringLiteral("masterBand"));
    auto* mbLayout = new QVBoxLayout(m_masterBand);
    mbLayout->setContentsMargins(14, 10, 12, 10);
    mbLayout->setSpacing(7);

    // Top row: Emblem + Device Switch + Settings/Hide
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    m_emblemBox = new QFrame(m_masterBand);
    m_emblemBox->setFixedSize(20, 20);
    auto* embLayout = new QHBoxLayout(m_emblemBox);
    embLayout->setContentsMargins(0, 0, 0, 0);
    m_emblemIcon = new QLabel(m_emblemBox);
    m_emblemIcon->setAlignment(Qt::AlignCenter);
    embLayout->addWidget(m_emblemIcon);
    topRow->addWidget(m_emblemBox);

    m_deviceSwitchBtn = new QPushButton(QStringLiteral("Alto-falante  ▾"), m_masterBand);
    m_deviceSwitchBtn->setObjectName(QStringLiteral("devicePillBtn"));
    m_deviceSwitchBtn->setCursor(Qt::PointingHandCursor);
    m_deviceSwitchBtn->setMinimumHeight(28);
    m_deviceSwitchBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_deviceSwitchBtn->setToolTip(QStringLiteral("Clique para trocar o dispositivo de saída"));
    connect(m_deviceSwitchBtn, &QPushButton::clicked, this, &MainWindow::onDeviceSwitchClicked);
    topRow->addWidget(m_deviceSwitchBtn, 1, Qt::AlignLeft);

    m_settingsBtn = new QPushButton(m_masterBand);
    m_settingsBtn->setObjectName(QStringLiteral("iconBtn"));
    m_settingsBtn->setFixedSize(26, 24);
    m_settingsBtn->setCursor(Qt::PointingHandCursor);
    m_settingsBtn->setToolTip(QStringLiteral("Ajustes"));
    connect(m_settingsBtn, &QPushButton::clicked, this, &MainWindow::switchToSettingsView);
    topRow->addWidget(m_settingsBtn);

    m_hideBtn = new QPushButton(m_masterBand);
    m_hideBtn->setObjectName(QStringLiteral("iconBtn"));
    m_hideBtn->setFixedSize(24, 24);
    m_hideBtn->setCursor(Qt::PointingHandCursor);
    m_hideBtn->setToolTip(QStringLiteral("Ocultar (Esc)"));
    connect(m_hideBtn, &QPushButton::clicked, this, [this]() { hideFlyout(false); });
    topRow->addWidget(m_hideBtn);

    mbLayout->addLayout(topRow);

    // Master slider row
    auto* masterRow = new QHBoxLayout();
    masterRow->setSpacing(6);
    m_masterMuteBtn = new QPushButton(m_masterBand);
    m_masterMuteBtn->setObjectName(QStringLiteral("iconBtn"));
    m_masterMuteBtn->setFixedSize(34, 34);
    m_masterMuteBtn->setCursor(Qt::PointingHandCursor);
    connect(m_masterMuteBtn, &QPushButton::clicked, this, &MainWindow::onMasterMuteClicked);
    masterRow->addWidget(m_masterMuteBtn);

    m_masterSlider = new VolumeSliderControl(m_masterBand);
    masterRow->addWidget(m_masterSlider, 1);

    m_masterPercentLabel = new QLabel(QStringLiteral("100"), m_masterBand);
    m_masterPercentLabel->setFixedWidth(36);
    m_masterPercentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_masterPercentLabel->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 16px; font-weight: 600; background: transparent;"));
    masterRow->addWidget(m_masterPercentLabel);
    mbLayout->addLayout(masterRow);

    // MediaBar subcard
    m_mediaBar = new QFrame(m_masterBand);
    m_mediaBar->setObjectName(QStringLiteral("subCard"));
    auto* medLayout = new QVBoxLayout(m_mediaBar);
    medLayout->setContentsMargins(8, 4, 8, 4);
    medLayout->setSpacing(2);
    m_mediaTitleLabel = new QLabel(m_mediaBar);
    m_mediaTitleLabel->setAlignment(Qt::AlignCenter);
    m_mediaTitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_mediaTitleLabel->setStyleSheet(QStringLiteral("color: #B8B8C4; font-size: 10px; background: transparent;"));
    m_mediaTitleLabel->hide();
    medLayout->addWidget(m_mediaTitleLabel);

    auto* medBtns = new QHBoxLayout();
    medBtns->setSpacing(8);
    medBtns->addStretch(1);
    m_mediaPrevBtn = new QPushButton(m_mediaBar);
    m_mediaPrevBtn->setObjectName(QStringLiteral("iconBtn"));
    m_mediaPrevBtn->setFixedSize(30, 22);
    m_mediaPrevBtn->setCursor(Qt::PointingHandCursor);
    m_mediaPrevBtn->setToolTip(QStringLiteral("Faixa anterior"));
    connect(m_mediaPrevBtn, &QPushButton::clicked, this, [this]() {
        MediaInfoService::sendPrevious();
        QTimer::singleShot(350, this, &MainWindow::refreshMediaTitle);
    });
    medBtns->addWidget(m_mediaPrevBtn);

    m_mediaPlayPauseBtn = new QPushButton(m_mediaBar);
    m_mediaPlayPauseBtn->setObjectName(QStringLiteral("iconBtn"));
    m_mediaPlayPauseBtn->setFixedSize(34, 22);
    m_mediaPlayPauseBtn->setCursor(Qt::PointingHandCursor);
    m_mediaPlayPauseBtn->setToolTip(QStringLiteral("Tocar / Pausar"));
    connect(m_mediaPlayPauseBtn, &QPushButton::clicked, this, [this]() {
        MediaInfoService::sendPlayPause();
        m_isMediaPlaying = !m_isMediaPlaying;
        updateMediaPlayPauseGlyph();
        QTimer::singleShot(280, this, &MainWindow::refreshMediaTitle);
    });
    medBtns->addWidget(m_mediaPlayPauseBtn);

    m_mediaNextBtn = new QPushButton(m_mediaBar);
    m_mediaNextBtn->setObjectName(QStringLiteral("iconBtn"));
    m_mediaNextBtn->setFixedSize(30, 22);
    m_mediaNextBtn->setCursor(Qt::PointingHandCursor);
    m_mediaNextBtn->setToolTip(QStringLiteral("Próxima faixa"));
    connect(m_mediaNextBtn, &QPushButton::clicked, this, [this]() {
        MediaInfoService::sendNext();
        QTimer::singleShot(350, this, &MainWindow::refreshMediaTitle);
    });
    medBtns->addWidget(m_mediaNextBtn);
    medBtns->addStretch(1);
    medLayout->addLayout(medBtns);
    mbLayout->addWidget(m_mediaBar);

    layout->addWidget(m_masterBand);

    // ---- OutputDevicesBand (inline dropdown) ----
    m_outputDevicesBand = new QFrame(view);
    m_outputDevicesBand->setObjectName(QStringLiteral("outputDevicesBand"));
    m_outputDevicesLayout = new QVBoxLayout(m_outputDevicesBand);
    m_outputDevicesLayout->setContentsMargins(8, 6, 8, 6);
    m_outputDevicesLayout->setSpacing(2);
    m_outputDevicesBand->hide();
    layout->addWidget(m_outputDevicesBand);

    // ---- UpdateBanner ----
    m_updateBanner = new QFrame(view);
    m_updateBanner->setObjectName(QStringLiteral("updateBanner"));
    auto* ubLayout = new QHBoxLayout(m_updateBanner);
    ubLayout->setContentsMargins(14, 6, 12, 6);
    m_updateBannerLabel = new QLabel(QStringLiteral("Nova versão disponível!"), m_updateBanner);
    m_updateBannerLabel->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 11px; font-weight: 600; background: transparent;"));
    m_updateNowBtn = new QPushButton(QStringLiteral("Atualizar"), m_updateBanner);
    m_updateNowBtn->setObjectName(QStringLiteral("accentBtn"));
    m_updateNowBtn->setCursor(Qt::PointingHandCursor);
    connect(m_updateNowBtn, &QPushButton::clicked, this, &MainWindow::onUpdateNowClicked);
    ubLayout->addWidget(m_updateBannerLabel, 1);
    ubLayout->addWidget(m_updateNowBtn);
    m_updateBanner->hide();
    layout->addWidget(m_updateBanner);

    // ---- AppsListBand ----
    m_appsListBand = new QFrame(view);
    m_appsListBand->setObjectName(QStringLiteral("listBand"));
    auto* appsBandLayout = new QVBoxLayout(m_appsListBand);
    appsBandLayout->setContentsMargins(0, 0, 0, 0);

    auto* appsScroll = new QScrollArea(m_appsListBand);
    appsScroll->setWidgetResizable(true);
    appsScroll->setFrameShape(QFrame::NoFrame);
    appsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    appsScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_appsContainer = new QWidget();
    m_appsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_appsLayout = new QVBoxLayout(m_appsContainer);
    m_appsLayout->setContentsMargins(0, 5, 0, 5);
    m_appsLayout->setSpacing(0);
    m_appsLayout->addStretch(1);
    appsScroll->setWidget(m_appsContainer);
    appsBandLayout->addWidget(appsScroll);
    layout->addWidget(m_appsListBand, 1);

    // ---- MicsHeaderBand ----
    m_micsHeaderBand = new QFrame(view);
    m_micsHeaderBand->setObjectName(QStringLiteral("micsHeaderBand"));
    m_micsHeaderBand->setCursor(Qt::PointingHandCursor);
    m_micsHeaderBand->installEventFilter(this);
    auto* mhLayout = new QHBoxLayout(m_micsHeaderBand);
    mhLayout->setContentsMargins(14, 8, 12, 8);
    mhLayout->setSpacing(7);

    m_micsHeaderIcon = new QLabel(m_micsHeaderBand);
    m_micsHeaderIcon->setStyleSheet(QStringLiteral("background: transparent;"));
    mhLayout->addWidget(m_micsHeaderIcon);

    auto* micsTitle = new QLabel(QStringLiteral("Microfones"), m_micsHeaderBand);
    micsTitle->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 11.8px; font-weight: 600; background: transparent;"));
    mhLayout->addWidget(micsTitle, 1);

    m_micTestBtn = new QPushButton(QStringLiteral("Testar"), m_micsHeaderBand);
    m_micTestBtn->setObjectName(QStringLiteral("pillBtn"));
    m_micTestBtn->setCursor(Qt::PointingHandCursor);
    m_micTestBtn->setStyleSheet(QStringLiteral("font-size: 10px; padding: 2px 9px;"));
    connect(m_micTestBtn, &QPushButton::clicked, this, &MainWindow::onMicTestClicked);
    mhLayout->addWidget(m_micTestBtn);

    m_micsChevron = new QLabel(m_micsHeaderBand);
    m_micsChevron->setStyleSheet(QStringLiteral("background: transparent;"));
    mhLayout->addWidget(m_micsChevron);
    layout->addWidget(m_micsHeaderBand);

    // ---- MicsListBand ----
    m_micsListBand = new QFrame(view);
    m_micsListBand->setObjectName(QStringLiteral("listBand"));
    m_micsListBand->setMaximumHeight(168);
    auto* mlBandLayout = new QVBoxLayout(m_micsListBand);
    mlBandLayout->setContentsMargins(0, 3, 0, 6);
    auto* micsScroll = new QScrollArea(m_micsListBand);
    micsScroll->setWidgetResizable(true);
    micsScroll->setFrameShape(QFrame::NoFrame);
    micsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    micsScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_micsContainer = new QWidget();
    m_micsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_micsLayout = new QVBoxLayout(m_micsContainer);
    m_micsLayout->setContentsMargins(0, 0, 0, 0);
    m_micsLayout->setSpacing(0);
    m_micsLayout->addStretch(1);
    micsScroll->setWidget(m_micsContainer);
    mlBandLayout->addWidget(micsScroll);
    layout->addWidget(m_micsListBand);

    return view;
}

void MainWindow::applyTheme() {
    const QString accent = ThemeService::colorToRgbaCss(m_theme.accent);
    const QString accentHover = ThemeService::colorToRgbaCss(m_theme.accentHover);
    const QString accentSoft = ThemeService::colorToRgbaCss(m_theme.accentSoft);
    const QString accentBorder = ThemeService::colorToRgbaCss(m_theme.accentBorder);
    const QString accentText = ThemeService::colorToRgbaCss(m_theme.accentText);
    const QString accentOnFill = ThemeService::colorToRgbaCss(m_theme.accentOnFill);
    const QString headerBand = ThemeService::colorToRgbaCss(m_theme.headerBand);
    const QString listBand = ThemeService::colorToRgbaCss(m_theme.listBand);
    const QString cardBg = ThemeService::colorToRgbaCss(m_theme.cardBg);
    const QString subCardBg = ThemeService::colorToRgbaCss(m_theme.cardSubBg);
    const QString panelBorder = ThemeService::colorToRgbaCss(m_theme.panelBorder);
    const QString cardBorder = ThemeService::colorToRgbaCss(m_theme.cardBorder);

    const QString qss = QStringLiteral(
        "QFrame#rootBorder { background: transparent; border: 1px solid %1; }"
        "QFrame#masterBand { background-color: %2; border: none; border-bottom: 1px solid rgba(255,255,255,24); }"
        "QFrame#micsHeaderBand { background-color: %2; border: none; border-top: 1px solid rgba(255,255,255,24); }"
        "QFrame#settingsHeaderBand { background-color: %2; border: none; border-bottom: 1px solid rgba(255,255,255,24); }"
        "QFrame#settingsFooterBand { background-color: %2; border: none; border-top: 1px solid rgba(255,255,255,24); }"
        "QFrame#listBand { background-color: %3; border: none; }"
        "QFrame#outputDevicesBand { background-color: %5; border: none; border-bottom: 1px solid rgba(255,255,255,34); }"
        "QFrame#updateBanner { background-color: %8; border: none; border-bottom: 1px solid %9; }"
        "QFrame#card { background-color: %4; border: 1px solid %6; border-radius: 10px; }"
        "QFrame#subCard { background-color: %5; border: 1px solid %6; border-radius: 8px; }"
        "QPushButton#iconBtn { background: transparent; border: none; border-radius: 6px; color: #F2F2F5; }"
        "QPushButton#iconBtn:hover { background-color: rgba(255,255,255,26); }"
        "QPushButton#iconBtn:pressed { background-color: rgba(255,255,255,42); }"
        "QPushButton#devicePillBtn { background-color: rgba(255,255,255,14); border: 1px solid rgba(255,255,255,28); border-radius: 7px; color: #F2F2F5; font-size: 12.5px; font-weight: 600; padding: 4px 10px; text-align: left; }"
        "QPushButton#devicePillBtn:hover { background-color: rgba(255,255,255,26); border-color: %9; }"
        "QPushButton#devicePillBtn:pressed { background-color: rgba(255,255,255,36); }"
        "QPushButton#pillBtn { background-color: rgba(255,255,255,22); border: 1px solid rgba(255,255,255,30); border-radius: 7px; color: #F2F2F5; font-size: 11px; padding: 4px 10px; }"
        "QPushButton#pillBtn:hover { background-color: rgba(255,255,255,34); border-color: rgba(255,255,255,52); }"
        "QPushButton#pillBtn:pressed { background-color: rgba(255,255,255,18); }"
        "QPushButton#pillBtn:disabled { color: rgba(242,242,245,110); }"
        "QPushButton#accentBtn { background-color: %7; border: none; border-radius: 7px; color: %10; font-size: 11px; font-weight: 600; padding: 4px 10px; }"
        "QPushButton#accentBtn:hover { background-color: %11; }"
        "QPushButton#accordionBtn { background: transparent; border: none; border-radius: 10px; text-align: left; }"
        "QPushButton#accordionBtn:hover { background-color: rgba(255,255,255,12); }"
        "QCheckBox { color: #F2F2F5; font-size: 11.2px; spacing: 8px; background: transparent; }"
        "QCheckBox::indicator { width: 15px; height: 15px; border-radius: 4px; border: 1px solid rgba(255,255,255,60); background-color: rgba(255,255,255,14); }"
        "QCheckBox::indicator:checked { background-color: %7; border-color: %7; }"
        "QLineEdit { background-color: rgba(255,255,255,18); border: 1px solid rgba(255,255,255,40); border-radius: 6px; color: #F2F2F5; font-size: 10px; padding: 2px 7px; }"
        "QLineEdit:focus { border-color: %9; }"
        "QComboBox { background-color: rgba(255,255,255,20); border: 1px solid rgba(255,255,255,38); border-radius: 6px; color: #F2F2F5; font-size: 10px; padding: 2px 8px; }"
        "QComboBox:hover { background-color: rgba(255,255,255,32); }"
        "QComboBox::drop-down { border: none; width: 18px; }"
        "QComboBox QAbstractItemView { background-color: #18181D; border: 1px solid %9; border-radius: 6px; color: #F2F2F5; selection-background-color: %8; selection-color: %12; outline: none; }"
        "QScrollBar:vertical { width: 5px; background: transparent; margin: 4px 2px 4px 0; }"
        "QScrollBar::handle:vertical { background: rgba(255,255,255,56); border-radius: 2px; min-height: 20px; }"
        "QScrollBar::handle:vertical:hover { background: rgba(255,255,255,104); }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }"
        "QToolTip { background-color: #18181D; color: #F2F2F5; border: 1px solid rgba(255,255,255,48); padding: 4px 6px; border-radius: 4px; }")
        .arg(panelBorder, headerBand, listBand, cardBg, subCardBg, cardBorder,
             accent, accentSoft, accentBorder, accentOnFill, accentHover, accentText);

    setStyleSheet(qss);

    m_emblemBox->setStyleSheet(QStringLiteral(
        "background-color: %1; border: 1px solid %2; border-radius: 5px;")
        .arg(accentSoft, accentBorder));
    m_emblemIcon->setPixmap(Icons::renderGlyph(GlyphId::MixerSliders, 11, m_theme.accentText));
    updateActiveOutputDeviceUi(m_activeOutputName, m_activeOutputId);
    m_settingsBtn->setIcon(Icons::glyphIcon(GlyphId::SettingsGear, 14, QColor(200, 200, 212)));
    m_hideBtn->setIcon(Icons::glyphIcon(GlyphId::ChevronDown, 12, QColor(200, 200, 212)));
    m_mediaPrevBtn->setIcon(Icons::glyphIcon(GlyphId::PrevTrack, 12, QColor(200, 200, 212)));
    m_mediaNextBtn->setIcon(Icons::glyphIcon(GlyphId::NextTrack, 12, QColor(200, 200, 212)));
    updateMediaPlayPauseGlyph();
    m_micsHeaderIcon->setPixmap(Icons::renderGlyph(GlyphId::Mic, 13, m_theme.accentText));
    m_backToMixerBtn->setIcon(Icons::glyphIcon(GlyphId::BackArrow, 14, QColor(242, 242, 245)));
    m_audioAccordionIcon->setPixmap(Icons::renderGlyph(GlyphId::Headset, 14, m_theme.accentText));
    m_refreshAudioDevicesBtn->setIcon(Icons::glyphIcon(GlyphId::Refresh, 12, QColor(242, 242, 245)));
    m_installIconLabel->setPixmap(Icons::renderGlyph(GlyphId::InstallBox, 13, m_theme.accentText));
    applyMasterMuteVisual(m_audio.getMasterMute());
    updateMicsVisibilityVisual();

    applySliderPalette(m_masterSlider);
    applySliderPalette(m_opacitySlider);
    for (auto& [k, row] : m_appRows) applySliderPalette(row.slider);
    for (auto& [k, row] : m_micRows) applySliderPalette(row.slider);

    m_osd.applyTheme(m_theme);
    if (m_tray) m_tray->refreshAccentColors(m_theme.accent);
    setWindowIcon(TrayService::createWindowIcon(m_theme.accent));
    updateInstallStatusUi();
    renderWatchedGamesChips();
    renderWatchedCallsChips();
}

void MainWindow::applySliderPalette(VolumeSliderControl* slider) {
    if (!slider) return;
    slider->applyColors(
        m_theme.accent,
        m_theme.accentHover,
        m_theme.trackUnfilled,
        m_theme.trackMuted,
        m_theme.thumbMuted);
}

void MainWindow::scheduleSaveSettings() {
    m_settingsSaveTimer.start();
}

void MainWindow::positionBottomRight() {
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect area = screen->availableGeometry();
    constexpr int margin = 12;

    const int maxW = qMax(340, area.width() - margin * 2);
    const int minW = qMin(kMinWindowWidth, maxW);
    const int capW = qMin(kMaxWindowWidth, maxW);
    const int preferredW = width() >= minW ? width() : kBaseWindowWidth;
    const int w = std::clamp(preferredW, minW, capW);
    const int maxH = qMin(kMaxWindowHeight, qMax(380, area.height() - margin * 2));
    const int minH = qMin(kMinWindowHeight, maxH);
    const int h = std::clamp(computeDesiredHeight(), minH, maxH);

    setMinimumSize(minW, minH);
    setMaximumSize(capW, maxH);
    resize(w, h);
    move(qMax(area.left() + margin, area.right() - w - margin),
         qMax(area.top() + margin, area.bottom() - h - margin));

    if (m_confirmOverlay && m_rootBorder) {
        m_confirmOverlay->setGeometry(m_rootBorder->rect());
    }
}

int MainWindow::computeDesiredHeight() const {
    if (m_settingsOpen) {
        return kSettingsTargetHeight;
    }

    int h = m_settings.settings().showMediaControls ? 156 : 114;
    if (m_devicesOpen) {
        const int devCount = m_outputDevicesLayout ? qMax(1, m_outputDevicesLayout->count()) : 2;
        h += devCount * 34 + 18;
    }
    if (m_updateBanner->isVisible()) h += 40;

    const int appCount = qMax(1, static_cast<int>(m_sessions.size()));
    h += qMin(appCount, 7) * 52 + 16;

    h += 42;
    if (m_settings.settings().micsExpanded) {
        const int micCount = qMax(1, static_cast<int>(m_mics.size()));
        h += qMin(micCount, 3) * 52 + 12;
    }
    return h;
}

void MainWindow::toggleFlyout() {
    if (!m_isVisible && m_lastHiddenByDeactivateUtc.isValid() &&
        m_lastHiddenByDeactivateUtc.msecsTo(QDateTime::currentDateTimeUtc()) < 300) {
        // Ignore bounce when clicking tray icon while open caused WindowDeactivate just before Trigger
        return;
    }
    if (m_isVisible) hideFlyout(false);
    else showFlyout();
}

void MainWindow::showFlyout() {
    if (m_fadeAnim) {
        m_fadeAnim->stop();
        m_fadeAnim->deleteLater();
        m_fadeAnim = nullptr;
    }
    m_isVisible = true;
    m_activatedSinceShow = false;
    m_lastShownUtc = QDateTime::currentDateTimeUtc();
    closeOutputDevicesPanel();
    closeConfirmOverlay();
    switchToMixerView(true);
    m_audio.setPeakMonitoringEnabled(true);
    m_audio.setMicPeakMonitoringEnabled(m_settings.settings().micsExpanded);
    refreshAudioState(false);
    positionBottomRight();

    setWindowState(windowState() & ~Qt::WindowMinimized);
    const double targetAlpha = std::clamp(m_settings.settings().alpha, 0.65, 1.0);
    if (!m_isWayland && m_settings.settings().animations) {
        setWindowOpacity(0.0);
        show();
        raise();
        activateWindow();
        auto* anim = new QPropertyAnimation(this, "windowOpacity", this);
        m_fadeAnim = anim;
        anim->setDuration(145);
        anim->setStartValue(0.0);
        anim->setEndValue(targetAlpha);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        // On Wayland, avoid starting at opacity 0 / calling setWindowOpacity so the compositor maps reliably
        show();
        raise();
        activateWindow();
    }

    m_sessionTimer.start();
    m_meterTimer.start();
    updateWindowWatcherState();
}

void MainWindow::hideFlyout(bool byDeactivate) {
    if (!m_isVisible) return;
    if (m_fadeAnim) {
        m_fadeAnim->stop();
        m_fadeAnim->deleteLater();
        m_fadeAnim = nullptr;
    }
    m_isVisible = false;
    m_activatedSinceShow = false;
    if (byDeactivate) {
        m_lastHiddenByDeactivateUtc = QDateTime::currentDateTimeUtc();
    }
    cancelRecordHotkey();
    closeOutputDevicesPanel();
    closeConfirmOverlay();
    stopMicTest();
    m_sessionTimer.stop();
    m_meterTimer.stop();
    m_audio.setPeakMonitoringEnabled(false);
    updateWindowWatcherState();

    if (!m_isWayland && m_settings.settings().animations) {
        auto* anim = new QPropertyAnimation(this, "windowOpacity", this);
        m_fadeAnim = anim;
        anim->setDuration(100);
        anim->setStartValue(windowOpacity());
        anim->setEndValue(0.0);
        anim->setEasingCurve(QEasingCurve::InCubic);
        connect(anim, &QPropertyAnimation::finished, this, [this]() {
            if (!m_isVisible) hide();
        });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        hide();
    }
}

void MainWindow::updateWindowWatcherState() {
    if (m_isVisible && m_settings.settings().showAllOpenApps && !m_settings.settings().onlyActiveApps) {
        m_windowWatcher.start();
    } else {
        m_windowWatcher.stop();
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_micsHeaderBand && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            toggleMicsExpanded();
            return true;
        }
    }

    if (watched == this && event->type() == QEvent::WindowActivate) {
        m_activatedSinceShow = true;
    }

    if (watched == this && event->type() == QEvent::WindowDeactivate) {
        const qint64 elapsed = m_lastShownUtc.isValid() ? m_lastShownUtc.msecsTo(QDateTime::currentDateTimeUtc()) : 1000;
        if (!m_pinned && m_activatedSinceShow && elapsed > 350 &&
            m_recordingHotkeyId == 0 && !m_confirmOpen && m_isVisible && !isAnyAutoAudioDropDownOpen()) {
            QTimer::singleShot(120, this, [this]() {
                if (!m_pinned && m_activatedSinceShow && m_recordingHotkeyId == 0 && !m_confirmOpen && m_isVisible &&
                    !isAnyAutoAudioDropDownOpen() && !QApplication::activePopupWidget() &&
                    !isActiveWindow()) {
                    hideFlyout(true);
                }
            });
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
    // Allow dragging from the top header band (handy on Wayland compositors)
    if (event->button() == Qt::LeftButton && event->position().y() < 42 && windowHandle()) {
        windowHandle()->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_confirmOverlay && m_rootBorder) {
        m_confirmOverlay->setGeometry(m_rootBorder->rect());
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!m_shuttingDown) {
        event->ignore();
        hideFlyout();
        return;
    }
    QWidget::closeEvent(event);
}

void MainWindow::handleZefirBridgeState(const ZefirBridgeService::BridgeState& state) {
    if (!m_settings.settings().syncWithZefir) {
        if (!m_zefirDuckedOriginalVolumes.empty()) restoreZefirDuckedVolumes();
        return;
    }

    static const CaseInsensitiveSet callApps = {
        QStringLiteral("discord"), QStringLiteral("discordptb"), QStringLiteral("discordcanary"),
        QStringLiteral("vesktop"), QStringLiteral("armcord"), QStringLiteral("teamspeak"),
        QStringLiteral("ts3client_linux_amd64"), QStringLiteral("ts5client_linux_amd64"),
        QStringLiteral("teams"), QStringLiteral("ms-teams"), QStringLiteral("zoom"),
        QStringLiteral("skype"), QStringLiteral("slack"), QStringLiteral("obs")
    };
    static const CaseInsensitiveSet mediaApps = {
        QStringLiteral("spotify"), QStringLiteral("vlc"), QStringLiteral("mpv"),
        QStringLiteral("chrome"), QStringLiteral("chromium"), QStringLiteral("msedge"),
        QStringLiteral("firefox"), QStringLiteral("opera"), QStringLiteral("brave"),
        QStringLiteral("zen"), QStringLiteral("librewolf"), QStringLiteral("vivaldi")
    };

    if (state.gameModeActive) {
        m_zefirGameModeActive = true;
        m_zefirSenderPid = state.senderPid;
        m_zefirDuckTargetVol = std::clamp(state.duckBackgroundPercent / 100.0f, 0.0f, 1.0f);
        m_zefirActiveGameId = state.activeGameProcess.toLower();

        const auto snap = OpenAppsService::captureProcessSnapshot();
        const auto sessions = m_audio.refreshAppSessions(&snap);
        for (const auto& s : sessions) {
            if (s.isSystemSounds || s.muted) continue;
            if (!m_zefirActiveGameId.isEmpty() && s.appId.compare(m_zefirActiveGameId, Qt::CaseInsensitive) == 0) continue;
            if (callApps.find(s.appId) != callApps.end()) continue;
            if (mediaApps.find(s.appId) == mediaApps.end()) continue;

            if (m_zefirDuckedOriginalVolumes.find(s.appId) == m_zefirDuckedOriginalVolumes.end() &&
                s.volume > m_zefirDuckTargetVol + 0.02f) {
                m_zefirDuckedOriginalVolumes[s.appId] = s.volume;
                m_audio.setAppVolume(s.appId, m_zefirDuckTargetVol);
            }
        }
        if (m_isVisible) refreshAudioState(false);
    } else {
        restoreZefirDuckedVolumes();
    }
}

void MainWindow::restoreZefirDuckedVolumes() {
    m_zefirGameModeActive = false;
    m_zefirSenderPid = 0;
    m_zefirActiveGameId.clear();
    if (m_zefirDuckedOriginalVolumes.empty()) return;

    for (const auto& [appId, origVol] : m_zefirDuckedOriginalVolumes) {
        m_audio.setAppVolume(appId, origVol);
    }
    m_zefirDuckedOriginalVolumes.clear();
    if (m_isVisible) refreshAudioState(false);
}

void MainWindow::quitApplication() {
    if (m_shuttingDown) return;
    m_shuttingDown = true;

    m_windowWatcher.stop();
    m_realtimeRefreshTimer.stop();
    m_captureAutoAudioTimer.stop();
    m_settingsSaveTimer.stop();
    m_bgMonitorTimer.stop();
    m_sessionTimer.stop();
    m_meterTimer.stop();

    if (!m_autoAudioSwitchedReason.isEmpty() &&
        (m_autoAudioRestorable || !m_settings.settings().autoAudioOnlyRestoreIfSwitched) &&
        !m_settings.settings().desktopAudioDeviceId.isEmpty()) {
        applyProfileAndVolume(m_settings.settings(), false, false);
    }
    restoreDuckedVolumes();
    restoreZefirDuckedVolumes();
    m_settings.saveSettings();

    m_zefirBridge.stop();
    m_hotkey.unregisterAll();
    m_osd.close();
    m_audio.setPeakMonitoringEnabled(false);
    m_audio.stopMicTest();
    QApplication::quit();
}

} // namespace Mixers
