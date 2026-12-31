#include "ui/MainWindow.h"
#include "controls/Icons.h"

#include <QAbstractItemView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <algorithm>
#include <cmath>

namespace Mixers {

namespace {

const QString kVoiceCallTriggerKey = QStringLiteral("__voice_call__");

CaseInsensitiveSet buildRunningProcs(const ProcessSnapshot& snap) {
    CaseInsensitiveSet s;
    for (const auto& [pid, entry] : snap) {
        if (!entry.exeName.isEmpty()) s.insert(entry.exeName);
    }
    return s;
}

bool isMatchingDevice(const QString& id, const QString& name, const QString& savedId, const QString& savedName) {
    if (!savedId.isEmpty() && id.compare(savedId, Qt::CaseInsensitive) == 0) return true;
    if (!savedName.isEmpty() && name.compare(savedName, Qt::CaseInsensitive) == 0) return true;
    return false;
}

} // namespace

QWidget* MainWindow::buildAutoAudioCard(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    // Accordion header button
    m_audioAccordionBtn = new QPushButton(card);
    m_audioAccordionBtn->setObjectName(QStringLiteral("accordionBtn"));
    m_audioAccordionBtn->setMinimumHeight(54);
    m_audioAccordionBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_audioAccordionBtn->setCursor(Qt::PointingHandCursor);
    auto* hdrLayout = new QHBoxLayout(m_audioAccordionBtn);
    hdrLayout->setContentsMargins(12, 9, 12, 9);
    hdrLayout->setSpacing(8);

    m_audioAccordionIcon = new QLabel(m_audioAccordionBtn);
    m_audioAccordionIcon->setStyleSheet(QStringLiteral("background: transparent;"));
    hdrLayout->addWidget(m_audioAccordionIcon);

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(1);
    auto* titleLbl = new QLabel(QStringLiteral("Troca Automática de Áudio"), m_audioAccordionBtn);
    titleLbl->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 11.2px; font-weight: 600; background: transparent;"));
    titleCol->addWidget(titleLbl);

    auto* statusRow = new QHBoxLayout();
    statusRow->setSpacing(5);
    m_audioAccordionDot = new QWidget(m_audioAccordionBtn);
    m_audioAccordionDot->setFixedSize(6, 6);
    m_audioAccordionDot->setStyleSheet(QStringLiteral("background-color: #6E6E7A; border-radius: 3px;"));
    m_audioAccordionStatusLabel = new QLabel(QStringLiteral("Inativo · toque para configurar"), m_audioAccordionBtn);
    m_audioAccordionStatusLabel->setWordWrap(true);
    m_audioAccordionStatusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.8px; background: transparent;"));
    statusRow->addWidget(m_audioAccordionDot);
    statusRow->addWidget(m_audioAccordionStatusLabel, 1);
    titleCol->addLayout(statusRow);
    hdrLayout->addLayout(titleCol, 1);

    m_audioAccordionChevron = new QLabel(m_audioAccordionBtn);
    m_audioAccordionChevron->setPixmap(Icons::renderGlyph(GlyphId::ChevronDown, 11, QColor(154, 154, 166)));
    m_audioAccordionChevron->setStyleSheet(QStringLiteral("background: transparent;"));
    hdrLayout->addWidget(m_audioAccordionChevron);

    connect(m_audioAccordionBtn, &QPushButton::clicked, this, [this]() {
        const bool show = !m_audioAccordionBody->isVisible();
        m_audioAccordionBody->setVisible(show);
        m_audioAccordionChevron->setPixmap(Icons::renderGlyph(show ? GlyphId::ChevronUp : GlyphId::ChevronDown, 11, QColor(154, 154, 166)));
        if (show) refreshAutoAudioDevicesUi();
    });
    cardLayout->addWidget(m_audioAccordionBtn);

    // Collapsible body
    m_audioAccordionBody = new QFrame(card);
    m_audioAccordionBody->setStyleSheet(QStringLiteral("QFrame { background: transparent; border: none; border-top: 1px solid rgba(255,255,255,24); }"));
    auto* body = new QVBoxLayout(m_audioAccordionBody);
    body->setContentsMargins(12, 9, 12, 10);
    body->setSpacing(6);

    // Current device + refresh + quick toggle
    auto* curRow = new QHBoxLayout();
    curRow->setSpacing(4);
    m_currentAudioDeviceLabel = new QLabel(QStringLiteral("Saída atual: --"), m_audioAccordionBody);
    m_currentAudioDeviceLabel->setWordWrap(true);
    m_currentAudioDeviceLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_currentAudioDeviceLabel->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 10.2px; font-weight: 600; background: transparent; border: none;"));
    m_refreshAudioDevicesBtn = new QPushButton(m_audioAccordionBody);
    m_refreshAudioDevicesBtn->setObjectName(QStringLiteral("pillBtn"));
    m_refreshAudioDevicesBtn->setFixedSize(24, 22);
    m_refreshAudioDevicesBtn->setCursor(Qt::PointingHandCursor);
    m_refreshAudioDevicesBtn->setToolTip(QStringLiteral("Atualizar lista de dispositivos conectados"));
    connect(m_refreshAudioDevicesBtn, &QPushButton::clicked, this, [this]() {
        refreshAutoAudioDevicesUi();
        m_osd.showMessage(GlyphId::Refresh, QStringLiteral("Dispositivos de áudio atualizados"), QStringLiteral("output"));
    });
    m_quickAudioToggleBtn = new QPushButton(QStringLiteral("Alternar"), m_audioAccordionBody);
    m_quickAudioToggleBtn->setObjectName(QStringLiteral("pillBtn"));
    m_quickAudioToggleBtn->setCursor(Qt::PointingHandCursor);
    m_quickAudioToggleBtn->setStyleSheet(QStringLiteral("font-size: 9.2px; padding: 2px 8px;"));
    connect(m_quickAudioToggleBtn, &QPushButton::clicked, this, [this]() {
        toggleConfiguredOrCycleOutputDevice(false);
    });
    curRow->addWidget(m_currentAudioDeviceLabel, 1);
    curRow->addWidget(m_refreshAudioDevicesBtn);
    curRow->addWidget(m_quickAudioToggleBtn);
    body->addLayout(curRow);

    // Checkboxes
    m_autoAudioGameCheck = new QCheckBox(QStringLiteral("Trocar ao abrir/fechar jogo"), m_audioAccordionBody);
    m_autoAudioCallCheck = new QCheckBox(QStringLiteral("Trocar ao entrar em call (Discord / TS)"), m_audioAccordionBody);
    m_autoAudioOnlyRestoreCheck = new QCheckBox(QStringLiteral("Só voltar p/ caixa se o Mixers trocou"), m_audioAccordionBody);
    m_autoAudioRememberVolCheck = new QCheckBox(QStringLiteral("Lembrar volume separado (Fone / Caixa)"), m_audioAccordionBody);
    m_autoAudioOnlyRestoreCheck->setToolTip(QStringLiteral("Se você já estava usando o fone manualmente antes do jogo/call, o Mixers respeita sua escolha."));
    m_autoAudioRememberVolCheck->setToolTip(QStringLiteral("Salva o volume Master do fone e da caixa separadamente."));
    body->addWidget(m_autoAudioGameCheck);
    body->addWidget(m_autoAudioCallCheck);
    body->addWidget(m_autoAudioOnlyRestoreCheck);
    body->addWidget(m_autoAudioRememberVolCheck);

    m_profileVolumesHintLabel = new QLabel(QStringLiteral("Salvo: Fone -- · Caixa --"), m_audioAccordionBody);
    m_profileVolumesHintLabel->setStyleSheet(QStringLiteral("color: #8E8E9A; font-size: 8.9px; margin-left: 22px; background: transparent; border: none;"));
    m_profileVolumesHintLabel->hide();
    body->addWidget(m_profileVolumesHintLabel);

    connect(m_autoAudioGameCheck, &QCheckBox::clicked, this, [this]() {
        auto& s = m_settings.settings();
        s.autoAudioSwitchOnGame = m_autoAudioGameCheck->isChecked();
        m_manualAudioOverrideReason.clear();
        m_voiceCallEndedUtc.reset();
        if (!s.autoAudioSwitchOnGame && !m_autoAudioSwitchedReason.isEmpty() && m_autoAudioSwitchedReason != kVoiceCallTriggerKey) {
            m_autoAudioSwitchedReason.clear();
            m_autoAudioRestorable = false;
        }
        m_settings.saveSettings();
        updateBackgroundMonitorInterval();
        updateAutoAudioSummaryUi();

        if (s.autoAudioSwitchOnGame && !s.gameAudioDeviceId.isEmpty()) {
            const auto snap = OpenAppsService::captureProcessSnapshot();
            const auto running = buildRunningProcs(snap);
            const QString zefirGame = (s.syncWithZefir && m_zefirGameModeActive) ? m_zefirActiveGameId : QString();
            const QString game = AutoAudioSwitchService::findRunningWatchedGame(running, s.watchedGameProcesses, zefirGame, &snap);
            if (!game.isEmpty()) {
                const bool alreadyOn = AutoAudioSwitchService::isDeviceCurrentlyDefault(m_audio, s.gameAudioDeviceId, s.gameAudioDeviceName, false);
                const auto res = applyProfileAndVolume(s, true);
                if (res.ok) {
                    m_audio.markEndpointsDirty();
                    m_autoAudioSwitchedReason = game;
                    m_autoAudioRestorable = !alreadyOn || !s.autoAudioOnlyRestoreIfSwitched;
                    updateAutoAudioOptionsUi();
                    refreshAutoAudioDevicesUi();
                    if (m_isVisible) refreshAudioState(true);
                    m_osd.showNotification(GlyphId::Headset, QStringLiteral("Troca automática (Jogos) ATIVADA"),
                                           QStringLiteral("Fone ativo agora: %1").arg(res.appliedName), OsdTone::Audio, QStringLiteral("output"));
                    return;
                }
                m_osd.showNotification(GlyphId::Warning, QStringLiteral("Falha ao trocar áudio"), res.message, OsdTone::Warning, QStringLiteral("output"));
                return;
            }
            m_osd.showNotification(GlyphId::Headset, QStringLiteral("Troca automática (Jogos) ATIVADA"),
                                   QStringLiteral("Mudará para %1 ao abrir jogos").arg(s.gameAudioDeviceName), OsdTone::Audio, QStringLiteral("output"));
        } else {
            m_osd.showNotification(GlyphId::Speaker, QStringLiteral("Troca automática (Jogos) DESATIVADA"),
                                   QStringLiteral("Jogos não trocarão mais a saída de áudio"), OsdTone::Warning, QStringLiteral("output"));
        }
    });

    connect(m_autoAudioCallCheck, &QCheckBox::clicked, this, [this]() {
        auto& s = m_settings.settings();
        s.autoAudioSwitchOnVoiceCall = m_autoAudioCallCheck->isChecked();
        m_manualAudioOverrideReason.clear();
        m_voiceCallEndedUtc.reset();
        m_forceVoiceCallCheck = true;

        if (!s.autoAudioSwitchOnVoiceCall) {
            m_lastVoiceCallDetected = false;
            m_lastVoiceCallAppLabel.clear();
            if (m_autoAudioSwitchedReason == kVoiceCallTriggerKey) {
                m_autoAudioSwitchedReason.clear();
                m_autoAudioRestorable = false;
            }
            m_settings.saveSettings();
            updateBackgroundMonitorInterval();
            updateVoiceCallStatusUi();
            m_osd.showNotification(GlyphId::Speaker, QStringLiteral("Troca automática em Calls DESATIVADA"),
                                   QStringLiteral("Discord / Vesktop / TeamSpeak não trocarão o áudio"), OsdTone::Warning, QStringLiteral("output"));
            return;
        }

        m_settings.saveSettings();
        updateBackgroundMonitorInterval();
        const auto snap = OpenAppsService::captureProcessSnapshot();
        const auto running = buildRunningProcs(snap);
        QString label;
        m_lastVoiceCallDetected = AutoAudioSwitchService::isVoiceCallActive(m_audio, &snap, &running, label, &s.watchedVoiceCallProcesses);
        m_lastVoiceCallAppLabel = label;
        updateVoiceCallStatusUi();

        if (m_lastVoiceCallDetected && !s.gameAudioDeviceId.isEmpty()) {
            const bool alreadyOn = AutoAudioSwitchService::isDeviceCurrentlyDefault(m_audio, s.gameAudioDeviceId, s.gameAudioDeviceName, false);
            const auto res = applyProfileAndVolume(s, true);
            if (res.ok) {
                m_audio.markEndpointsDirty();
                m_autoAudioSwitchedReason = kVoiceCallTriggerKey;
                m_autoAudioRestorable = !alreadyOn || !s.autoAudioOnlyRestoreIfSwitched;
                const QString vl = label.isEmpty() ? QStringLiteral("Discord") : label;
                updateAutoAudioOptionsUi();
                refreshAutoAudioDevicesUi();
                if (m_isVisible) refreshAudioState(true);
                m_osd.showNotification(GlyphId::Headset, QStringLiteral("Call no %1 — Fone ativado").arg(vl),
                                       QStringLiteral("Saída: %1").arg(res.appliedName), OsdTone::Audio, QStringLiteral("output"));
                return;
            }
            m_osd.showNotification(GlyphId::Warning, QStringLiteral("Falha ao trocar áudio"), res.message, OsdTone::Warning, QStringLiteral("output"));
            return;
        }
        m_osd.showNotification(GlyphId::Headset, QStringLiteral("Troca automática em Calls ATIVADA"),
                               QStringLiteral("Monitorando Discord / Vesktop / TeamSpeak"), OsdTone::Audio, QStringLiteral("output"));
    });

    connect(m_autoAudioOnlyRestoreCheck, &QCheckBox::clicked, this, [this]() {
        const bool on = m_autoAudioOnlyRestoreCheck->isChecked();
        m_settings.settings().autoAudioOnlyRestoreIfSwitched = on;
        m_settings.saveSettings();
        m_osd.showNotification(GlyphId::Headset,
                               on ? QStringLiteral("Restauração inteligente ATIVADA") : QStringLiteral("Restauração automática sempre ativa"),
                               on ? QStringLiteral("Só volta para a caixa se o Mixers tiver trocado") : QStringLiteral("Sempre volta para a caixa ao fechar jogo/call"),
                               on ? OsdTone::Audio : OsdTone::Warning, QStringLiteral("output"));
    });

    connect(m_autoAudioRememberVolCheck, &QCheckBox::clicked, this, [this]() {
        auto& s = m_settings.settings();
        const bool on = m_autoAudioRememberVolCheck->isChecked();
        s.autoAudioRememberProfileVolume = on;
        if (on) {
            if (auto def = AutoAudioSwitchService::getDefaultPlaybackDevice(m_audio)) {
                const bool onHeadset = !s.gameAudioDeviceId.isEmpty() && def->deviceId.compare(s.gameAudioDeviceId, Qt::CaseInsensitive) == 0;
                if (auto vol = AutoAudioSwitchService::getDeviceMasterVolume(m_audio, def->deviceId, def->name)) {
                    if (onHeadset && s.gameProfileMasterVolume < 0.0f) s.gameProfileMasterVolume = *vol;
                    else if (!onHeadset && s.desktopProfileMasterVolume < 0.0f) s.desktopProfileMasterVolume = *vol;
                }
            }
        }
        m_settings.saveSettings();
        updateAutoAudioOptionsUi();
    });

    // Speed & grace buttons side by side
    auto* optRow = new QHBoxLayout();
    optRow->setSpacing(6);
    auto* speedCol = new QVBoxLayout();
    speedCol->setSpacing(3);
    auto* spLbl = new QLabel(QStringLiteral("Velocidade de resposta"), m_audioAccordionBody);
    spLbl->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9px; background: transparent; border: none;"));
    m_autoAudioSpeedBtn = new QPushButton(QStringLiteral("⚡ Rápido (0,5s)"), m_audioAccordionBody);
    m_autoAudioSpeedBtn->setObjectName(QStringLiteral("pillBtn"));
    m_autoAudioSpeedBtn->setFixedHeight(28);
    m_autoAudioSpeedBtn->setStyleSheet(QStringLiteral("font-size: 10px; padding: 2px 8px;"));
    m_autoAudioSpeedBtn->setCursor(Qt::PointingHandCursor);
    speedCol->addWidget(spLbl);
    speedCol->addWidget(m_autoAudioSpeedBtn);

    auto* graceCol = new QVBoxLayout();
    graceCol->setSpacing(3);
    auto* grLbl = new QLabel(QStringLiteral("Voltar após sair da call"), m_audioAccordionBody);
    grLbl->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9px; background: transparent; border: none;"));
    m_autoAudioGraceBtn = new QPushButton(QStringLiteral("1s"), m_audioAccordionBody);
    m_autoAudioGraceBtn->setObjectName(QStringLiteral("pillBtn"));
    m_autoAudioGraceBtn->setFixedHeight(28);
    m_autoAudioGraceBtn->setStyleSheet(QStringLiteral("font-size: 10px; padding: 2px 8px;"));
    m_autoAudioGraceBtn->setCursor(Qt::PointingHandCursor);
    graceCol->addWidget(grLbl);
    graceCol->addWidget(m_autoAudioGraceBtn);
    optRow->addLayout(speedCol, 1);
    optRow->addLayout(graceCol, 1);
    body->addLayout(optRow);

    connect(m_autoAudioSpeedBtn, &QPushButton::clicked, this, [this]() {
        auto& s = m_settings.settings();
        const QString cur = s.autoAudioResponseMode.toLower();
        s.autoAudioResponseMode = cur == QStringLiteral("fast") ? QStringLiteral("balanced")
                                : cur == QStringLiteral("balanced") ? QStringLiteral("eco")
                                : QStringLiteral("fast");
        m_settings.saveSettings();
        updateBackgroundMonitorInterval();
        updateAutoAudioOptionsUi();
        const QString desc = s.autoAudioResponseMode == QStringLiteral("balanced") ? QStringLiteral("Normal (1,5s)")
                           : s.autoAudioResponseMode == QStringLiteral("eco") ? QStringLiteral("Leve (2,5s)")
                           : QStringLiteral("Rápido (0,5s + eventos)");
        m_osd.showNotification(GlyphId::Headset, QStringLiteral("Velocidade da troca automática"), desc, OsdTone::Audio, QStringLiteral("output"));
    });

    connect(m_autoAudioGraceBtn, &QPushButton::clicked, this, [this]() {
        auto& s = m_settings.settings();
        s.autoAudioCallGraceSeconds = s.autoAudioCallGraceSeconds == 0 ? 1
                                    : s.autoAudioCallGraceSeconds == 1 ? 2
                                    : s.autoAudioCallGraceSeconds == 2 ? 5 : 0;
        m_voiceCallEndedUtc.reset();
        m_settings.saveSettings();
        updateAutoAudioOptionsUi();
        const QString desc = s.autoAudioCallGraceSeconds == 0
            ? QStringLiteral("Volta na hora ao sair da call")
            : QStringLiteral("Aguarda %1s antes de voltar").arg(s.autoAudioCallGraceSeconds);
        m_osd.showNotification(GlyphId::Headset, QStringLiteral("Retorno após call"), desc, OsdTone::Audio, QStringLiteral("output"));
    });

    // Device selectors
    auto addComboRow = [&](const QString& labelText, QComboBox*& combo) {
        auto* r = new QHBoxLayout();
        auto* lbl = new QLabel(labelText, m_audioAccordionBody);
        lbl->setFixedWidth(92);
        lbl->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.4px; background: transparent; border: none;"));
        combo = new QComboBox(m_audioAccordionBody);
        combo->setMinimumHeight(28);
        combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(12);
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
            if (m_suppressAutoAudioComboEvents) return;
            auto& s = m_settings.settings();
            const int gIdx = m_gameAudioDeviceCombo->currentIndex();
            if (gIdx >= 0 && gIdx < static_cast<int>(m_gameOutOptions.size())) {
                s.gameAudioDeviceId = m_gameOutOptions[static_cast<size_t>(gIdx)].deviceId;
                s.gameAudioDeviceName = m_gameOutOptions[static_cast<size_t>(gIdx)].name;
            }
            const int dIdx = m_desktopAudioDeviceCombo->currentIndex();
            if (dIdx >= 0 && dIdx < static_cast<int>(m_deskOutOptions.size())) {
                s.desktopAudioDeviceId = m_deskOutOptions[static_cast<size_t>(dIdx)].deviceId;
                s.desktopAudioDeviceName = m_deskOutOptions[static_cast<size_t>(dIdx)].name;
            }
            const int gmIdx = m_gameMicDeviceCombo->currentIndex();
            if (gmIdx >= 0 && gmIdx < static_cast<int>(m_gameMicOptions.size())) {
                const auto& opt = m_gameMicOptions[static_cast<size_t>(gmIdx)];
                s.gameMicDeviceId = opt.deviceId;
                s.gameMicDeviceName = opt.deviceId.isEmpty() ? QString() : opt.name;
            }
            const int dmIdx = m_desktopMicDeviceCombo->currentIndex();
            if (dmIdx >= 0 && dmIdx < static_cast<int>(m_deskMicOptions.size())) {
                const auto& opt = m_deskMicOptions[static_cast<size_t>(dmIdx)];
                s.desktopMicDeviceId = opt.deviceId;
                s.desktopMicDeviceName = opt.deviceId.isEmpty() ? QString() : opt.name;
            }
            m_manualAudioOverrideReason.clear();
            m_settings.saveSettings();
            updateBluetoothMicWarningUi();
        });
        r->addWidget(lbl);
        r->addWidget(combo, 1);
        return r;
    };

    body->addLayout(addComboRow(QStringLiteral("Fone (Jogo/Call):"), m_gameAudioDeviceCombo));
    body->addLayout(addComboRow(QStringLiteral("Caixa / Padrão:"), m_desktopAudioDeviceCombo));

    // 3 toggle buttons row
    auto* togRow = new QHBoxLayout();
    togRow->setSpacing(4);
    m_toggleMicSwitchRowBtn = new QPushButton(QStringLiteral("Microfone"), m_audioAccordionBody);
    m_toggleWatchedGamesBtn = new QPushButton(QStringLiteral("Jogos (18)"), m_audioAccordionBody);
    m_toggleWatchedCallsBtn = new QPushButton(QStringLiteral("Calls (12)"), m_audioAccordionBody);
    for (auto* b : { m_toggleMicSwitchRowBtn, m_toggleWatchedGamesBtn, m_toggleWatchedCallsBtn }) {
        b->setObjectName(QStringLiteral("pillBtn"));
        b->setFixedHeight(28);
        b->setStyleSheet(QStringLiteral("font-size: 10px; padding: 0 6px;"));
        b->setCursor(Qt::PointingHandCursor);
        togRow->addWidget(b, 1);
    }
    body->addLayout(togRow);

    m_autoAudioShortcutBtn = new QPushButton(QStringLiteral("Atalho Fone ↔ Caixa: definir"), m_audioAccordionBody);
    m_autoAudioShortcutBtn->setObjectName(QStringLiteral("pillBtn"));
    m_autoAudioShortcutBtn->setFixedHeight(28);
    m_autoAudioShortcutBtn->setStyleSheet(QStringLiteral("font-size: 10px; padding: 0 8px;"));
    m_autoAudioShortcutBtn->setCursor(Qt::PointingHandCursor);
    connect(m_autoAudioShortcutBtn, &QPushButton::clicked, this, [this]() {
        startRecordingHotkey(HotkeyService::CycleOutputHotkeyId);
        if (m_cycleOutputHotkeyBtn) m_cycleOutputHotkeyBtn->setFocus();
    });
    body->addWidget(m_autoAudioShortcutBtn);

    // Collapsible Mic Switch Row
    m_micSwitchRow = new QWidget(m_audioAccordionBody);
    auto* micLayout = new QVBoxLayout(m_micSwitchRow);
    micLayout->setContentsMargins(0, 4, 0, 0);
    micLayout->setSpacing(5);
    micLayout->addLayout(addComboRow(QStringLiteral("Mic (Jogo/Call):"), m_gameMicDeviceCombo));
    micLayout->addLayout(addComboRow(QStringLiteral("Mic Padrão:"), m_desktopMicDeviceCombo));
    m_micSwitchRow->hide();
    body->addWidget(m_micSwitchRow);

    connect(m_toggleMicSwitchRowBtn, &QPushButton::clicked, this, [this]() {
        const bool show = !m_micSwitchRow->isVisible();
        m_micSwitchRow->setVisible(show);
        m_toggleMicSwitchRowBtn->setText(show ? QStringLiteral("Ocultar mic") : QStringLiteral("Microfone"));
    });

    // Collapsible Watched Games Row
    m_watchedGamesRow = new QWidget(m_audioAccordionBody);
    auto* wgLayout = new QVBoxLayout(m_watchedGamesRow);
    wgLayout->setContentsMargins(0, 4, 0, 0);
    wgLayout->setSpacing(4);
    auto* wgInputRow = new QHBoxLayout();
    wgInputRow->setSpacing(4);
    m_newWatchedGameBox = new QLineEdit(m_watchedGamesRow);
    m_newWatchedGameBox->setFixedHeight(25);
    m_newWatchedGameBox->setPlaceholderText(QStringLiteral("ex: cs2, valorant, eldenring"));
    connect(m_newWatchedGameBox, &QLineEdit::returnPressed, this, &MainWindow::addWatchedGameFromInput);
    m_addWatchedGameBtn = new QPushButton(QStringLiteral("+"), m_watchedGamesRow);
    m_addWatchedGameBtn->setObjectName(QStringLiteral("accentBtn"));
    m_addWatchedGameBtn->setFixedSize(26, 25);
    m_addWatchedGameBtn->setCursor(Qt::PointingHandCursor);
    connect(m_addWatchedGameBtn, &QPushButton::clicked, this, &MainWindow::addWatchedGameFromInput);
    m_resetWatchedGamesBtn = new QPushButton(QStringLiteral("Padrão"), m_watchedGamesRow);
    m_resetWatchedGamesBtn->setObjectName(QStringLiteral("pillBtn"));
    m_resetWatchedGamesBtn->setFixedHeight(25);
    m_resetWatchedGamesBtn->setStyleSheet(QStringLiteral("font-size: 9.2px; padding: 2px 7px;"));
    m_resetWatchedGamesBtn->setCursor(Qt::PointingHandCursor);
    connect(m_resetWatchedGamesBtn, &QPushButton::clicked, this, [this]() {
        m_settings.settings().watchedGameProcesses = UserSettings::createDefaultWatchedGames();
        m_settings.saveSettings();
        renderWatchedGamesChips();
        updateAutoAudioSummaryUi();
        m_statusLabel->setText(QStringLiteral("Lista de jogos restaurada ao padrão."));
    });
    wgInputRow->addWidget(m_newWatchedGameBox, 1);
    wgInputRow->addWidget(m_addWatchedGameBtn);
    wgInputRow->addWidget(m_resetWatchedGamesBtn);
    wgLayout->addLayout(wgInputRow);

    auto* wgHint = new QLabel(QStringLiteral("Adicione o nome do processo (sem .exe), ex: cs2, valorant"), m_watchedGamesRow);
    wgHint->setWordWrap(true);
    wgHint->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9px; background: transparent; border: none;"));
    wgLayout->addWidget(wgHint);

    m_watchedGamesChipsWidget = new QWidget(m_watchedGamesRow);
    m_watchedGamesChipsLayout = new FlowLayout(m_watchedGamesChipsWidget, 0, 5, 5);
    wgLayout->addWidget(m_watchedGamesChipsWidget);
    m_watchedGamesRow->hide();
    body->addWidget(m_watchedGamesRow);

    // Collapsible Watched Calls Row
    m_watchedCallsRow = new QWidget(m_audioAccordionBody);
    auto* wcLayout = new QVBoxLayout(m_watchedCallsRow);
    wcLayout->setContentsMargins(0, 4, 0, 0);
    wcLayout->setSpacing(4);
    auto* wcInputRow = new QHBoxLayout();
    wcInputRow->setSpacing(4);
    m_newWatchedCallBox = new QLineEdit(m_watchedCallsRow);
    m_newWatchedCallBox->setFixedHeight(25);
    m_newWatchedCallBox->setPlaceholderText(QStringLiteral("ex: Discord, Vesktop, Zoom"));
    connect(m_newWatchedCallBox, &QLineEdit::returnPressed, this, &MainWindow::addWatchedCallFromInput);
    m_addWatchedCallBtn = new QPushButton(QStringLiteral("+"), m_watchedCallsRow);
    m_addWatchedCallBtn->setObjectName(QStringLiteral("accentBtn"));
    m_addWatchedCallBtn->setFixedSize(26, 25);
    m_addWatchedCallBtn->setCursor(Qt::PointingHandCursor);
    connect(m_addWatchedCallBtn, &QPushButton::clicked, this, &MainWindow::addWatchedCallFromInput);
    m_resetWatchedCallsBtn = new QPushButton(QStringLiteral("Padrão"), m_watchedCallsRow);
    m_resetWatchedCallsBtn->setObjectName(QStringLiteral("pillBtn"));
    m_resetWatchedCallsBtn->setFixedHeight(25);
    m_resetWatchedCallsBtn->setStyleSheet(QStringLiteral("font-size: 9.2px; padding: 2px 7px;"));
    m_resetWatchedCallsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_resetWatchedCallsBtn, &QPushButton::clicked, this, [this]() {
        m_settings.settings().watchedVoiceCallProcesses = UserSettings::createDefaultWatchedVoiceApps();
        m_settings.saveSettings();
        m_forceVoiceCallCheck = true;
        renderWatchedCallsChips();
        m_statusLabel->setText(QStringLiteral("Lista de apps de call restaurada ao padrão."));
    });
    wcInputRow->addWidget(m_newWatchedCallBox, 1);
    wcInputRow->addWidget(m_addWatchedCallBtn);
    wcInputRow->addWidget(m_resetWatchedCallsBtn);
    wcLayout->addLayout(wcInputRow);

    auto* wcHint = new QLabel(QStringLiteral("Apps de call (sem .exe), ex: Discord, Vesktop, Zoom"), m_watchedCallsRow);
    wcHint->setWordWrap(true);
    wcHint->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9px; background: transparent; border: none;"));
    wcLayout->addWidget(wcHint);

    m_watchedCallsChipsWidget = new QWidget(m_watchedCallsRow);
    m_watchedCallsChipsLayout = new FlowLayout(m_watchedCallsChipsWidget, 0, 5, 5);
    wcLayout->addWidget(m_watchedCallsChipsWidget);
    m_watchedCallsRow->hide();
    body->addWidget(m_watchedCallsRow);

    connect(m_toggleWatchedGamesBtn, &QPushButton::clicked, this, [this]() {
        const bool show = !m_watchedGamesRow->isVisible();
        m_watchedGamesRow->setVisible(show);
        if (show) {
            m_watchedCallsRow->hide();
            renderWatchedGamesChips();
        }
    });
    connect(m_toggleWatchedCallsBtn, &QPushButton::clicked, this, [this]() {
        const bool show = !m_watchedCallsRow->isVisible();
        m_watchedCallsRow->setVisible(show);
        if (show) {
            m_watchedGamesRow->hide();
            renderWatchedCallsChips();
        }
    });

    // Contextual hints/warnings
    m_audioSwitchHintLabel = new QLabel(QStringLiteral("Conecte sua caixa de som ou outro dispositivo e clique em atualizar para configurar os dois."), m_audioAccordionBody);
    m_audioSwitchHintLabel->setWordWrap(true);
    m_audioSwitchHintLabel->setStyleSheet(QStringLiteral("color: #FBBF24; font-size: 9px; background: transparent; border: none;"));
    m_audioSwitchHintLabel->hide();
    body->addWidget(m_audioSwitchHintLabel);

    m_bluetoothMicWarningLabel = new QLabel(QStringLiteral("Microfone Bluetooth (Hands-Free/HFP) pode reduzir a qualidade do som para mono. Prefira um microfone dedicado ou deixe 'Não alterar'."), m_audioAccordionBody);
    m_bluetoothMicWarningLabel->setWordWrap(true);
    m_bluetoothMicWarningLabel->setStyleSheet(QStringLiteral("color: #FBBF24; font-size: 9px; background: transparent; border: none;"));
    m_bluetoothMicWarningLabel->hide();
    body->addWidget(m_bluetoothMicWarningLabel);

    m_voiceCallAudioStatusLabel = new QLabel(QStringLiteral("No Discord/TeamSpeak, deixe Saída/Entrada em 'Padrão'."), m_audioAccordionBody);
    m_voiceCallAudioStatusLabel->setWordWrap(true);
    m_voiceCallAudioStatusLabel->setStyleSheet(QStringLiteral("color: #8E8E9A; font-size: 9px; background: transparent; border: none;"));
    m_voiceCallAudioStatusLabel->hide();
    body->addWidget(m_voiceCallAudioStatusLabel);

    m_zefirCoexistHintLabel = new QLabel(QStringLiteral("Dica: se também usar o Zefir, mantenha a troca automática ativada em apenas um app."), m_audioAccordionBody);
    m_zefirCoexistHintLabel->setWordWrap(true);
    m_zefirCoexistHintLabel->setStyleSheet(QStringLiteral("color: #8E8E9A; font-size: 8.8px; background: transparent; border: none;"));
    m_zefirCoexistHintLabel->hide();
    body->addWidget(m_zefirCoexistHintLabel);

    m_audioAccordionBody->hide();
    cardLayout->addWidget(m_audioAccordionBody);
    return card;
}

void MainWindow::initializeAutoAudioUi() {
    const auto& s = m_settings.settings();
    m_autoAudioGameCheck->setChecked(s.autoAudioSwitchOnGame);
    m_autoAudioCallCheck->setChecked(s.autoAudioSwitchOnVoiceCall);
    m_autoAudioOnlyRestoreCheck->setChecked(s.autoAudioOnlyRestoreIfSwitched);
    m_autoAudioRememberVolCheck->setChecked(s.autoAudioRememberProfileVolume);

    if (!s.gameMicDeviceId.isEmpty() || !s.desktopMicDeviceId.isEmpty()) {
        m_micSwitchRow->show();
        m_toggleMicSwitchRowBtn->setText(QStringLiteral("Ocultar mic"));
    }

    refreshAutoAudioDevicesUi();
    renderWatchedGamesChips();
    renderWatchedCallsChips();
    updateAutoAudioOptionsUi();
    updateBackgroundMonitorInterval();
    updateVoiceCallStatusUi();

    if (s.autoAudioSwitchOnGame || s.autoAudioSwitchOnVoiceCall) {
        m_audioAccordionBody->show();
        m_audioAccordionChevron->setPixmap(Icons::renderGlyph(GlyphId::ChevronUp, 11, QColor(154, 154, 166)));
    }
}

void MainWindow::onCaptureActivityChanged() {
    const auto& s = m_settings.settings();
    if (!s.autoAudioSwitchOnVoiceCall && !s.autoDuckOnCall && m_autoAudioSwitchedReason != kVoiceCallTriggerKey) {
        return;
    }
    m_forceVoiceCallCheck = true;
    m_captureAutoAudioTimer.start();
}

void MainWindow::updateBackgroundMonitorInterval() {
    const auto& s = m_settings.settings();
    const bool active = s.autoAudioSwitchOnGame || s.autoAudioSwitchOnVoiceCall;
    const int ms = active ? AutoAudioSwitchService::getResponseIntervalMs(s.autoAudioResponseMode) : 5000;
    m_bgMonitorTimer.setInterval(ms);
}

void MainWindow::updateAutoAudioOptionsUi() {
    const auto& s = m_settings.settings();
    const QString mode = s.autoAudioResponseMode.toLower();
    m_autoAudioSpeedBtn->setText(mode == QStringLiteral("balanced") ? QStringLiteral("⚖️ Normal (1,5s)")
                               : mode == QStringLiteral("eco") ? QStringLiteral("🌿 Leve (2,5s)")
                               : QStringLiteral("⚡ Rápido (0,5s)"));
    m_autoAudioGraceBtn->setText(s.autoAudioCallGraceSeconds == 0
                                     ? QStringLiteral("0s (na hora)")
                                     : QStringLiteral("%1s").arg(s.autoAudioCallGraceSeconds));

    if (s.autoAudioRememberProfileVolume) {
        const QString foneTxt = s.gameProfileMasterVolume >= 0.0f ? QStringLiteral("%1%").arg(qRound(s.gameProfileMasterVolume * 100.0f)) : QStringLiteral("--");
        const QString caixaTxt = s.desktopProfileMasterVolume >= 0.0f ? QStringLiteral("%1%").arg(qRound(s.desktopProfileMasterVolume * 100.0f)) : QStringLiteral("--");
        m_profileVolumesHintLabel->setText(QStringLiteral("Salvo: Fone %1 · Caixa %2").arg(foneTxt, caixaTxt));
        m_profileVolumesHintLabel->show();
    } else {
        m_profileVolumesHintLabel->hide();
    }

    const QString cycleLbl = m_hotkey.getHotkeyLabel(HotkeyService::CycleOutputHotkeyId);
    m_autoAudioShortcutBtn->setText(cycleLbl.isEmpty()
                                        ? QStringLiteral("Atalho Fone ↔ Caixa: definir")
                                        : QStringLiteral("Atalho Fone ↔ Caixa: %1").arg(cycleLbl));
}

ProfileSwitchResult MainWindow::applyProfileAndVolume(UserSettings& s, bool toHeadset, bool saveSettings) {
    const QString outgoingId = toHeadset ? s.desktopAudioDeviceId : s.gameAudioDeviceId;
    const QString outgoingName = toHeadset ? s.desktopAudioDeviceName : s.gameAudioDeviceName;
    const QString targetId = toHeadset ? s.gameAudioDeviceId : s.desktopAudioDeviceId;
    const QString targetName = toHeadset ? s.gameAudioDeviceName : s.desktopAudioDeviceName;

    bool leavingOutgoing = false;
    bool alreadyOnTarget = false;
    if (s.autoAudioRememberProfileVolume) {
        leavingOutgoing = AutoAudioSwitchService::isDeviceCurrentlyDefault(m_audio, outgoingId, outgoingName, false);
        alreadyOnTarget = AutoAudioSwitchService::isDeviceCurrentlyDefault(m_audio, targetId, targetName, false);
        if (leavingOutgoing && !alreadyOnTarget) {
            if (auto outVol = AutoAudioSwitchService::getDeviceMasterVolume(m_audio, outgoingId, outgoingName)) {
                if (toHeadset) s.desktopProfileMasterVolume = *outVol;
                else s.gameProfileMasterVolume = *outVol;
                if (saveSettings) m_settings.saveSettings();
            }
        }
    }

    const auto res = AutoAudioSwitchService::applyAudioProfile(m_audio, s, toHeadset);
    if (res.ok && s.autoAudioRememberProfileVolume && (leavingOutgoing || !alreadyOnTarget)) {
        const float targetVol = toHeadset ? s.gameProfileMasterVolume : s.desktopProfileMasterVolume;
        if (targetVol >= 0.0f) {
            AutoAudioSwitchService::setDeviceMasterVolume(m_audio, targetId, targetName, targetVol);
        }
    }
    return res;
}

bool MainWindow::handleManualHeaderDeviceSwitch(const QString& targetId, const QString& targetName) {
    auto& s = m_settings.settings();
    const bool saveVols = s.autoAudioRememberProfileVolume;
    bool isChangingDevice = false;

    if (saveVols) {
        const auto curDef = AutoAudioSwitchService::getDefaultPlaybackDevice(m_audio);
        isChangingDevice = !curDef.has_value() || curDef->deviceId.compare(targetId, Qt::CaseInsensitive) != 0;
        if (isChangingDevice && curDef.has_value()) {
            const bool curIsGame = isMatchingDevice(curDef->deviceId, curDef->name, s.gameAudioDeviceId, s.gameAudioDeviceName);
            const bool curIsDesk = isMatchingDevice(curDef->deviceId, curDef->name, s.desktopAudioDeviceId, s.desktopAudioDeviceName);
            if (curIsGame || curIsDesk) {
                if (auto curVol = AutoAudioSwitchService::getDeviceMasterVolume(m_audio, curDef->deviceId, curDef->name)) {
                    if (curIsGame) s.gameProfileMasterVolume = *curVol;
                    else s.desktopProfileMasterVolume = *curVol;
                    m_settings.saveSettings();
                }
            }
        }
    }

    if (!m_audio.setDefaultOutputDevice(targetId)) return false;

    if (saveVols && isChangingDevice) {
        const bool dstIsGame = isMatchingDevice(targetId, targetName, s.gameAudioDeviceId, s.gameAudioDeviceName);
        const bool dstIsDesk = isMatchingDevice(targetId, targetName, s.desktopAudioDeviceId, s.desktopAudioDeviceName);
        if (dstIsGame && s.gameProfileMasterVolume >= 0.0f) {
            AutoAudioSwitchService::setDeviceMasterVolume(m_audio, targetId, targetName, s.gameProfileMasterVolume);
        } else if (dstIsDesk && s.desktopProfileMasterVolume >= 0.0f) {
            AutoAudioSwitchService::setDeviceMasterVolume(m_audio, targetId, targetName, s.desktopProfileMasterVolume);
        }
        updateAutoAudioOptionsUi();
    }

    recordManualOutputSwitch(targetId, targetName);
    return true;
}

bool MainWindow::isAnyAutoAudioDropDownOpen() const {
    auto isOpen = [](QComboBox* c) { return c && c->view() && c->view()->isVisible(); };
    return isOpen(m_gameAudioDeviceCombo) || isOpen(m_desktopAudioDeviceCombo) ||
           isOpen(m_gameMicDeviceCombo) || isOpen(m_desktopMicDeviceCombo);
}

void MainWindow::refreshAutoAudioDevicesUi() {
    m_suppressAutoAudioComboEvents = true;
    auto& s = m_settings.settings();
    const auto playback = AutoAudioSwitchService::getPlaybackDevices(m_audio);
    const auto capture = AutoAudioSwitchService::getCaptureDevices(m_audio);

    const AudioEndpointOption* defOut = nullptr;
    for (const auto& d : playback) {
        if (d.isDefault) {
            defOut = &d;
            break;
        }
    }
    if (!defOut && !playback.empty()) defOut = &playback.front();

    m_currentAudioDeviceLabel->setText(defOut
                                           ? QStringLiteral("Saída atual: %1").arg(defOut->name)
                                           : QStringLiteral("Saída atual: nenhuma detectada"));

    bool autoFilled = false;
    // Detect if a previously saved bare sink ID now has multi-port entries (e.g. headphones vs lineout)
    auto isObsoleteBareSink = [&playback](const QString& savedId) {
        if (savedId.isEmpty() || savedId.contains(QStringLiteral("::"))) return false;
        const QString prefix = savedId + QStringLiteral("::");
        for (const auto& d : playback) {
            if (d.deviceId.startsWith(prefix, Qt::CaseInsensitive)) return true;
        }
        return false;
    };

    if (s.desktopAudioDeviceId.isEmpty() || isObsoleteBareSink(s.desktopAudioDeviceId)) {
        const AudioEndpointOption* pick = nullptr;
        for (const auto& d : playback) {
            if (AutoAudioSwitchService::isLikelySpeakerOutput(d.deviceId, d.name)) {
                pick = &d;
                break;
            }
        }
        if (!pick) pick = defOut;
        if (pick) {
            s.desktopAudioDeviceId = pick->deviceId;
            s.desktopAudioDeviceName = pick->name;
            autoFilled = true;
        }
    }
    if (s.gameAudioDeviceId.isEmpty() || isObsoleteBareSink(s.gameAudioDeviceId)) {
        const AudioEndpointOption* pick = nullptr;
        for (const auto& d : playback) {
            if (AutoAudioSwitchService::isLikelyHeadsetOutput(d.deviceId, d.name)) {
                pick = &d;
                break;
            }
        }
        if (!pick) {
            for (const auto& d : playback) {
                if (d.deviceId.compare(s.desktopAudioDeviceId, Qt::CaseInsensitive) != 0) {
                    pick = &d;
                    break;
                }
            }
        }
        if (!pick) pick = defOut;
        if (pick) {
            s.gameAudioDeviceId = pick->deviceId;
            s.gameAudioDeviceName = pick->name;
            autoFilled = true;
        }
    }
    // Prefer a non-webcam microphone automatically when unconfigured
    if ((s.gameMicDeviceId.isEmpty() || s.desktopMicDeviceId.isEmpty()) && !capture.empty()) {
        const AudioEndpointOption* preferredMic = nullptr;
        for (const auto& c : capture) {
            if (!AutoAudioSwitchService::isLikelyWebcamMic(c.deviceId, c.name)) {
                preferredMic = &c;
                break;
            }
        }
        if (preferredMic) {
            if (s.gameMicDeviceId.isEmpty()) {
                s.gameMicDeviceId = preferredMic->deviceId;
                s.gameMicDeviceName = preferredMic->name;
                autoFilled = true;
            }
            if (s.desktopMicDeviceId.isEmpty()) {
                s.desktopMicDeviceId = preferredMic->deviceId;
                s.desktopMicDeviceName = preferredMic->name;
                autoFilled = true;
            }
        }
    }
    if (autoFilled) m_settings.saveSettings();

    m_gameOutOptions = AutoAudioSwitchService::buildComboList(playback, s.gameAudioDeviceId, s.gameAudioDeviceName, false, false);
    m_deskOutOptions = AutoAudioSwitchService::buildComboList(playback, s.desktopAudioDeviceId, s.desktopAudioDeviceName, false, false);
    m_gameMicOptions = AutoAudioSwitchService::buildComboList(capture, s.gameMicDeviceId, s.gameMicDeviceName, true, true);
    m_deskMicOptions = AutoAudioSwitchService::buildComboList(capture, s.desktopMicDeviceId, s.desktopMicDeviceName, true, true);

    auto fillCombo = [](QComboBox* combo, const std::vector<AudioEndpointOption>& opts, const QString& selectedId) {
        combo->clear();
        int selIdx = -1;
        for (size_t i = 0; i < opts.size(); ++i) {
            combo->addItem(opts[i].displayLabel());
            if (opts[i].deviceId.compare(selectedId, Qt::CaseInsensitive) == 0) {
                selIdx = static_cast<int>(i);
            }
        }
        if (selIdx >= 0) combo->setCurrentIndex(selIdx);
    };

    fillCombo(m_gameAudioDeviceCombo, m_gameOutOptions, s.gameAudioDeviceId);
    fillCombo(m_desktopAudioDeviceCombo, m_deskOutOptions, s.desktopAudioDeviceId);
    fillCombo(m_gameMicDeviceCombo, m_gameMicOptions, s.gameMicDeviceId);
    fillCombo(m_desktopMicDeviceCombo, m_deskMicOptions, s.desktopMicDeviceId);

    m_audioSwitchHintLabel->setVisible(playback.size() <= 1);
    updateBluetoothMicWarningUi();
    updateAutoAudioSummaryUi();
    m_suppressAutoAudioComboEvents = false;
}

void MainWindow::updateAutoAudioSummaryUi() {
    const auto& s = m_settings.settings();
    const bool onGames = s.autoAudioSwitchOnGame;
    const bool onCalls = s.autoAudioSwitchOnVoiceCall;
    const bool active = onGames || onCalls;

    m_audioAccordionDot->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 3px;")
                                           .arg(active ? QStringLiteral("#10B981") : QStringLiteral("#6E6E7A")));
    m_zefirCoexistHintLabel->setVisible(active);

    if (m_lastVoiceCallDetected && onCalls) {
        const QString lbl = m_lastVoiceCallAppLabel.isEmpty() ? QStringLiteral("Call") : m_lastVoiceCallAppLabel;
        m_audioAccordionStatusLabel->setText(QStringLiteral("Em call (%1) · Fone ativo").arg(lbl));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #10B981; font-size: 9.5px; background: transparent;"));
    } else if (!m_autoAudioSwitchedReason.isEmpty() && m_autoAudioSwitchedReason != kVoiceCallTriggerKey && onGames) {
        const QString gl = AutoAudioSwitchService::getFriendlyGameName(m_autoAudioSwitchedReason);
        m_audioAccordionStatusLabel->setText(QStringLiteral("Em jogo (%1) · Fone ativo").arg(gl));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #10B981; font-size: 9.5px; background: transparent;"));
    } else if (onGames && onCalls) {
        m_audioAccordionStatusLabel->setText(QStringLiteral("Ativo · Jogos + Calls"));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #C8C8D4; font-size: 9.5px; background: transparent;"));
    } else if (onGames) {
        m_audioAccordionStatusLabel->setText(QStringLiteral("Ativo · Jogos (%1)").arg(s.watchedGameProcesses.size()));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #C8C8D4; font-size: 9.5px; background: transparent;"));
    } else if (onCalls) {
        m_audioAccordionStatusLabel->setText(QStringLiteral("Ativo · Calls (Discord/TS)"));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #C8C8D4; font-size: 9.5px; background: transparent;"));
    } else {
        m_audioAccordionStatusLabel->setText(QStringLiteral("Inativo · toque para configurar"));
        m_audioAccordionStatusLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.5px; background: transparent;"));
    }
}

void MainWindow::updateVoiceCallStatusUi() {
    if (!m_settings.settings().autoAudioSwitchOnVoiceCall) {
        m_voiceCallAudioStatusLabel->hide();
        updateAutoAudioSummaryUi();
        return;
    }
    m_voiceCallAudioStatusLabel->show();
    if (m_lastVoiceCallDetected) {
        const QString lbl = m_lastVoiceCallAppLabel.isEmpty() ? QStringLiteral("Discord") : m_lastVoiceCallAppLabel;
        m_voiceCallAudioStatusLabel->setText(QStringLiteral("Call no %1 detectada — fone ativo").arg(lbl));
        m_voiceCallAudioStatusLabel->setStyleSheet(QStringLiteral("color: #10B981; font-size: 9px; background: transparent; border: none;"));
    } else {
        m_voiceCallAudioStatusLabel->setText(QStringLiteral("No Discord/TeamSpeak, deixe Saída/Entrada em 'Padrão'."));
        m_voiceCallAudioStatusLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9px; background: transparent; border: none;"));
    }
    updateAutoAudioSummaryUi();
}

void MainWindow::updateBluetoothMicWarningUi() {
    const auto& s = m_settings.settings();
    const bool bt = (!s.gameMicDeviceId.isEmpty() && AutoAudioSwitchService::isLikelyBluetoothHandsFree(s.gameMicDeviceName)) ||
                    (!s.desktopMicDeviceId.isEmpty() && AutoAudioSwitchService::isLikelyBluetoothHandsFree(s.desktopMicDeviceName));
    m_bluetoothMicWarningLabel->setVisible(bt);
}

QString MainWindow::getActiveAutoAudioTrigger(const ProcessSnapshot& procSnap, QString& outVoiceAppLabel) {
    outVoiceAppLabel.clear();
    const auto& s = m_settings.settings();
    const auto running = buildRunningProcs(procSnap);
    if (s.autoAudioSwitchOnGame) {
        const QString zefirGame = (s.syncWithZefir && m_zefirGameModeActive) ? m_zefirActiveGameId : QString();
        const QString game = AutoAudioSwitchService::findRunningWatchedGame(running, s.watchedGameProcesses, zefirGame, &procSnap);
        if (!game.isEmpty()) return game;
    }
    if (s.autoAudioSwitchOnVoiceCall &&
        AutoAudioSwitchService::isVoiceCallActive(m_audio, &procSnap, &running, outVoiceAppLabel, &s.watchedVoiceCallProcesses)) {
        return kVoiceCallTriggerKey;
    }
    return {};
}

void MainWindow::evaluateAutoAudioSwitch(const ProcessSnapshot& procSnap) {
    auto& s = m_settings.settings();
    const bool wantGame = s.autoAudioSwitchOnGame;
    const bool wantCall = s.autoAudioSwitchOnVoiceCall;
    const auto running = buildRunningProcs(procSnap);

    bool inVoiceCall = false;
    QString detectedVoiceApp;
    if (wantCall) {
        const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
        const bool shouldPoll = m_forceVoiceCallCheck || m_voiceCallEndedUtc.has_value() ||
                                !m_lastVoiceCallPollUtc.isValid() || m_lastVoiceCallPollUtc.msecsTo(nowUtc) >= 1500;
        if (shouldPoll) {
            inVoiceCall = AutoAudioSwitchService::isVoiceCallActive(
                m_audio, &procSnap, &running, detectedVoiceApp, &s.watchedVoiceCallProcesses);
            m_forceVoiceCallCheck = false;
            m_lastVoiceCallPollUtc = nowUtc;
        } else {
            inVoiceCall = m_lastVoiceCallDetected;
            detectedVoiceApp = m_lastVoiceCallAppLabel;
        }
    }

    if (inVoiceCall != m_lastVoiceCallDetected ||
        detectedVoiceApp.compare(m_lastVoiceCallAppLabel, Qt::CaseInsensitive) != 0) {
        m_lastVoiceCallDetected = inVoiceCall;
        m_lastVoiceCallAppLabel = detectedVoiceApp;
        updateVoiceCallStatusUi();
    }

    if (!wantGame && !wantCall) {
        m_autoAudioSwitchedReason.clear();
        m_autoAudioRestorable = false;
        m_manualAudioOverrideReason.clear();
        m_voiceCallEndedUtc.reset();
        return;
    }

    if (s.gameAudioDeviceId.isEmpty()) return;

    const QString zefirGame = (s.syncWithZefir && m_zefirGameModeActive) ? m_zefirActiveGameId : QString();
    const QString activeGame = wantGame
        ? AutoAudioSwitchService::findRunningWatchedGame(running, s.watchedGameProcesses, zefirGame, &procSnap)
        : QString();
    const QString activeTrigger = !activeGame.isEmpty()
        ? activeGame
        : (inVoiceCall ? kVoiceCallTriggerKey : QString());

    if (!activeTrigger.isEmpty()) {
        m_voiceCallEndedUtc.reset();
        if (!m_autoAudioSwitchedReason.isEmpty()) {
            if (m_autoAudioSwitchedReason.compare(activeTrigger, Qt::CaseInsensitive) != 0) {
                m_autoAudioSwitchedReason = activeTrigger;
                updateAutoAudioSummaryUi();
            }
            return;
        }
        if (m_manualAudioOverrideReason.compare(activeTrigger, Qt::CaseInsensitive) == 0) return;

        const bool alreadyOnHeadset = AutoAudioSwitchService::isDeviceCurrentlyDefault(
            m_audio, s.gameAudioDeviceId, s.gameAudioDeviceName, false);
        if (alreadyOnHeadset) {
            m_autoAudioSwitchedReason = activeTrigger;
            m_autoAudioRestorable = !s.autoAudioOnlyRestoreIfSwitched;
            updateAutoAudioSummaryUi();
        } else {
            const auto res = applyProfileAndVolume(s, true);
            if (res.ok) {
                m_audio.markEndpointsDirty();
                m_autoAudioSwitchedReason = activeTrigger;
                m_autoAudioRestorable = true;
                updateAutoAudioOptionsUi();
                refreshAutoAudioDevicesUi();
                if (m_isVisible) refreshAudioState(true);

                const bool isCall = (activeTrigger == kVoiceCallTriggerKey);
                const QString vl = m_lastVoiceCallAppLabel.isEmpty() ? QStringLiteral("Discord") : m_lastVoiceCallAppLabel;
                const QString title = isCall
                    ? QStringLiteral("Call no %1 — Fone ativado").arg(vl)
                    : QStringLiteral("Fone ativado (%1)").arg(AutoAudioSwitchService::getFriendlyGameName(activeTrigger));
                m_osd.showNotification(GlyphId::Headset, title, QStringLiteral("Saída: %1").arg(res.appliedName),
                                       OsdTone::Audio, QStringLiteral("output"));
            }
        }
    } else if (!m_autoAudioSwitchedReason.isEmpty()) {
        bool readyToRestore = true;
        if (m_autoAudioSwitchedReason == kVoiceCallTriggerKey && s.autoAudioCallGraceSeconds > 0) {
            const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
            if (!m_voiceCallEndedUtc.has_value()) m_voiceCallEndedUtc = nowUtc;
            readyToRestore = m_voiceCallEndedUtc->msecsTo(nowUtc) >= s.autoAudioCallGraceSeconds * 1000;
        }
        if (!readyToRestore) return;

        const QString prevReason = m_autoAudioSwitchedReason;
        const bool shouldRestore = m_autoAudioRestorable || !s.autoAudioOnlyRestoreIfSwitched;
        m_autoAudioSwitchedReason.clear();
        m_autoAudioRestorable = false;
        m_manualAudioOverrideReason.clear();
        m_voiceCallEndedUtc.reset();

        if (shouldRestore && !s.desktopAudioDeviceId.isEmpty()) {
            const auto res = applyProfileAndVolume(s, false);
            if (res.ok) {
                m_audio.markEndpointsDirty();
                updateAutoAudioOptionsUi();
                refreshAutoAudioDevicesUi();
                if (m_isVisible) refreshAudioState(true);
                const bool wasCall = (prevReason == kVoiceCallTriggerKey);
                m_osd.showNotification(GlyphId::Speaker,
                                       wasCall ? QStringLiteral("Call encerrada — Áudio restaurado") : QStringLiteral("Jogo fechado — Áudio restaurado"),
                                       QStringLiteral("Saída: %1").arg(res.appliedName),
                                       OsdTone::Audio, QStringLiteral("output"));
                return;
            }
        }
        updateAutoAudioSummaryUi();
    } else {
        m_voiceCallEndedUtc.reset();
        m_manualAudioOverrideReason.clear();
    }
}

void MainWindow::recordManualOutputSwitch(const QString& targetDeviceId, const QString& targetDeviceName) {
    const auto& s = m_settings.settings();
    m_voiceCallEndedUtc.reset();
    if (!s.autoAudioSwitchOnGame && !s.autoAudioSwitchOnVoiceCall) {
        m_manualAudioOverrideReason.clear();
        m_autoAudioSwitchedReason.clear();
        m_autoAudioRestorable = false;
        refreshAutoAudioDevicesUi();
        return;
    }

    const auto snap = OpenAppsService::captureProcessSnapshot();
    QString voiceLabel;
    const QString activeTrigger = getActiveAutoAudioTrigger(snap, voiceLabel);
    if (!voiceLabel.isEmpty()) {
        m_lastVoiceCallDetected = true;
        m_lastVoiceCallAppLabel = voiceLabel;
    }

    if (!activeTrigger.isEmpty()) {
        const bool toHeadset = isMatchingDevice(targetDeviceId, targetDeviceName, s.gameAudioDeviceId, s.gameAudioDeviceName);
        m_manualAudioOverrideReason = activeTrigger;
        m_autoAudioSwitchedReason = toHeadset ? activeTrigger : QString();
        m_autoAudioRestorable = toHeadset;
    } else {
        m_manualAudioOverrideReason.clear();
        m_autoAudioSwitchedReason.clear();
        m_autoAudioRestorable = false;
    }
    refreshAutoAudioDevicesUi();
}

void MainWindow::toggleConfiguredOrCycleOutputDevice(bool allowCycleFallback) {
    auto& s = m_settings.settings();
    const auto playback = AutoAudioSwitchService::getPlaybackDevices(m_audio);
    if (playback.empty()) {
        m_osd.showNotification(GlyphId::Warning, QStringLiteral("Sem saída de áudio"),
                               QStringLiteral("Nenhum dispositivo de áudio conectado"), OsdTone::Warning, QStringLiteral("output"));
        return;
    }

    int curIdx = -1;
    for (size_t i = 0; i < playback.size(); ++i) {
        if (playback[i].isDefault) {
            curIdx = static_cast<int>(i);
            break;
        }
    }
    const AudioEndpointOption* currentDef = curIdx >= 0 ? &playback[static_cast<size_t>(curIdx)] : nullptr;

    const bool hasDistinct = !s.gameAudioDeviceId.isEmpty() && !s.desktopAudioDeviceId.isEmpty() &&
                             s.gameAudioDeviceId.compare(s.desktopAudioDeviceId, Qt::CaseInsensitive) != 0;
    if (hasDistinct) {
        const bool onGame = currentDef && isMatchingDevice(currentDef->deviceId, currentDef->name, s.gameAudioDeviceId, s.gameAudioDeviceName);
        const bool goingToGame = !onGame;
        const QString targetId = goingToGame ? s.gameAudioDeviceId : s.desktopAudioDeviceId;
        const QString targetName = goingToGame ? s.gameAudioDeviceName : s.desktopAudioDeviceName;

        bool connected = false;
        for (const auto& d : playback) {
            if (isMatchingDevice(d.deviceId, d.name, targetId, targetName)) {
                connected = true;
                break;
            }
        }
        if (connected || !allowCycleFallback) {
            const auto res = applyProfileAndVolume(s, goingToGame);
            if (!res.ok) {
                m_osd.showNotification(GlyphId::Warning, QStringLiteral("Não foi possível alternar"), res.message, OsdTone::Warning, QStringLiteral("output"));
                return;
            }
            m_audio.markEndpointsDirty();
            updateAutoAudioOptionsUi();
            const QString finalName = res.appliedName.isEmpty() ? targetName : res.appliedName;
            recordManualOutputSwitch(targetId, finalName);
            m_osd.showNotification(goingToGame ? GlyphId::Headset : GlyphId::Speaker,
                                   goingToGame ? QStringLiteral("Áudio → Fone (Jogo/Call)") : QStringLiteral("Áudio → Caixa / Padrão"),
                                   finalName, OsdTone::Audio, QStringLiteral("output"));
            if (m_isVisible) refreshAudioState(true);
            return;
        }
    }

    if (playback.size() < 2) {
        m_osd.showNotification(GlyphId::Speaker, playback.front().name,
                               QStringLiteral("Apenas 1 dispositivo conectado"), OsdTone::Warning, QStringLiteral("output"));
        return;
    }

    const auto& next = playback[static_cast<size_t>((curIdx >= 0 ? curIdx : 0) + 1) % playback.size()];
    if (m_audio.setDefaultOutputDevice(next.deviceId)) {
        recordManualOutputSwitch(next.deviceId, next.name);
        m_osd.showNotification(GlyphId::Headset, QStringLiteral("Saída de áudio alterada"), next.name, OsdTone::Audio, QStringLiteral("output"));
        if (m_isVisible) refreshAudioState(true);
    }
}

void MainWindow::renderProcessChips(
    FlowLayout* layout,
    QWidget* container,
    const std::vector<QString>& items,
    const std::function<QString(const QString&)>& friendlyResolver,
    const std::function<void(const QString&)>& onRemove) {
    if (!layout || !container) return;
    layout->clearWidgets();

    const QString soft = ThemeService::colorToRgbaCss(m_theme.accentSoft);
    const QString border = ThemeService::colorToRgbaCss(m_theme.accentBorder);

    for (const QString& proc : items) {
        auto* chip = new QFrame(container);
        chip->setStyleSheet(QStringLiteral(
            "QFrame { background-color: %1; border: 1px solid %2; border-radius: 10px; }")
            .arg(soft, border));
        auto* r = new QHBoxLayout(chip);
        r->setContentsMargins(8, 2, 4, 2);
        r->setSpacing(4);

        const QString friendly = friendlyResolver(proc);
        auto* lbl = new QLabel(friendly, chip);
        lbl->setToolTip(proc);
        lbl->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 9.4px; background: transparent; border: none;"));
        r->addWidget(lbl);

        auto* rem = new QPushButton(QStringLiteral("✕"), chip);
        rem->setObjectName(QStringLiteral("iconBtn"));
        rem->setFixedSize(16, 16);
        rem->setCursor(Qt::PointingHandCursor);
        rem->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 8.5px; background: transparent; border: none;"));
        rem->setToolTip(QStringLiteral("Remover %1").arg(proc));
        connect(rem, &QPushButton::clicked, this, [proc, onRemove]() { onRemove(proc); });
        r->addWidget(rem);

        layout->addWidget(chip);
    }
    container->updateGeometry();
}

void MainWindow::renderWatchedGamesChips() {
    std::vector<QString> games(m_settings.settings().watchedGameProcesses.begin(),
                               m_settings.settings().watchedGameProcesses.end());
    std::sort(games.begin(), games.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    if (m_toggleWatchedGamesBtn) m_toggleWatchedGamesBtn->setText(QStringLiteral("Jogos (%1)").arg(games.size()));
    renderProcessChips(
        m_watchedGamesChipsLayout, m_watchedGamesChipsWidget, games,
        [](const QString& p) { return AutoAudioSwitchService::getFriendlyGameName(p); },
        [this](const QString& p) {
            m_settings.settings().watchedGameProcesses.erase(p);
            m_settings.saveSettings();
            renderWatchedGamesChips();
            updateAutoAudioSummaryUi();
        });
}

void MainWindow::addWatchedGameFromInput() {
    const QString norm = AutoAudioSwitchService::normalizeProcessName(m_newWatchedGameBox->text());
    if (norm.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("Digite o nome do processo (ex: cs2, valorant)."));
        return;
    }
    if (m_settings.settings().watchedGameProcesses.insert(norm).second) {
        m_settings.saveSettings();
        renderWatchedGamesChips();
        updateAutoAudioSummaryUi();
        m_statusLabel->setText(QStringLiteral("✓ Adicionado: %1").arg(norm));
    } else {
        m_statusLabel->setText(QStringLiteral("%1 já está na lista.").arg(norm));
    }
    m_newWatchedGameBox->clear();
}

void MainWindow::renderWatchedCallsChips() {
    std::vector<QString> calls(m_settings.settings().watchedVoiceCallProcesses.begin(),
                               m_settings.settings().watchedVoiceCallProcesses.end());
    std::sort(calls.begin(), calls.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    if (m_toggleWatchedCallsBtn) m_toggleWatchedCallsBtn->setText(QStringLiteral("Calls (%1)").arg(calls.size()));
    renderProcessChips(
        m_watchedCallsChipsLayout, m_watchedCallsChipsWidget, calls,
        [](const QString& p) { return AutoAudioSwitchService::getFriendlyVoiceAppName(p); },
        [this](const QString& p) {
            m_settings.settings().watchedVoiceCallProcesses.erase(p);
            m_settings.saveSettings();
            m_forceVoiceCallCheck = true;
            renderWatchedCallsChips();
        });
}

void MainWindow::addWatchedCallFromInput() {
    const QString norm = AutoAudioSwitchService::normalizeProcessName(m_newWatchedCallBox->text());
    if (norm.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("Digite o nome do app (ex: Discord, Vesktop, Zoom)."));
        return;
    }
    if (m_settings.settings().watchedVoiceCallProcesses.insert(norm).second) {
        m_settings.saveSettings();
        m_forceVoiceCallCheck = true;
        renderWatchedCallsChips();
        m_statusLabel->setText(QStringLiteral("✓ Call adicionada: %1").arg(norm));
    } else {
        m_statusLabel->setText(QStringLiteral("%1 já está na lista de calls.").arg(norm));
    }
    m_newWatchedCallBox->clear();
}

} // namespace Mixers
