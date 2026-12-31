#include "services/TrayService.h"
#include "controls/Icons.h"

#include <QEvent>
#include <QWheelEvent>

namespace Mixers {

TrayService::TrayService(
    std::function<void()> onToggle,
    std::function<void()> onToggleMicMute,
    std::function<void()> onCycleOutput,
    std::function<void()> onToggleAutostart,
    std::function<bool()> isAutostart,
    std::function<void()> onCheckUpdates,
    std::function<void()> onQuit,
    std::function<void(int)> onTrayWheelDelta,
    QObject* parent)
    : QObject(parent)
    , m_onToggle(std::move(onToggle))
    , m_isAutostart(std::move(isAutostart))
    , m_onTrayWheelDelta(std::move(onTrayWheelDelta)) {

    m_menu.setStyleSheet(QStringLiteral(
        "QMenu { background-color: #18181D; color: #F2F2F5; border: 1px solid rgba(255,255,255,48); border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 14px; border-radius: 5px; }"
        "QMenu::item:selected { background-color: rgba(255,255,255,28); }"
        "QMenu::separator { height: 1px; background: rgba(255,255,255,24); margin: 4px 8px; }"));

    m_menu.addAction(QStringLiteral("Abrir / Ocultar Mixers"), this, [this]() {
        if (m_onToggle) m_onToggle();
    });
    m_menu.addAction(QStringLiteral("Mutar / Desmutar Microfone"), this, [cb = std::move(onToggleMicMute)]() { cb(); });
    m_menu.addAction(QStringLiteral("Alternar saída de áudio"), this, [cb = std::move(onCycleOutput)]() { cb(); });
    m_menu.addSeparator();

    m_autostartAction = m_menu.addAction(QStringLiteral("Iniciar com o Linux"));
    m_autostartAction->setCheckable(true);
    m_autostartAction->setChecked(m_isAutostart ? m_isAutostart() : false);
    connect(m_autostartAction, &QAction::triggered, this, [this, cb = std::move(onToggleAutostart)]() {
        cb();
        if (m_isAutostart) m_autostartAction->setChecked(m_isAutostart());
    });

    m_menu.addAction(QStringLiteral("Verificar atualizações"), this, [cb = std::move(onCheckUpdates)]() { cb(); });
    m_menu.addSeparator();
    m_menu.addAction(QStringLiteral("Sair"), this, [cb = std::move(onQuit)]() { cb(); });

    connect(&m_menu, &QMenu::aboutToShow, this, [this]() {
        if (m_isAutostart) m_autostartAction->setChecked(m_isAutostart());
    });

    m_tray.setContextMenu(&m_menu);
    m_tray.setIcon(getOrCreateIcon(false, false));
    m_tray.setToolTip(QStringLiteral("Mixers — Controle de Som"));
    m_currentStateKey = 0;

    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (m_onToggle) m_onToggle();
        }
    });

    m_tray.installEventFilter(this);
}

TrayService::~TrayService() {
    m_tray.hide();
}

void TrayService::show() {
    m_tray.show();
}

bool TrayService::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &m_tray && event->type() == QEvent::Wheel && m_onTrayWheelDelta) {
        auto* we = static_cast<QWheelEvent*>(event);
        const int dy = we->angleDelta().y();
        if (dy != 0) {
            m_onTrayWheelDelta(dy > 0 ? 4 : -4);
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void TrayService::updateIconState(bool masterMuted, bool micMuted) {
    const int key = (masterMuted ? 1 : 0) | (micMuted ? 2 : 0);
    if (key == m_currentStateKey) return;
    m_currentStateKey = key;

    m_tray.setIcon(getOrCreateIcon(masterMuted, micMuted));
    if (masterMuted && micMuted) {
        m_tray.setToolTip(QStringLiteral("Mixers — Som e Mic mutados"));
    } else if (masterMuted) {
        m_tray.setToolTip(QStringLiteral("Mixers — Som geral mutado"));
    } else if (micMuted) {
        m_tray.setToolTip(QStringLiteral("Mixers — Microfone mutado"));
    } else {
        m_tray.setToolTip(QStringLiteral("Mixers — Controle de Som"));
    }
}

void TrayService::refreshAccentColors(const QColor& accent) {
    m_accent = accent;
    m_iconCache.clear();
    const bool masterMuted = (m_currentStateKey & 1) != 0;
    const bool micMuted = (m_currentStateKey & 2) != 0;
    m_tray.setIcon(getOrCreateIcon(masterMuted, micMuted));
}

QIcon TrayService::getOrCreateIcon(bool masterMuted, bool micMuted) {
    const int key = (masterMuted ? 1 : 0) | (micMuted ? 2 : 0);
    if (m_iconCache.contains(key)) return m_iconCache.value(key);

    QIcon icon(Icons::renderMixersIcon(masterMuted, micMuted, m_accent, 64));
    m_iconCache.insert(key, icon);
    return icon;
}

QIcon TrayService::createWindowIcon(const QColor& accent) {
    return QIcon(Icons::renderMixersIcon(false, false, accent, 64));
}

} // namespace Mixers
