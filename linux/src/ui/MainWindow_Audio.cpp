#include "ui/MainWindow.h"
#include "controls/Icons.h"
#include "services/IconService.h"
#include "services/MediaInfoService.h"

#include <QHBoxLayout>
#include <QMenu>
#include <algorithm>
#include <cmath>

namespace Mixers {

namespace {

const CaseInsensitiveSet& callAppIds() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("discord"), QStringLiteral("discordptb"), QStringLiteral("discordcanary"),
        QStringLiteral("vesktop"), QStringLiteral("armcord"),
        QStringLiteral("ts3client_win64"), QStringLiteral("ts5client_win64"),
        QStringLiteral("ts3client_linux_amd64"), QStringLiteral("ts5client_linux_amd64"),
        QStringLiteral("teamspeak"), QStringLiteral("teams"), QStringLiteral("ms-teams"),
        QStringLiteral("zoom"), QStringLiteral("skype"), QStringLiteral("slack"),
        QStringLiteral("webex"), QStringLiteral("obs")
    };
    return s;
}

const CaseInsensitiveSet& mediaAppIds() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("spotify"), QStringLiteral("vlc"), QStringLiteral("mpv"),
        QStringLiteral("chrome"), QStringLiteral("chromium"), QStringLiteral("msedge"),
        QStringLiteral("firefox"), QStringLiteral("opera"), QStringLiteral("brave"),
        QStringLiteral("zen"), QStringLiteral("librewolf"), QStringLiteral("vivaldi"),
        QStringLiteral("applemusic"), QStringLiteral("tidal")
    };
    return s;
}

CaseInsensitiveSet buildRunningProcessSet(const ProcessSnapshot& snap) {
    CaseInsensitiveSet s;
    for (const auto& [pid, entry] : snap) {
        if (!entry.exeName.isEmpty()) s.insert(entry.exeName);
    }
    return s;
}

void clearLayoutWidgets(QLayout* layout) {
    while (auto* item = layout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        delete item;
    }
}

} // namespace

void MainWindow::onDeviceSwitchClicked() {
    if (m_devicesOpen) {
        closeOutputDevicesPanel();
        positionBottomRight();
        return;
    }

    clearLayoutWidgets(m_outputDevicesLayout);
    const auto devices = m_audio.listOutputDevices();
    if (devices.empty()) {
        auto* empty = new QLabel(QStringLiteral("Nenhuma saída encontrada."), m_outputDevicesBand);
        empty->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 11px; padding: 4px 8px; background: transparent;"));
        m_outputDevicesLayout->addWidget(empty);
    } else {
        for (const auto& dev : devices) {
            auto* btn = new QPushButton(
                dev.isDefault ? (QStringLiteral("✓  ") + dev.name) : (QStringLiteral("    ") + dev.name),
                m_outputDevicesBand);
            btn->setCursor(Qt::PointingHandCursor);
            const QString bg = dev.isDefault ? ThemeService::colorToRgbaCss(m_theme.accentSoft) : QStringLiteral("transparent");
            const QString fg = dev.isDefault ? ThemeService::colorToRgbaCss(m_theme.accentText) : QStringLiteral("#F2F2F5");
            const QString fw = dev.isDefault ? QStringLiteral("600") : QStringLiteral("400");
            btn->setStyleSheet(QStringLiteral(
                "QPushButton { background-color: %1; color: %2; font-size: 11.2px; font-weight: %3; "
                "text-align: left; padding: 6px 9px; border: none; border-radius: 6px; }"
                "QPushButton:hover { background-color: rgba(255,255,255,26); }")
                .arg(bg, fg, fw));
            const QString targetId = dev.deviceId;
            const QString targetName = dev.name;
            connect(btn, &QPushButton::clicked, this, [this, targetId, targetName]() {
                if (handleManualHeaderDeviceSwitch(targetId, targetName)) {
                    m_osd.showNotification(GlyphId::Headset, QStringLiteral("Saída de áudio alterada"), targetName, OsdTone::Audio, QStringLiteral("output"));
                }
                closeOutputDevicesPanel();
                refreshAudioState(true);
                positionBottomRight();
            });
            m_outputDevicesLayout->addWidget(btn);
        }
    }

    m_devicesOpen = true;
    m_outputDevicesBand->show();
    positionBottomRight();
}

void MainWindow::closeOutputDevicesPanel() {
    m_devicesOpen = false;
    if (m_outputDevicesBand) m_outputDevicesBand->hide();
}

void MainWindow::updateMediaPlayPauseGlyph() {
    if (!m_mediaPlayPauseBtn) return;
    m_mediaPlayPauseBtn->setIcon(Icons::glyphIcon(m_isMediaPlaying ? GlyphId::Pause : GlyphId::Play, 12, QColor(242, 242, 245)));
    m_mediaPlayPauseBtn->setToolTip(m_isMediaPlaying ? QStringLiteral("Pausar") : QStringLiteral("Tocar"));
}

void MainWindow::refreshMediaTitle() {
    if (!m_settings.settings().showMediaControls || !m_isVisible) return;
    const auto state = MediaInfoService::getCurrentMediaState();
    m_isMediaPlaying = state.isPlaying;
    updateMediaPlayPauseGlyph();

    if (state.title.trimmed().isEmpty()) {
        m_mediaTitleLabel->hide();
    } else {
        m_mediaTitleLabel->setText(state.title);
        m_mediaTitleLabel->show();
    }
}

void MainWindow::syncSavedStatesToAudioService() {
    const auto& s = m_settings.settings();
    if (!s.rememberAppVolumes) return;
    for (const auto& [appId, vol] : s.savedAppVolumes) {
        std::optional<bool> muted;
        auto it = s.savedAppMutes.find(appId);
        if (it != s.savedAppMutes.end()) muted = it->second;
        m_audio.setDesiredAppState(appId, vol, muted);
    }
    for (const auto& [appId, muted] : s.savedAppMutes) {
        if (s.savedAppVolumes.find(appId) == s.savedAppVolumes.end()) {
            m_audio.setDesiredAppState(appId, std::nullopt, muted);
        }
    }
}

void MainWindow::onAudioSessionsChanged() {
    m_realtimeRefreshTimer.start();
    if (m_settings.settings().autoAudioSwitchOnVoiceCall || m_settings.settings().autoDuckOnCall) {
        m_forceVoiceCallCheck = true;
        m_captureAutoAudioTimer.start();
    }
}

void MainWindow::onOpenWindowsChanged() {
    if (!m_isVisible || !m_settings.settings().showAllOpenApps || m_settings.settings().onlyActiveApps) return;
    if (!m_realtimeRefreshTimer.isActive()) m_realtimeRefreshTimer.start();
}

void MainWindow::onAudioDevicesChanged() {
    m_pendingDevicesRebuild = true;
    m_forceVoiceCallCheck = true;
    m_realtimeRefreshTimer.start();
}

void MainWindow::applySessionPolicies(std::vector<AppSessionInfo>& rawSessions, const CaseInsensitiveSet* openAppIds) {
    CaseInsensitiveSet currentInstances;
    CaseInsensitiveSet currentApps;
    for (const auto& s : rawSessions) {
        currentApps.insert(s.appId);
        for (const QString& inst : s.sessionInstanceIds) currentInstances.insert(inst);
    }

    for (auto it = m_seenSessionInstances.begin(); it != m_seenSessionInstances.end();) {
        if (currentInstances.find(*it) == currentInstances.end()) it = m_seenSessionInstances.erase(it);
        else ++it;
    }

    CaseInsensitiveSet aliveApps = currentApps;
    if (openAppIds) aliveApps.insert(openAppIds->begin(), openAppIds->end());

    for (auto it = m_knownAppIds.begin(); it != m_knownAppIds.end();) {
        if (aliveApps.find(*it) == aliveApps.end()) it = m_knownAppIds.erase(it);
        else ++it;
    }
    for (auto it = m_activeAppOverrides.begin(); it != m_activeAppOverrides.end();) {
        if (aliveApps.find(it->first) == aliveApps.end()) {
            if (!m_settings.settings().rememberAppVolumes) m_audio.clearDesiredAppState(it->first);
            it = m_activeAppOverrides.erase(it);
        } else {
            ++it;
        }
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const auto& cfg = m_settings.settings();

    for (auto& s : rawSessions) {
        if (!s.hasAudioSession) continue;
        if (s.peakLevel > 0.005f) m_lastAppActiveUtc[s.appId] = nowUtc;

        bool hasNewInstance = false;
        for (const QString& inst : s.sessionInstanceIds) {
            if (m_seenSessionInstances.insert(inst).second) hasNewInstance = true;
        }

        if (!s.isSystemSounds && hasNewInstance) {
            if (m_duckedOriginalVolumes.find(s.appId) != m_duckedOriginalVolumes.end()) {
                m_audio.setAppVolume(s.appId, 0.20f);
                s.volume = 0.20f;
            } else if (m_zefirGameModeActive && cfg.syncWithZefir && !s.muted &&
                       mediaAppIds().find(s.appId) != mediaAppIds().end() &&
                       callAppIds().find(s.appId) == callAppIds().end() &&
                       (m_zefirActiveGameId.isEmpty() || s.appId.compare(m_zefirActiveGameId, Qt::CaseInsensitive) != 0)) {
                if (m_zefirDuckedOriginalVolumes.find(s.appId) == m_zefirDuckedOriginalVolumes.end() &&
                    s.volume > m_zefirDuckTargetVol + 0.02f) {
                    m_zefirDuckedOriginalVolumes[s.appId] = s.volume;
                }
                if (m_zefirDuckedOriginalVolumes.find(s.appId) != m_zefirDuckedOriginalVolumes.end()) {
                    m_audio.setAppVolume(s.appId, m_zefirDuckTargetVol);
                    s.volume = m_zefirDuckTargetVol;
                }
            } else if (auto ovIt = m_activeAppOverrides.find(s.appId); ovIt != m_activeAppOverrides.end()) {
                m_audio.setAppVolume(s.appId, ovIt->second.first);
                s.volume = ovIt->second.first;
                m_audio.setAppMute(s.appId, ovIt->second.second);
                s.muted = ovIt->second.second;
            } else if (cfg.rememberAppVolumes) {
                if (auto vIt = cfg.savedAppVolumes.find(s.appId); vIt != cfg.savedAppVolumes.end()) {
                    m_audio.setAppVolume(s.appId, vIt->second);
                    s.volume = vIt->second;
                }
                if (auto mIt = cfg.savedAppMutes.find(s.appId); mIt != cfg.savedAppMutes.end() && mIt->second) {
                    m_audio.setAppMute(s.appId, true);
                    s.muted = true;
                }
            }
        }
        m_knownAppIds.insert(s.appId);
    }
}

void MainWindow::runBackgroundAudioAutomations(bool forceSessionScan) {
    if (m_isBgMonitorRunning || m_shuttingDown) return;
    m_isBgMonitorRunning = true;

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    if (forceSessionScan || !m_lastTrayIconSyncUtc.isValid() || m_lastTrayIconSyncUtc.msecsTo(nowUtc) >= 2000) {
        m_lastTrayIconSyncUtc = nowUtc;
        m_tray->updateIconState(m_audio.getMasterMute(), m_audio.areAllMicsMuted());
    }

    if (m_zefirGameModeActive && m_zefirSenderPid > 0 && !ZefirBridgeService::isProcessAlive(m_zefirSenderPid)) {
        restoreZefirDuckedVolumes();
    }

    const auto& cfg = m_settings.settings();
    const bool needAutoAudio = cfg.autoAudioSwitchOnGame || cfg.autoAudioSwitchOnVoiceCall || !m_autoAudioSwitchedReason.isEmpty();
    const bool needCallCheckForDuck = cfg.autoDuckOnCall && !cfg.autoAudioSwitchOnVoiceCall;
    const bool needSessionScan = cfg.autoDuckOnCall || (forceSessionScan && (cfg.rememberAppVolumes || m_zefirGameModeActive));

    if (!needAutoAudio && !needSessionScan) {
        m_isBgMonitorRunning = false;
        return;
    }

    const auto procSnap = OpenAppsService::captureProcessSnapshot();
    if (needAutoAudio) {
        evaluateAutoAudioSwitch(procSnap);
    } else if (needCallCheckForDuck) {
        const auto runningProcs = buildRunningProcessSet(procSnap);
        QString label;
        const bool active = AutoAudioSwitchService::isVoiceCallActive(
            m_audio, &procSnap, &runningProcs, label, &cfg.watchedVoiceCallProcesses);
        m_lastVoiceCallDetected = active;
        m_lastVoiceCallAppLabel = label;
    }

    if (needSessionScan) {
        std::vector<AppSessionInfo> sessions;
        if (m_isVisible) {
            sessions = m_sessions;
        } else {
            sessions = m_audio.refreshAppSessions(&procSnap);
            applySessionPolicies(sessions, nullptr);
        }

        if (cfg.autoDuckOnCall) {
            bool callActive = m_lastVoiceCallDetected;
            if (!callActive) {
                for (const auto& s : sessions) {
                    if (!s.muted && callAppIds().find(s.appId) != callAppIds().end() && s.peakLevel > 0.02f) {
                        callActive = true;
                        break;
                    }
                }
            }
            if (callActive) {
                m_lastCallSoundUtc = nowUtc;
                for (const auto& s : sessions) {
                    if (mediaAppIds().find(s.appId) == mediaAppIds().end() || s.muted) continue;
                    if (m_duckedOriginalVolumes.find(s.appId) == m_duckedOriginalVolumes.end() && s.volume > 0.22f) {
                        m_duckedOriginalVolumes[s.appId] = s.volume;
                        m_audio.setAppVolume(s.appId, 0.20f);
                    }
                }
            } else if (!m_duckedOriginalVolumes.empty() && m_lastCallSoundUtc.isValid() &&
                       m_lastCallSoundUtc.msecsTo(nowUtc) > 4000) {
                restoreDuckedVolumes();
            }
        } else if (!m_duckedOriginalVolumes.empty()) {
            restoreDuckedVolumes();
        }
    }

    m_isBgMonitorRunning = false;
}

void MainWindow::restoreDuckedVolumes() {
    for (const auto& [appId, origVol] : m_duckedOriginalVolumes) {
        m_audio.setAppVolume(appId, origVol);
    }
    m_duckedOriginalVolumes.clear();
    if (m_isVisible) refreshAudioState(false);
}

void MainWindow::toggleGlobalMicMute() {
    const bool nowMuted = m_audio.toggleAllMicsMute();
    m_tray->updateIconState(m_audio.getMasterMute(), nowMuted);
    m_osd.showNotification(
        nowMuted ? GlyphId::MicMuted : GlyphId::Mic,
        nowMuted ? QStringLiteral("Microfone mutado") : QStringLiteral("Microfone ativo"),
        nowMuted ? QStringLiteral("Todos os microfones silenciados") : QStringLiteral("Captura de voz reativada"),
        nowMuted ? OsdTone::Warning : OsdTone::Success,
        QStringLiteral("mic_mute"));
    if (m_isVisible) refreshAudioState(false);
}

void MainWindow::cycleOutputDevice() {
    toggleConfiguredOrCycleOutputDevice(true);
}

void MainWindow::onTrayWheelVolume(int deltaPct) {
    const int cur = static_cast<int>(std::lround(m_audio.getMasterVolume() * 100.0f));
    const int next = std::clamp(cur + deltaPct, 0, 100);
    m_audio.setMasterVolume(next / 100.0f);
    if (next > 0 && m_audio.getMasterMute()) m_audio.setMasterMute(false);
    m_osd.showMessage(next == 0 ? GlyphId::SpeakerMuted : GlyphId::Speaker,
                      QStringLiteral("Volume: %1%").arg(next),
                      QStringLiteral("master_vol"));
    if (m_isVisible) {
        m_masterSlider->setValue(next);
        m_masterPercentLabel->setText(QString::number(next));
        applyMasterMuteVisual(false);
    }
}

void MainWindow::updateActiveOutputDeviceUi(const QString& name, const QString& deviceId) {
    m_activeOutputName = name.trimmed().isEmpty() ? QStringLiteral("Sem saída de áudio") : name.trimmed();
    m_activeOutputId = deviceId;
    if (!m_deviceSwitchBtn) return;

    const bool isHeadset = AutoAudioSwitchService::isLikelyHeadsetOutput(m_activeOutputId, m_activeOutputName);
    m_deviceSwitchBtn->setIcon(Icons::glyphIcon(isHeadset ? GlyphId::Headset : GlyphId::Speaker, 14, m_theme.accentText));
    m_deviceSwitchBtn->setIconSize(QSize(14, 14));
    m_deviceSwitchBtn->setText(QStringLiteral(" %1  ▾").arg(m_activeOutputName));
    m_deviceSwitchBtn->setToolTip(QStringLiteral("Saída ativa: %1\nClique para trocar o dispositivo").arg(m_activeOutputName));
}

void MainWindow::refreshAudioState(bool forceRebuild) {
    const auto procSnap = OpenAppsService::captureProcessSnapshot();
    const auto& cfg = m_settings.settings();
    const bool includeOpen = cfg.showAllOpenApps && !cfg.onlyActiveApps;

    const auto outDevices = m_audio.listOutputDevices();
    QString activeName = QStringLiteral("Sem saída de áudio");
    QString activeId;
    for (const auto& d : outDevices) {
        if (d.isDefault) {
            activeName = d.name;
            activeId = d.deviceId;
            break;
        }
    }
    if (activeId.isEmpty() && !outDevices.empty()) {
        activeName = outDevices.front().name;
        activeId = outDevices.front().deviceId;
    }
    updateActiveOutputDeviceUi(activeName, activeId);

    const int masterPct = static_cast<int>(std::lround(m_audio.getMasterVolume() * 100.0f));
    const bool masterMuted = m_audio.getMasterMute();
    m_masterSlider->setValue(masterPct);
    m_masterPercentLabel->setText(QString::number(masterPct));
    applyMasterMuteVisual(masterMuted);

    auto rawSessions = m_audio.refreshAppSessions(&procSnap);

    CaseInsensitiveSet openAppIds;
    const CaseInsensitiveSet* openAppIdsPtr = nullptr;
    if (includeOpen) {
        const auto openApps = OpenAppsService::listOpenApps(&procSnap);
        CaseInsensitiveSet existingIds;
        for (const auto& s : rawSessions) existingIds.insert(s.appId);
        for (const auto& oa : openApps) {
            openAppIds.insert(oa.appId);
            if (existingIds.find(oa.appId) != existingIds.end()) continue;

            float vol = 1.0f;
            bool muted = false;
            if (auto ovIt = m_activeAppOverrides.find(oa.appId); ovIt != m_activeAppOverrides.end()) {
                vol = ovIt->second.first;
                muted = ovIt->second.second;
            } else if (cfg.rememberAppVolumes) {
                if (auto vIt = cfg.savedAppVolumes.find(oa.appId); vIt != cfg.savedAppVolumes.end()) vol = std::clamp(vIt->second, 0.0f, 1.0f);
                if (auto mIt = cfg.savedAppMutes.find(oa.appId); mIt != cfg.savedAppMutes.end()) muted = mIt->second;
            }

            AppSessionInfo info;
            info.appId = oa.appId;
            info.displayName = oa.displayName;
            info.exePath = oa.exePath;
            info.iconName = oa.iconName;
            info.volume = vol;
            info.muted = muted;
            info.hasAudioSession = false;
            rawSessions.push_back(std::move(info));
        }
        openAppIdsPtr = &openAppIds;
    }

    applySessionPolicies(rawSessions, openAppIdsPtr);

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    std::vector<AppSessionInfo> newSessions;
    for (const auto& s : rawSessions) {
        if (cfg.containsHidden(s.appId)) continue;
        if (cfg.onlyActiveApps && !cfg.containsPinned(s.appId) && !s.isActive && s.peakLevel <= 0.005f) {
            auto tIt = m_lastAppActiveUtc.find(s.appId);
            if (tIt == m_lastAppActiveUtc.end() || tIt->second.msecsTo(nowUtc) >= 6000) continue;
        }
        newSessions.push_back(s);
    }

    std::sort(newSessions.begin(), newSessions.end(), [&cfg](const AppSessionInfo& a, const AppSessionInfo& b) {
        const bool ap = cfg.containsPinned(a.appId);
        const bool bp = cfg.containsPinned(b.appId);
        if (ap != bp) return ap;
        if (a.isSystemSounds != b.isSystemSounds) return a.isSystemSounds;
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });

    bool appsChanged = forceRebuild || (newSessions.size() != m_sessions.size());
    if (!appsChanged) {
        for (size_t i = 0; i < newSessions.size(); ++i) {
            if (newSessions[i].appId.compare(m_sessions[i].appId, Qt::CaseInsensitive) != 0) {
                appsChanged = true;
                break;
            }
        }
    }
    m_sessions = std::move(newSessions);

    if (appsChanged) buildAppRows();
    else syncAppRows();

    if (cfg.showMediaControls && m_isVisible) {
        refreshMediaTitle();
    }

    auto newMics = m_audio.refreshMicrophones();
    bool micsChanged = forceRebuild || (newMics.size() != m_mics.size());
    if (!micsChanged) {
        for (size_t i = 0; i < newMics.size(); ++i) {
            if (newMics[i].deviceId.compare(m_mics[i].deviceId, Qt::CaseInsensitive) != 0) {
                micsChanged = true;
                break;
            }
        }
    }
    m_mics = std::move(newMics);

    if (micsChanged) buildMicRows();
    else syncMicRows();

    m_tray->updateIconState(masterMuted, m_audio.areAllMicsMuted());

    if ((appsChanged || micsChanged) && m_isVisible && !m_settingsOpen) {
        positionBottomRight();
    }
}

void MainWindow::updateLiveMeters() {
    m_masterSlider->setPeak(m_audio.getMasterPeak(), QColor(255, 255, 255));

    const auto appPeaks = m_audio.getAppPeaks();
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    for (auto& [appId, row] : m_appRows) {
        float p = 0.0f;
        if (!row.session.muted) {
            auto it = appPeaks.find(appId);
            if (it != appPeaks.end()) p = it->second;
        }
        if (p > 0.005f) m_lastAppActiveUtc[appId] = nowUtc;
        row.slider->setPeak(p, QColor(255, 255, 255));
    }

    if (m_settings.settings().micsExpanded) {
        const auto micPeaks = m_audio.getMicPeaks();
        for (auto& [devId, row] : m_micRows) {
            float p = 0.0f;
            if (!row.mic.muted) {
                auto it = micPeaks.find(devId);
                if (it != micPeaks.end()) p = it->second;
            }
            const auto [label, col] = AudioService::classifyMicQuality(p, row.mic.muted);
            row.slider->setPeak(p, col);
            if (row.lastQualityLabel != label) {
                row.lastQualityLabel = label;
                row.iconBtn->setToolTip(QStringLiteral("%1  •  %2").arg(row.mic.name, label));
                if (row.qualityLabel) {
                    row.qualityLabel->setText(label);
                    row.qualityLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9.8px; font-weight: 600; background: transparent;")
                                                        .arg(col.name()));
                }
            }
        }
    }
}

void MainWindow::buildAppRows() {
    clearLayoutWidgets(m_appsLayout);
    m_appRows.clear();

    if (m_sessions.empty()) {
        auto* empty = new QLabel(QStringLiteral("Nenhum aplicativo reproduzindo áudio."), m_appsContainer);
        empty->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 11.5px; padding: 14px 16px; background: transparent;"));
        m_appsLayout->addWidget(empty);
        m_appsLayout->addStretch(1);
        return;
    }

    for (const auto& session : m_sessions) {
        auto* rowWidget = new QWidget(m_appsContainer);
        rowWidget->setFixedHeight(52);
        rowWidget->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(10, 2, 12, 2);
        rowLayout->setSpacing(8);

        const int pct = static_cast<int>(std::lround(session.volume * 100.0f));
        const bool isPinned = m_settings.settings().containsPinned(session.appId);
        const QString baseTip = session.hasAudioSession
            ? (session.displayName + QStringLiteral(" (botão direito para opções)"))
            : (session.displayName + QStringLiteral(" (aguardando áudio — ajuste aplica ao tocar)"));

        auto* iconBtn = new QPushButton(rowWidget);
        iconBtn->setObjectName(QStringLiteral("iconBtn"));
        iconBtn->setFixedSize(36, 36);
        iconBtn->setCursor(Qt::PointingHandCursor);
        iconBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        iconBtn->setToolTip(isPinned ? (QStringLiteral("[Fixado] ") + baseTip) : baseTip);
        updateAppIconButton(iconBtn, session);
        const QString appId = session.appId;
        connect(iconBtn, &QPushButton::clicked, this, [this, appId]() { toggleAppMute(appId); });
        connect(iconBtn, &QPushButton::customContextMenuRequested, this, [this, appId, iconBtn](const QPoint& pt) {
            auto it = m_appRows.find(appId);
            if (it != m_appRows.end()) showAppContextMenu(it->second.session, iconBtn->mapToGlobal(pt));
        });
        rowLayout->addWidget(iconBtn);

        auto* midCol = new QVBoxLayout();
        midCol->setContentsMargins(0, 2, 0, 0);
        midCol->setSpacing(1);

        const QString labelText = isPinned ? (QStringLiteral("★ ") + session.displayName) : session.displayName;
        auto* nameLabel = new QLabel(labelText, rowWidget);
        nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11.2px; font-weight: 500; background: transparent;")
                                     .arg(session.muted ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
        midCol->addWidget(nameLabel);

        auto* slider = new VolumeSliderControl(rowWidget);
        slider->setValue(pct);
        slider->setMuted(session.muted);
        applySliderPalette(slider);
        slider->setPeak(session.muted ? 0.0f : session.peakLevel, QColor(255, 255, 255));
        connect(slider, &VolumeSliderControl::valueChanged, this, [this, appId](int val) {
            onAppSliderChanged(appId, val);
        });
        midCol->addWidget(slider);
        rowLayout->addLayout(midCol, 1);

        auto* pctLabel = new QLabel(QString::number(pct), rowWidget);
        pctLabel->setFixedWidth(36);
        pctLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        pctLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                    .arg(session.muted ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
        rowLayout->addWidget(pctLabel);

        m_appsLayout->addWidget(rowWidget);
        m_appRows[appId] = AppRowWidgets{ session, iconBtn, nameLabel, slider, pctLabel, session.muted, pct };
    }
    m_appsLayout->addStretch(1);
}

void MainWindow::showAppContextMenu(const AppSessionInfo& session, const QPoint& globalPos) {
    const QString appId = session.appId;
    const bool isPinned = m_settings.settings().containsPinned(appId);

    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background-color: #18181D; color: #F2F2F5; border: 1px solid rgba(255,255,255,48); border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 14px; border-radius: 5px; }"
        "QMenu::item:selected { background-color: rgba(255,255,255,28); }"));

    QAction* pinAct = menu.addAction(isPinned ? QStringLiteral("Desafixar do topo") : QStringLiteral("Fixar no topo"));
    QAction* resetAct = menu.addAction(QStringLiteral("Restaurar 100%"));
    QAction* hideAct = menu.addAction(QStringLiteral("Ocultar aplicativo"));

    QHash<QAction*, OutputDeviceInfo> outputActions;
    if (session.hasAudioSession && !session.isSystemSounds) {
        const auto devices = m_audio.listOutputDevices();
        if (!devices.empty()) {
            menu.addSeparator();
            QMenu* outMenu = menu.addMenu(QStringLiteral("Saída de áudio"));
            outMenu->setStyleSheet(menu.styleSheet());
            const QString currentSink = m_audio.getAppOutputSinkName(appId);
            for (const auto& dev : devices) {
                const auto [devSink, devPort] = AudioService::splitEndpointId(dev.deviceId);
                const bool isCurrent = (!currentSink.isEmpty() && devSink == currentSink) &&
                                       (devPort.isEmpty() || dev.isDefault);
                QAction* act = outMenu->addAction(isCurrent ? (QStringLiteral("✓  ") + dev.name) : dev.name);
                outputActions.insert(act, dev);
            }
        }
    }

    QAction* chosen = menu.exec(globalPos);
    if (chosen == pinAct) {
        if (m_settings.settings().pinnedApps.erase(appId) == 0) {
            m_settings.settings().pinnedApps.insert(appId);
        }
        m_settings.saveSettings();
        refreshAudioState(true);
    } else if (chosen == resetAct) {
        m_audio.setAppMute(appId, false);
        m_audio.setAppVolume(appId, 1.0f);
        if (!session.isSystemSounds) {
            m_activeAppOverrides[appId] = { 1.0f, false };
            m_audio.setDesiredAppState(appId, 1.0f, false);
            if (m_settings.settings().rememberAppVolumes) {
                m_settings.settings().savedAppVolumes[appId] = 1.0f;
                m_settings.settings().savedAppMutes[appId] = false;
                scheduleSaveSettings();
            }
        }
        refreshAudioState(false);
    } else if (chosen == hideAct) {
        m_settings.settings().hiddenApps.insert(appId);
        m_settings.saveSettings();
        updateRestoreHiddenButton();
        refreshAudioState(true);
    } else if (auto outIt = outputActions.find(chosen); outIt != outputActions.end()) {
        if (m_audio.moveAppToOutputDevice(appId, outIt.value().deviceId)) {
            m_osd.showNotification(GlyphId::Headset, session.displayName,
                                   QStringLiteral("Saída: ") + outIt.value().name,
                                   OsdTone::Audio, QStringLiteral("app-output"));
            refreshAudioState(true);
        }
    }
}

void MainWindow::updateAppIconButton(QPushButton* btn, const AppSessionInfo& session) {
    if (!btn) return;
    if (session.isSystemSounds) {
        btn->setStyleSheet(QString());
        btn->setText({});
        btn->setIcon(Icons::glyphIcon(session.muted ? GlyphId::SpeakerMuted : GlyphId::Speaker,
                                      18,
                                      session.muted ? QColor(154, 154, 166) : QColor(242, 242, 245)));
        btn->setIconSize(QSize(18, 18));
        return;
    }

    QPixmap pm = IconService::getAppIcon(session.appId, session.exePath, session.iconName, 24);
    if (!pm.isNull()) {
        if (session.muted) {
            QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
            for (int y = 0; y < img.height(); ++y) {
                for (int x = 0; x < img.width(); ++x) {
                    QColor c = img.pixelColor(x, y);
                    c.setAlphaF(c.alphaF() * 0.42);
                    img.setPixelColor(x, y, c);
                }
            }
            pm = QPixmap::fromImage(img);
        }
        btn->setStyleSheet(QString());
        btn->setText({});
        btn->setIcon(QIcon(pm));
        btn->setIconSize(QSize(24, 24));
    } else {
        btn->setIcon(QIcon());
        const QString letter = session.displayName.isEmpty()
            ? QStringLiteral("A")
            : session.displayName.left(1).toUpper();
        btn->setText(letter);
        const QColor bg = session.muted
            ? QColor(m_theme.accent.red(), m_theme.accent.green(), m_theme.accent.blue(), 65)
            : m_theme.accentSoft;
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; border: 1px solid %2; border-radius: 6px; "
            "color: %3; font-size: 11px; font-weight: 600; margin: 5px; }"
            "QPushButton:hover { border-color: rgba(255,255,255,100); }")
            .arg(ThemeService::colorToRgbaCss(bg),
                 ThemeService::colorToRgbaCss(m_theme.accentBorder),
                 ThemeService::colorToRgbaCss(m_theme.accentText)));
    }
}

void MainWindow::syncAppRows() {
    for (const auto& session : m_sessions) {
        auto it = m_appRows.find(session.appId);
        if (it == m_appRows.end()) continue;
        auto& row = it->second;
        const bool audioStateChanged = (row.session.hasAudioSession != session.hasAudioSession);
        row.session = session;
        if (audioStateChanged) {
            const QString baseTip = session.hasAudioSession
                ? (session.displayName + QStringLiteral(" (botão direito para opções)"))
                : (session.displayName + QStringLiteral(" (aguardando áudio — ajuste aplica ao tocar)"));
            row.iconBtn->setToolTip(m_settings.settings().containsPinned(session.appId)
                                        ? (QStringLiteral("[Fixado] ") + baseTip)
                                        : baseTip);
        }
        const int pct = static_cast<int>(std::lround(session.volume * 100.0f));
        if (pct != row.lastVolumePct) {
            row.lastVolumePct = pct;
            row.slider->setValue(pct);
            row.percentLabel->setText(QString::number(pct));
        }
        if (session.muted != row.lastMuted) {
            row.lastMuted = session.muted;
            row.slider->setMuted(session.muted);
            if (row.nameLabel) {
                row.nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11.2px; font-weight: 500; background: transparent;")
                                                 .arg(session.muted ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
            }
            row.percentLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                                .arg(session.muted ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
            updateAppIconButton(row.iconBtn, session);
        }
    }
}

void MainWindow::buildMicRows() {
    clearLayoutWidgets(m_micsLayout);
    m_micRows.clear();

    if (m_mics.empty()) {
        auto* empty = new QLabel(QStringLiteral("Nenhum microfone ativo."), m_micsContainer);
        empty->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 11.2px; padding: 10px 16px; background: transparent;"));
        m_micsLayout->addWidget(empty);
        m_micsLayout->addStretch(1);
        return;
    }

    for (const auto& mic : m_mics) {
        auto* rowWidget = new QWidget(m_micsContainer);
        rowWidget->setFixedHeight(52);
        rowWidget->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(10, 2, 12, 2);
        rowLayout->setSpacing(8);

        const int pct = static_cast<int>(std::lround(mic.volume * 100.0f));
        const auto [label, col] = AudioService::classifyMicQuality(mic.peakLevel, mic.muted);

        auto* iconBtn = new QPushButton(rowWidget);
        iconBtn->setObjectName(QStringLiteral("iconBtn"));
        iconBtn->setFixedSize(36, 36);
        iconBtn->setCursor(Qt::PointingHandCursor);
        iconBtn->setToolTip(QStringLiteral("%1  •  %2").arg(mic.name, label));
        iconBtn->setIcon(Icons::glyphIcon(mic.muted ? GlyphId::MicMuted : GlyphId::Mic,
                                          17,
                                          mic.muted ? QColor(154, 154, 166) : QColor(242, 242, 245)));
        iconBtn->setIconSize(QSize(17, 17));
        const QString devId = mic.deviceId;
        connect(iconBtn, &QPushButton::clicked, this, [this, devId]() { toggleMicMute(devId); });
        rowLayout->addWidget(iconBtn);

        auto* midCol = new QVBoxLayout();
        midCol->setContentsMargins(0, 2, 0, 0);
        midCol->setSpacing(1);

        auto* metaRow = new QHBoxLayout();
        metaRow->setContentsMargins(0, 0, 0, 0);
        metaRow->setSpacing(6);
        auto* nameLabel = new QLabel(mic.name, rowWidget);
        nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 500; background: transparent;")
                                     .arg(mic.muted ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
        auto* qualityLabel = new QLabel(label, rowWidget);
        qualityLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9.8px; font-weight: 600; background: transparent;")
                                        .arg(col.name()));
        metaRow->addWidget(nameLabel, 1);
        metaRow->addWidget(qualityLabel, 0, Qt::AlignRight);
        midCol->addLayout(metaRow);

        auto* slider = new VolumeSliderControl(rowWidget);
        slider->setValue(pct);
        slider->setMuted(mic.muted);
        applySliderPalette(slider);
        slider->setPeak(mic.muted ? 0.0f : mic.peakLevel, col);
        connect(slider, &VolumeSliderControl::valueChanged, this, [this, devId](int val) {
            onMicSliderChanged(devId, val);
        });
        midCol->addWidget(slider);
        rowLayout->addLayout(midCol, 1);

        auto* pctLabel = new QLabel(QString::number(pct), rowWidget);
        pctLabel->setFixedWidth(36);
        pctLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        pctLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                    .arg(mic.muted ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
        rowLayout->addWidget(pctLabel);

        m_micsLayout->addWidget(rowWidget);
        m_micRows[devId] = MicRowWidgets{ mic, iconBtn, nameLabel, qualityLabel, slider, pctLabel, mic.muted, pct, label };
    }
    m_micsLayout->addStretch(1);
}

void MainWindow::syncMicRows() {
    for (const auto& mic : m_mics) {
        auto it = m_micRows.find(mic.deviceId);
        if (it == m_micRows.end()) continue;
        auto& row = it->second;
        row.mic = mic;
        const int pct = static_cast<int>(std::lround(mic.volume * 100.0f));
        if (pct != row.lastVolumePct) {
            row.lastVolumePct = pct;
            row.slider->setValue(pct);
            row.percentLabel->setText(QString::number(pct));
        }
        if (mic.muted != row.lastMuted) {
            row.lastMuted = mic.muted;
            row.slider->setMuted(mic.muted);
            if (row.nameLabel) {
                row.nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 500; background: transparent;")
                                                 .arg(mic.muted ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
            }
            if (row.qualityLabel) {
                const auto [label, col] = AudioService::classifyMicQuality(mic.peakLevel, mic.muted);
                row.lastQualityLabel = label;
                row.qualityLabel->setText(label);
                row.qualityLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9.8px; font-weight: 600; background: transparent;")
                                                    .arg(col.name()));
            }
            row.percentLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                                .arg(mic.muted ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
            row.iconBtn->setIcon(Icons::glyphIcon(mic.muted ? GlyphId::MicMuted : GlyphId::Mic,
                                                  17,
                                                  mic.muted ? QColor(154, 154, 166) : QColor(242, 242, 245)));
        }
    }
}

void MainWindow::applyMasterMuteVisual(bool muted) {
    if (!m_masterMuteBtn) return;
    m_masterMuteBtn->setIcon(Icons::glyphIcon(muted ? GlyphId::SpeakerMuted : GlyphId::Speaker,
                                              19,
                                              muted ? QColor(154, 154, 166) : QColor(242, 242, 245)));
    m_masterMuteBtn->setIconSize(QSize(19, 19));
    m_masterSlider->setMuted(muted);
    m_masterPercentLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 16px; font-weight: 600; background: transparent;")
                                            .arg(muted ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
}

void MainWindow::onMasterSliderChanged(int pct) {
    m_lastSliderEdit = QDateTime::currentDateTimeUtc();
    m_masterPercentLabel->setText(QString::number(pct));
    m_audio.setMasterVolume(pct / 100.0f);
}

void MainWindow::onMasterMuteClicked() {
    const bool newState = !m_audio.getMasterMute();
    m_audio.setMasterMute(newState);
    applyMasterMuteVisual(newState);
    m_tray->updateIconState(newState, m_audio.areAllMicsMuted());
}

void MainWindow::onAppSliderChanged(const QString& appId, int pct) {
    m_lastSliderEdit = QDateTime::currentDateTimeUtc();
    const float scalar = pct / 100.0f;
    auto it = m_appRows.find(appId);
    if (it != m_appRows.end()) {
        auto& row = it->second;
        row.lastVolumePct = pct;
        row.percentLabel->setText(QString::number(pct));
        row.session.volume = scalar;
        if (!row.session.isSystemSounds) {
            m_activeAppOverrides[appId] = { scalar, row.session.muted };
            m_audio.setDesiredAppState(appId, scalar, row.session.muted);
            if (m_settings.settings().rememberAppVolumes) {
                m_settings.settings().savedAppVolumes[appId] = scalar;
                scheduleSaveSettings();
            }
        }
    }
    m_audio.setAppVolume(appId, scalar);
}

void MainWindow::toggleAppMute(const QString& appId) {
    auto it = m_appRows.find(appId);
    if (it == m_appRows.end()) return;
    auto& row = it->second;
    const bool newState = !row.session.muted;
    m_audio.setAppMute(appId, newState);
    row.session.muted = newState;
    row.lastMuted = newState;
    if (!row.session.isSystemSounds) {
        m_activeAppOverrides[appId] = { row.session.volume, newState };
        m_audio.setDesiredAppState(appId, row.session.volume, newState);
        if (m_settings.settings().rememberAppVolumes) {
            m_settings.settings().savedAppMutes[appId] = newState;
            scheduleSaveSettings();
        }
    }
    row.slider->setMuted(newState);
    if (row.nameLabel) {
        row.nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11.2px; font-weight: 500; background: transparent;")
                                         .arg(newState ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
    }
    row.percentLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                        .arg(newState ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
    updateAppIconButton(row.iconBtn, row.session);
}

void MainWindow::onMicSliderChanged(const QString& deviceId, int pct) {
    m_lastSliderEdit = QDateTime::currentDateTimeUtc();
    auto it = m_micRows.find(deviceId);
    if (it != m_micRows.end()) {
        it->second.lastVolumePct = pct;
        it->second.percentLabel->setText(QString::number(pct));
        it->second.mic.volume = pct / 100.0f;
    }
    m_audio.setMicVolume(deviceId, pct / 100.0f);
}

void MainWindow::toggleMicMute(const QString& deviceId) {
    auto it = m_micRows.find(deviceId);
    if (it == m_micRows.end()) return;
    auto& row = it->second;
    const bool newState = !row.mic.muted;
    m_audio.setMicMute(deviceId, newState);
    row.mic.muted = newState;
    row.lastMuted = newState;
    row.slider->setMuted(newState);
    if (row.nameLabel) {
        row.nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 500; background: transparent;")
                                         .arg(newState ? QStringLiteral("#8E8E9A") : QStringLiteral("#EAEAF0")));
    }
    if (row.qualityLabel) {
        const auto [label, col] = AudioService::classifyMicQuality(row.mic.peakLevel, newState);
        row.lastQualityLabel = label;
        row.qualityLabel->setText(label);
        row.qualityLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9.8px; font-weight: 600; background: transparent;")
                                            .arg(col.name()));
    }
    row.percentLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 14.5px; font-weight: 500; background: transparent;")
                                        .arg(newState ? QStringLiteral("#9A9AA6") : QStringLiteral("#F2F2F5")));
    row.iconBtn->setIcon(Icons::glyphIcon(newState ? GlyphId::MicMuted : GlyphId::Mic,
                                          17,
                                          newState ? QColor(154, 154, 166) : QColor(242, 242, 245)));
    m_tray->updateIconState(m_audio.getMasterMute(), m_audio.areAllMicsMuted());
}

void MainWindow::toggleMicsExpanded() {
    m_settings.settings().micsExpanded = !m_settings.settings().micsExpanded;
    m_settings.saveSettings();
    m_audio.setMicPeakMonitoringEnabled(m_settings.settings().micsExpanded);
    if (!m_settings.settings().micsExpanded) stopMicTest();
    updateMicsVisibilityVisual();
    positionBottomRight();
}

void MainWindow::updateMicsVisibilityVisual() {
    const bool exp = m_settings.settings().micsExpanded;
    m_micsListBand->setVisible(exp);
    m_micsChevron->setPixmap(Icons::renderGlyph(exp ? GlyphId::ChevronUp : GlyphId::ChevronDown, 11, QColor(154, 154, 166)));
}

void MainWindow::onMicTestClicked() {
    if (m_audio.isMicTesting()) {
        stopMicTest();
    } else {
        if (!m_settings.settings().micsExpanded) {
            m_settings.settings().micsExpanded = true;
            m_settings.saveSettings();
            m_audio.setMicPeakMonitoringEnabled(true);
            updateMicsVisibilityVisual();
            positionBottomRight();
        }
        if (m_audio.startMicTest()) {
            m_micTestBtn->setText(QStringLiteral("Parar"));
            m_micTestBtn->setStyleSheet(QStringLiteral(
                "background-color: #9E2A44; border: none; border-radius: 7px; color: #FFFFFF; font-size: 10px; font-weight: 600; padding: 2px 9px;"));
        }
    }
}

void MainWindow::stopMicTest() {
    m_audio.stopMicTest();
    if (m_micTestBtn) {
        m_micTestBtn->setText(QStringLiteral("Testar"));
        m_micTestBtn->setStyleSheet(QStringLiteral("font-size: 10px; padding: 2px 9px;"));
    }
}

} // namespace Mixers
