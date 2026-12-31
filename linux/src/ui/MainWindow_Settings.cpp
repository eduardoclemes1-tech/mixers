#include "ui/MainWindow.h"
#include "AppLog.h"
#include "controls/Icons.h"
#include "services/InstallationService.h"

#include <QDesktopServices>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QProcess>
#include <QPropertyAnimation>
#include <QScrollArea>
#include <QStyle>
#include <QUrl>
#include <algorithm>

namespace Mixers {

QWidget* MainWindow::buildSettingsView() {
    auto* view = new QWidget(this);
    auto* root = new QVBoxLayout(view);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Header
    m_settingsHeaderBand = new QFrame(view);
    m_settingsHeaderBand->setObjectName(QStringLiteral("settingsHeaderBand"));
    auto* hdr = new QHBoxLayout(m_settingsHeaderBand);
    hdr->setContentsMargins(10, 9, 14, 9);
    hdr->setSpacing(6);

    m_backToMixerBtn = new QPushButton(m_settingsHeaderBand);
    m_backToMixerBtn->setObjectName(QStringLiteral("iconBtn"));
    m_backToMixerBtn->setFixedSize(28, 26);
    m_backToMixerBtn->setCursor(Qt::PointingHandCursor);
    connect(m_backToMixerBtn, &QPushButton::clicked, this, [this]() { switchToMixerView(); });
    hdr->addWidget(m_backToMixerBtn);

    auto* title = new QLabel(QStringLiteral("Ajustes"), m_settingsHeaderBand);
    title->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 13.5px; font-weight: 600; background: transparent;"));
    hdr->addWidget(title, 1);

    m_versionBadgeLabel = new QLabel(QStringLiteral("v3.2.1"), m_settingsHeaderBand);
    m_versionBadgeLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 10.8px; background: transparent;"));
    hdr->addWidget(m_versionBadgeLabel);
    root->addWidget(m_settingsHeaderBand);

    // Body scroll
    m_settingsBodyBand = new QFrame(view);
    m_settingsBodyBand->setObjectName(QStringLiteral("listBand"));
    auto* bodyOuter = new QVBoxLayout(m_settingsBodyBand);
    bodyOuter->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(m_settingsBodyBand);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));

    auto* content = new QWidget();
    content->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* cards = new QVBoxLayout(content);
    cards->setContentsMargins(12, 10, 12, 10);
    cards->setSpacing(9);

    auto makeCardTitle = [](const QString& text, QWidget* p) {
        auto* lbl = new QLabel(text, p);
        lbl->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 11.2px; font-weight: 600; background: transparent; border: none;"));
        return lbl;
    };

    // ---- Card 1: Aparência & Janela ----
    auto* card1 = new QFrame(content);
    card1->setObjectName(QStringLiteral("card"));
    auto* c1 = new QVBoxLayout(card1);
    c1->setContentsMargins(12, 10, 12, 10);
    c1->setSpacing(8);
    c1->addWidget(makeCardTitle(QStringLiteral("Aparência & Janela"), card1));

    auto* opRow = new QHBoxLayout();
    opRow->setSpacing(8);
    auto* opLbl = new QLabel(QStringLiteral("Opacidade"), card1);
    opLbl->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 11.2px; background: transparent; border: none;"));
    m_opacitySlider = new VolumeSliderControl(card1);
    m_opacityPercentLabel = new QLabel(QStringLiteral("94%"), card1);
    m_opacityPercentLabel->setFixedWidth(38);
    m_opacityPercentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_opacityPercentLabel->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 11.2px; font-weight: 600; background: transparent; border: none;"));
    opRow->addWidget(opLbl);
    opRow->addWidget(m_opacitySlider, 1);
    opRow->addWidget(m_opacityPercentLabel);
    c1->addLayout(opRow);

    m_transparentGlassCheck = new QCheckBox(QStringLiteral("Fundo transparente (vidro Fluent)"), card1);
    m_animationsCheck = new QCheckBox(QStringLiteral("Animações suaves"), card1);
    m_showOsdCheck = new QCheckBox(QStringLiteral("Notificações flutuantes na tela (OSD)"), card1);
    m_showInTaskbarCheck = new QCheckBox(QStringLiteral("Mostrar na barra de tarefas"), card1);
    m_autostartCheck = new QCheckBox(QStringLiteral("Iniciar com o Linux"), card1);
    m_pinCheck = new QCheckBox(QStringLiteral("Fixar painel na tela"), card1);
    for (auto* cb : { m_transparentGlassCheck, m_animationsCheck, m_showOsdCheck, m_showInTaskbarCheck, m_autostartCheck, m_pinCheck }) {
        c1->addWidget(cb);
    }

    connect(m_transparentGlassCheck, &QCheckBox::clicked, this, [this]() {
        const bool glass = m_transparentGlassCheck->isChecked();
        m_settings.settings().transparentGlass = glass;
        if (!glass && m_settings.settings().alpha < 0.96) {
            m_settings.settings().alpha = 0.98;
            m_opacitySlider->setValue(98);
            m_opacityPercentLabel->setText(QStringLiteral("98%"));
            setWindowOpacity(0.98);
        }
        m_theme = ThemeService::buildPalette(ThemeService::getSystemAccentColor(), glass);
        applyTheme();
        m_settings.saveSettings();
        m_statusLabel->setText(glass ? QStringLiteral("Vidro transparente ativado.") : QStringLiteral("Fundo mais opaco e visível."));
    });
    connect(m_animationsCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().animations = m_animationsCheck->isChecked();
        m_settings.saveSettings();
        m_statusLabel->setText(m_settings.settings().animations ? QStringLiteral("Animações ativadas.") : QStringLiteral("Modo sequinho ativo."));
    });
    connect(m_showOsdCheck, &QCheckBox::clicked, this, [this]() {
        const bool on = m_showOsdCheck->isChecked();
        m_settings.settings().showOsdNotifications = on;
        m_osd.setNotificationsEnabled(on);
        m_settings.saveSettings();
        m_statusLabel->setText(on ? QStringLiteral("Notificações OSD ativadas.") : QStringLiteral("Notificações OSD desativadas."));
        if (on) m_osd.showNotification(GlyphId::Headset, QStringLiteral("Notificações OSD ativas"), QStringLiteral("Avisos discretos de volume, microfone e saída"), OsdTone::Success);
    });
    connect(m_showInTaskbarCheck, &QCheckBox::clicked, this, [this]() {
        const bool show = m_showInTaskbarCheck->isChecked();
        m_settings.settings().showInTaskbar = show;
        m_settings.saveSettings();
        Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint;
        if (!m_isWayland && !show) flags |= Qt::Tool;
        setWindowFlags(flags);
        if (m_isVisible) {
            this->show();
            raise();
            activateWindow();
        }
        m_statusLabel->setText(show ? QStringLiteral("Ícone na barra de tarefas ativo.") : QStringLiteral("Ocultado da barra de tarefas."));
    });
    connect(m_autostartCheck, &QCheckBox::clicked, this, [this]() {
        const bool desired = m_autostartCheck->isChecked();
        if (!InstallationService::setAutostart(desired)) {
            m_autostartCheck->setChecked(InstallationService::isAutostartEnabled());
            m_statusLabel->setText(QStringLiteral("Erro ao alterar autostart."));
        } else {
            m_statusLabel->setText(desired ? QStringLiteral("Iniciar com Linux ativado.") : QStringLiteral("Autostart desativado."));
        }
    });
    connect(m_pinCheck, &QCheckBox::clicked, this, [this]() {
        m_pinned = m_pinCheck->isChecked();
        m_settings.settings().pinPanel = m_pinned;
        m_settings.saveSettings();
        m_statusLabel->setText(m_pinned ? QStringLiteral("Painel fixado.") : QStringLiteral("Oculta ao clicar fora."));
    });
    cards->addWidget(card1);

    // ---- Card 2: Troca Automática de Áudio ----
    cards->addWidget(buildAutoAudioCard(content));

    // ---- Card 3: Áudio, Mídia & Automação ----
    auto* card3 = new QFrame(content);
    card3->setObjectName(QStringLiteral("card"));
    auto* c3 = new QVBoxLayout(card3);
    c3->setContentsMargins(12, 10, 12, 10);
    c3->setSpacing(8);
    c3->addWidget(makeCardTitle(QStringLiteral("Áudio, Mídia & Automação"), card3));

    m_mediaControlsCheck = new QCheckBox(QStringLiteral("Mini controle de mídia (MPRIS2)"), card3);
    m_showAllOpenAppsCheck = new QCheckBox(QStringLiteral("Mostrar todos os apps abertos"), card3);
    m_onlyActiveCheck = new QCheckBox(QStringLiteral("Mostrar só apps tocando agora"), card3);
    m_rememberVolCheck = new QCheckBox(QStringLiteral("Lembrar volume por aplicativo"), card3);
    m_autoDuckCheck = new QCheckBox(QStringLiteral("Modo Call (baixar música em chamada)"), card3);
    m_syncZefirCheck = new QCheckBox(QStringLiteral("Sincronizar com Zefir (abaixar mídia ao jogar)"), card3);
    for (auto* cb : { m_mediaControlsCheck, m_showAllOpenAppsCheck, m_onlyActiveCheck, m_rememberVolCheck, m_autoDuckCheck, m_syncZefirCheck }) {
        c3->addWidget(cb);
    }

    m_restoreHiddenBtn = new QPushButton(QStringLiteral("Restaurar apps ocultos (0)"), card3);
    m_restoreHiddenBtn->setObjectName(QStringLiteral("pillBtn"));
    m_restoreHiddenBtn->setFixedHeight(27);
    m_restoreHiddenBtn->setCursor(Qt::PointingHandCursor);
    m_restoreHiddenBtn->hide();
    connect(m_restoreHiddenBtn, &QPushButton::clicked, this, [this]() {
        m_settings.settings().hiddenApps.clear();
        m_settings.saveSettings();
        updateRestoreHiddenButton();
        refreshAudioState(true);
        m_statusLabel->setText(QStringLiteral("Apps ocultos restaurados."));
    });
    c3->addWidget(m_restoreHiddenBtn);

    connect(m_mediaControlsCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().showMediaControls = m_mediaControlsCheck->isChecked();
        m_mediaBar->setVisible(m_settings.settings().showMediaControls);
        m_settings.saveSettings();
        m_statusLabel->setText(m_settings.settings().showMediaControls ? QStringLiteral("Controle de mídia exibido.") : QStringLiteral("Controle de mídia oculto."));
    });
    connect(m_showAllOpenAppsCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().showAllOpenApps = m_showAllOpenAppsCheck->isChecked();
        m_settings.saveSettings();
        updateWindowWatcherState();
        refreshAudioState(true);
        m_statusLabel->setText(m_settings.settings().showAllOpenApps ? QStringLiteral("Mostrando todos os apps abertos.") : QStringLiteral("Mostrando só apps com sessão de áudio ativa."));
    });
    connect(m_onlyActiveCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().onlyActiveApps = m_onlyActiveCheck->isChecked();
        m_settings.saveSettings();
        updateWindowWatcherState();
        refreshAudioState(true);
        m_statusLabel->setText(m_settings.settings().onlyActiveApps ? QStringLiteral("Mostrando só apps tocando agora.") : QStringLiteral("Mostrando todos os apps."));
    });
    connect(m_rememberVolCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().rememberAppVolumes = m_rememberVolCheck->isChecked();
        m_settings.saveSettings();
        m_statusLabel->setText(m_settings.settings().rememberAppVolumes ? QStringLiteral("Lembrar volume ativado.") : QStringLiteral("Lembrar volume desativado."));
    });
    connect(m_autoDuckCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().autoDuckOnCall = m_autoDuckCheck->isChecked();
        if (!m_settings.settings().autoDuckOnCall) restoreDuckedVolumes();
        m_settings.saveSettings();
        m_statusLabel->setText(m_settings.settings().autoDuckOnCall ? QStringLiteral("Modo Call ativado.") : QStringLiteral("Modo Call desativado."));
    });
    connect(m_syncZefirCheck, &QCheckBox::clicked, this, [this]() {
        m_settings.settings().syncWithZefir = m_syncZefirCheck->isChecked();
        if (!m_settings.settings().syncWithZefir) restoreZefirDuckedVolumes();
        m_settings.saveSettings();
        m_statusLabel->setText(m_settings.settings().syncWithZefir ? QStringLiteral("Sincronização com Zefir ativada (opcional).") : QStringLiteral("Sincronização com Zefir desativada."));
    });
    cards->addWidget(card3);

    // ---- Card 4: Atalhos Globais ----
    auto* card4 = new QFrame(content);
    card4->setObjectName(QStringLiteral("card"));
    auto* c4 = new QVBoxLayout(card4);
    c4->setContentsMargins(12, 10, 12, 10);
    c4->setSpacing(6);
    c4->addWidget(makeCardTitle(QStringLiteral("Atalhos Globais"), card4));

    auto addHotkeyRow = [&](const QString& label, QPushButton*& btn, int hotkeyId) {
        auto* lbl = new QLabel(label, card4);
        lbl->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 10.2px; background: transparent; border: none;"));
        c4->addWidget(lbl);
        auto* r = new QHBoxLayout();
        r->setSpacing(5);
        btn = new QPushButton(QStringLiteral("Clique para definir"), card4);
        btn->setObjectName(QStringLiteral("pillBtn"));
        btn->setFixedHeight(28);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, hotkeyId]() { startRecordingHotkey(hotkeyId); });
        auto* clr = new QPushButton(card4);
        clr->setObjectName(QStringLiteral("iconBtn"));
        clr->setFixedSize(28, 28);
        clr->setCursor(Qt::PointingHandCursor);
        clr->setIcon(Icons::glyphIcon(GlyphId::CloseX, 11, QColor(154, 154, 166)));
        clr->setToolTip(QStringLiteral("Desativar"));
        connect(clr, &QPushButton::clicked, this, [this, hotkeyId]() { clearHotkey(hotkeyId); });
        r->addWidget(btn, 1);
        r->addWidget(clr);
        c4->addLayout(r);
    };
    addHotkeyRow(QStringLiteral("Abrir / ocultar Mixers"), m_openHotkeyBtn, HotkeyService::OpenHotkeyId);
    addHotkeyRow(QStringLiteral("Mutar / desmutar microfone"), m_micHotkeyBtn, HotkeyService::MicMuteHotkeyId);
    addHotkeyRow(QStringLiteral("Alternar saída de áudio (Fone ↔ Caixa)"), m_cycleOutputHotkeyBtn, HotkeyService::CycleOutputHotkeyId);
    cards->addWidget(card4);

    // ---- Card 5: Instalação no Linux ----
    auto* card5 = new QFrame(content);
    card5->setObjectName(QStringLiteral("card"));
    auto* c5 = new QVBoxLayout(card5);
    c5->setContentsMargins(12, 10, 12, 10);
    c5->setSpacing(6);

    auto* instHdr = new QHBoxLayout();
    instHdr->setSpacing(6);
    m_installIconLabel = new QLabel(card5);
    m_installIconLabel->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    instHdr->addWidget(m_installIconLabel);
    instHdr->addWidget(makeCardTitle(QStringLiteral("Instalação no Linux"), card5), 1);
    m_installModeBadgeLabel = new QLabel(QStringLiteral("Portátil"), card5);
    m_installModeBadgeLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.2px; font-weight: 600; background: transparent; border: none;"));
    instHdr->addWidget(m_installModeBadgeLabel);
    c5->addLayout(instHdr);

    m_installStatusDetailLabel = new QLabel(QStringLiteral("Instale o Mixers em ~/.local/bin, Menu de Aplicativos e Área de Trabalho sem precisar de sudo."), card5);
    m_installStatusDetailLabel->setWordWrap(true);
    m_installStatusDetailLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.4px; background: transparent; border: none;"));
    c5->addWidget(m_installStatusDetailLabel);

    auto* instBtns = new QHBoxLayout();
    instBtns->setSpacing(8);
    m_installLinuxBtn = new QPushButton(QStringLiteral("Instalar no Linux"), card5);
    m_installLinuxBtn->setObjectName(QStringLiteral("accentBtn"));
    m_installLinuxBtn->setFixedHeight(28);
    m_installLinuxBtn->setCursor(Qt::PointingHandCursor);
    connect(m_installLinuxBtn, &QPushButton::clicked, this, &MainWindow::onInstallLinuxClicked);
    m_uninstallLinuxBtn = new QPushButton(QStringLiteral("Atalho Área Trab."), card5);
    m_uninstallLinuxBtn->setObjectName(QStringLiteral("pillBtn"));
    m_uninstallLinuxBtn->setFixedHeight(28);
    m_uninstallLinuxBtn->setCursor(Qt::PointingHandCursor);
    connect(m_uninstallLinuxBtn, &QPushButton::clicked, this, &MainWindow::onUninstallOrShortcutClicked);
    instBtns->addWidget(m_installLinuxBtn, 1);
    instBtns->addWidget(m_uninstallLinuxBtn, 1);
    c5->addLayout(instBtns);
    cards->addWidget(card5);

    cards->addStretch(1);
    scroll->setWidget(content);
    bodyOuter->addWidget(scroll);
    root->addWidget(m_settingsBodyBand, 1);

    // Footer
    m_settingsFooterBand = new QFrame(view);
    m_settingsFooterBand->setObjectName(QStringLiteral("settingsFooterBand"));
    auto* ftr = new QHBoxLayout(m_settingsFooterBand);
    ftr->setContentsMargins(14, 8, 12, 8);
    ftr->setSpacing(6);
    m_statusLabel = new QLabel(QStringLiteral("Mixers v3.2.1"), m_settingsFooterBand);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLabel->setMinimumWidth(0);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 10.2px; background: transparent;"));
    auto* updBtn = new QPushButton(QStringLiteral("Atualizações"), m_settingsFooterBand);
    updBtn->setObjectName(QStringLiteral("pillBtn"));
    updBtn->setCursor(Qt::PointingHandCursor);
    connect(updBtn, &QPushButton::clicked, this, [this]() { checkUpdates(true); });
    auto* quitBtn = new QPushButton(QStringLiteral("Sair"), m_settingsFooterBand);
    quitBtn->setObjectName(QStringLiteral("iconBtn"));
    quitBtn->setCursor(Qt::PointingHandCursor);
    quitBtn->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 11px; padding: 4px 8px;"));
    connect(quitBtn, &QPushButton::clicked, this, &MainWindow::quitApplication);
    ftr->addWidget(m_statusLabel, 1);
    ftr->addWidget(updBtn);
    ftr->addWidget(quitBtn);
    root->addWidget(m_settingsFooterBand);

    return view;
}

QWidget* MainWindow::buildConfirmOverlay() {
    auto* overlay = new QFrame();
    overlay->setStyleSheet(QStringLiteral("background-color: rgba(12,12,16,220);"));
    auto* outer = new QVBoxLayout(overlay);
    outer->setContentsMargins(14, 14, 14, 14);
    outer->addStretch(1);

    auto* box = new QFrame(overlay);
    box->setStyleSheet(QStringLiteral(
        "QFrame { background-color: rgba(23,23,28,247); border: 1px solid rgba(245,158,11,153); border-radius: 12px; }"));
    auto* bl = new QVBoxLayout(box);
    bl->setContentsMargins(14, 12, 14, 12);
    bl->setSpacing(8);

    auto* hdr = new QHBoxLayout();
    auto* warn = new QLabel(box);
    warn->setPixmap(Icons::renderGlyph(GlyphId::Warning, 15, QColor(251, 191, 36)));
    warn->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    m_confirmTitleLabel = new QLabel(QStringLiteral("Confirmar ação"), box);
    m_confirmTitleLabel->setStyleSheet(QStringLiteral("color: #F2F2F5; font-size: 12.5px; font-weight: 600; background: transparent; border: none;"));
    hdr->addWidget(warn);
    hdr->addWidget(m_confirmTitleLabel, 1);
    bl->addLayout(hdr);

    m_confirmBodyLabel = new QLabel(box);
    m_confirmBodyLabel->setWordWrap(true);
    m_confirmBodyLabel->setStyleSheet(QStringLiteral("color: #C0C0CC; font-size: 10.3px; background: transparent; border: none;"));
    bl->addWidget(m_confirmBodyLabel);

    auto* btns = new QHBoxLayout();
    btns->setSpacing(10);
    auto* cancelBtn = new QPushButton(QStringLiteral("Cancelar"), box);
    cancelBtn->setObjectName(QStringLiteral("pillBtn"));
    cancelBtn->setFixedHeight(30);
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &MainWindow::closeConfirmOverlay);
    m_confirmOkBtn = new QPushButton(QStringLiteral("Confirmar"), box);
    m_confirmOkBtn->setFixedHeight(30);
    m_confirmOkBtn->setCursor(Qt::PointingHandCursor);
    m_confirmOkBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #D97706; border: none; border-radius: 7px; color: #FFFFFF; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: #F59E0B; }"));
    connect(m_confirmOkBtn, &QPushButton::clicked, this, [this]() {
        auto act = std::move(m_pendingConfirmAction);
        closeConfirmOverlay();
        if (act) act();
    });
    btns->addWidget(cancelBtn, 1);
    btns->addWidget(m_confirmOkBtn, 1);
    bl->addLayout(btns);

    outer->addWidget(box);
    outer->addStretch(1);
    return overlay;
}

void MainWindow::switchToSettingsView() {
    closeOutputDevicesPanel();
    updateInstallStatusUi();
    refreshAutoAudioDevicesUi();
    m_settingsOpen = true;
    m_viewStack->setCurrentWidget(m_settingsView);
    positionBottomRight();
}

void MainWindow::switchToMixerView(bool /*instant*/) {
    m_settingsOpen = false;
    cancelRecordHotkey();
    closeConfirmOverlay();
    m_viewStack->setCurrentWidget(m_mixerView);
    positionBottomRight();
}

void MainWindow::onOpacityChanged(int pct) {
    const int clamped = std::clamp(pct, 65, 100);
    m_opacityPercentLabel->setText(QStringLiteral("%1%").arg(clamped));
    m_settings.settings().alpha = clamped / 100.0;
    setWindowOpacity(m_settings.settings().alpha);
    scheduleSaveSettings();
}

void MainWindow::updateRestoreHiddenButton() {
    const size_t count = m_settings.settings().hiddenApps.size();
    if (count > 0) {
        m_restoreHiddenBtn->setText(QStringLiteral("Restaurar apps ocultos (%1)").arg(count));
        m_restoreHiddenBtn->show();
    } else {
        m_restoreHiddenBtn->hide();
    }
}

void MainWindow::toggleAutostartFromTray() {
    const bool next = !InstallationService::isAutostartEnabled();
    if (InstallationService::setAutostart(next)) {
        m_autostartCheck->setChecked(next);
    }
}

QPushButton* MainWindow::getHotkeyButton(int id) const {
    if (id == HotkeyService::OpenHotkeyId) return m_openHotkeyBtn;
    if (id == HotkeyService::MicMuteHotkeyId) return m_micHotkeyBtn;
    return m_cycleOutputHotkeyBtn;
}

std::function<void()> MainWindow::getHotkeyCallback(int id) {
    if (id == HotkeyService::OpenHotkeyId) return [this]() { toggleFlyout(); };
    if (id == HotkeyService::MicMuteHotkeyId) return [this]() { toggleGlobalMicMute(); };
    return [this]() { cycleOutputDevice(); };
}

void MainWindow::startRecordingHotkey(int hotkeyId) {
    if (m_recordingHotkeyId == hotkeyId) {
        cancelRecordHotkey();
        return;
    }
    if (m_recordingHotkeyId != 0) cancelRecordHotkey();

    m_hotkey.unregisterHotkey(hotkeyId, false);
    m_recordingHotkeyId = hotkeyId;
    if (auto* btn = getHotkeyButton(hotkeyId)) {
        btn->setText(QStringLiteral("Pressione a tecla..."));
        btn->setObjectName(QStringLiteral("accentBtn"));
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    }
    m_statusLabel->setText(QStringLiteral("Pressione 1 botão especial ou combinação (Esc cancela)."));
}

void MainWindow::cancelRecordHotkey() {
    if (m_recordingHotkeyId == 0) return;
    const int id = m_recordingHotkeyId;
    m_recordingHotkeyId = 0;
    const auto& s = m_settings.settings();
    const QString prev = id == HotkeyService::OpenHotkeyId ? s.hotkey
                       : id == HotkeyService::MicMuteHotkeyId ? s.micMuteHotkey
                       : s.cycleOutputHotkey;
    if (!prev.isEmpty()) m_hotkey.registerHotkey(id, prev, getHotkeyCallback(id));
    refreshHotkeyButtons();
}

void MainWindow::clearHotkey(int hotkeyId) {
    m_recordingHotkeyId = 0;
    m_hotkey.unregisterHotkey(hotkeyId);
    auto& s = m_settings.settings();
    if (hotkeyId == HotkeyService::OpenHotkeyId) s.hotkey.clear();
    else if (hotkeyId == HotkeyService::MicMuteHotkeyId) s.micMuteHotkey.clear();
    else s.cycleOutputHotkey.clear();
    m_settings.saveSettings();
    refreshHotkeyButtons();
    m_statusLabel->setText(QStringLiteral("Atalho desativado."));
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    const int key = event->key();
    if (m_recordingHotkeyId == 0) {
        if (key == Qt::Key_Escape) {
            if (m_confirmOpen) closeConfirmOverlay();
            else if (m_settingsOpen) switchToMixerView();
            else hideFlyout();
            event->accept();
            return;
        }
        QWidget::keyPressEvent(event);
        return;
    }

    event->accept();
    if (key == Qt::Key_Escape) {
        cancelRecordHotkey();
        m_statusLabel->setText(QStringLiteral("Gravação cancelada."));
        return;
    }

    if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Shift || key == Qt::Key_Meta || key == Qt::Key_AltGr) {
        return;
    }

    QStringList parts;
    const auto mods = event->modifiers();
    if (mods & Qt::ControlModifier) parts.append(QStringLiteral("Ctrl"));
    if (mods & Qt::AltModifier) parts.append(QStringLiteral("Alt"));
    if (mods & Qt::ShiftModifier) parts.append(QStringLiteral("Shift"));
    if (mods & Qt::MetaModifier) parts.append(QStringLiteral("Win"));

    const QString keyName = QKeySequence(key).toString(QKeySequence::PortableText);
    if (keyName.isEmpty()) return;
    parts.append(keyName);
    const QString combo = parts.join(QLatin1Char('+'));

    const int id = m_recordingHotkeyId;
    m_recordingHotkeyId = 0;
    auto cb = getHotkeyCallback(id);
    const auto [ok, msg] = m_hotkey.registerHotkey(id, combo, cb);
    if (ok) {
        const QString saved = m_hotkey.getHotkeyLabel(id);
        auto& s = m_settings.settings();
        if (id == HotkeyService::OpenHotkeyId) s.hotkey = saved;
        else if (id == HotkeyService::MicMuteHotkeyId) s.micMuteHotkey = saved;
        else s.cycleOutputHotkey = saved;
        m_settings.saveSettings();
        m_statusLabel->setText(msg);
        m_osd.showNotification(GlyphId::Keyboard, QStringLiteral("Atalho salvo: %1").arg(saved), {}, OsdTone::Success);
    } else {
        const auto& s = m_settings.settings();
        const QString prev = id == HotkeyService::OpenHotkeyId ? s.hotkey
                           : id == HotkeyService::MicMuteHotkeyId ? s.micMuteHotkey
                           : s.cycleOutputHotkey;
        if (!prev.isEmpty()) m_hotkey.registerHotkey(id, prev, cb);
        m_statusLabel->setText(msg);
    }
    refreshHotkeyButtons();
}

void MainWindow::refreshHotkeyButtons() {
    auto updateBtn = [this](QPushButton* btn, int id) {
        if (!btn) return;
        const QString lbl = m_hotkey.getHotkeyLabel(id);
        btn->setObjectName(QStringLiteral("pillBtn"));
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
        btn->setText(lbl.isEmpty() ? QStringLiteral("Clique para definir") : lbl);
    };
    updateBtn(m_openHotkeyBtn, HotkeyService::OpenHotkeyId);
    updateBtn(m_micHotkeyBtn, HotkeyService::MicMuteHotkeyId);
    updateBtn(m_cycleOutputHotkeyBtn, HotkeyService::CycleOutputHotkeyId);

    const QString cycleLbl = m_hotkey.getHotkeyLabel(HotkeyService::CycleOutputHotkeyId);
    m_autoAudioShortcutBtn->setText(cycleLbl.isEmpty()
                                        ? QStringLiteral("Atalho Fone ↔ Caixa: definir")
                                        : QStringLiteral("Atalho Fone ↔ Caixa: %1").arg(cycleLbl));
}

void MainWindow::updateInstallStatusUi() {
    const auto st = InstallationService::getInstallStatus();
    if (st.isInstalled) {
        m_installModeBadgeLabel->setText(QStringLiteral("Instalado"));
        m_installModeBadgeLabel->setStyleSheet(QStringLiteral("color: #10B981; font-size: 9.2px; font-weight: 600; background: transparent; border: none;"));
        m_installStatusDetailLabel->setText(QStringLiteral("Registrado em %1 e no Menu de Aplicativos.").arg(st.installDir));
        m_installLinuxBtn->setText(QStringLiteral("Recriar Atalhos"));
        m_installLinuxBtn->setObjectName(QStringLiteral("pillBtn"));
        m_uninstallLinuxBtn->setText(QStringLiteral("Desinstalar Mixers"));
        m_uninstallLinuxBtn->setStyleSheet(QStringLiteral("color: #FBBF24;"));
    } else {
        m_installModeBadgeLabel->setText(QStringLiteral("Modo Portátil"));
        m_installModeBadgeLabel->setStyleSheet(QStringLiteral("color: #9A9AA6; font-size: 9.2px; font-weight: 600; background: transparent; border: none;"));
        m_installStatusDetailLabel->setText(QStringLiteral("Instale em ~/.local/bin, Menu de Aplicativos e Área de Trabalho sem precisar de sudo."));
        m_installLinuxBtn->setText(QStringLiteral("Instalar no Linux"));
        m_installLinuxBtn->setObjectName(QStringLiteral("accentBtn"));
        m_uninstallLinuxBtn->setText(st.hasDesktopShortcut ? QStringLiteral("Atualizar Atalhos") : QStringLiteral("Atalho Área Trab."));
        m_uninstallLinuxBtn->setStyleSheet(QString());
    }
    m_installLinuxBtn->style()->unpolish(m_installLinuxBtn);
    m_installLinuxBtn->style()->polish(m_installLinuxBtn);
}

void MainWindow::onInstallLinuxClicked() {
    const auto st = InstallationService::getInstallStatus();
    if (st.isInstalled) {
        const auto [ok, msg] = InstallationService::createShortcuts(true, true, st.installedExePath);
        updateInstallStatusUi();
        m_osd.showNotification(ok ? GlyphId::Check : GlyphId::Warning, msg, {}, ok ? OsdTone::Success : OsdTone::Warning);
        return;
    }

    const auto res = InstallationService::installFromCurrentExecutable(true);
    updateInstallStatusUi();
    if (res.ok) {
        m_osd.showNotification(GlyphId::InstallBox, QStringLiteral("Mixers instalado no Linux!"),
                               QStringLiteral("Disponível no Menu de Aplicativos e Área de Trabalho"), OsdTone::Success);
        if (res.shouldRelaunch) {
            QProcess::startDetached(res.installedExe, { QStringLiteral("--install-handoff") });
            quitApplication();
        }
    } else {
        m_osd.showNotification(GlyphId::Warning, QStringLiteral("Falha ao instalar"), res.message, OsdTone::Warning);
    }
}

void MainWindow::onUninstallOrShortcutClicked() {
    const auto st = InstallationService::getInstallStatus();
    if (!st.isInstalled) {
        const auto [ok, msg] = InstallationService::createShortcuts(true, true);
        updateInstallStatusUi();
        m_osd.showNotification(ok ? GlyphId::Check : GlyphId::Warning, msg, {}, ok ? OsdTone::Success : OsdTone::Warning);
        return;
    }

    showConfirmOverlay(
        QStringLiteral("Desinstalar Mixers?"),
        QStringLiteral("Remove o Mixers de ~/.local/bin, exclui atalhos do Menu e Área de Trabalho, remove inicialização automática e dados salvos."),
        QStringLiteral("Desinstalar limpo"),
        [this]() {
            InstallationService::uninstallClean(true);
            quitApplication();
        });
}

void MainWindow::showConfirmOverlay(const QString& title, const QString& body, const QString& confirmLabel, std::function<void()> onConfirm) {
    m_confirmTitleLabel->setText(title);
    m_confirmBodyLabel->setText(body);
    m_confirmOkBtn->setText(confirmLabel);
    m_pendingConfirmAction = std::move(onConfirm);
    m_confirmOpen = true;
    m_confirmOverlay->setGeometry(m_rootBorder->rect());
    m_confirmOverlay->raise();
    m_confirmOverlay->show();
}

void MainWindow::closeConfirmOverlay() {
    m_confirmOpen = false;
    m_pendingConfirmAction = nullptr;
    if (m_confirmOverlay) m_confirmOverlay->hide();
}

void MainWindow::checkUpdates(bool manual) {
    if (manual) {
        if (!m_isVisible) showFlyout();
        m_statusLabel->setText(QStringLiteral("Verificando atualizações..."));
    }
    m_updateService.checkForUpdate();
}

void MainWindow::onUpdateNowClicked() {
    if (!m_pendingUpdate.has_value()) return;
    QDesktopServices::openUrl(QUrl(m_pendingUpdate->releaseUrl));
    m_statusLabel->setText(QStringLiteral("Abrindo página da release v%1...").arg(m_pendingUpdate->version));
}

} // namespace Mixers
