#include "controls/OsdWindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPropertyAnimation>
#include <QScreen>
#include <QVariantMap>
#include <algorithm>

namespace Mixers {

namespace {
constexpr int kMaxVisibleToasts = 3;
}

OsdWindow::OsdWindow(QWidget* parent) : QWidget(parent) {
    const bool isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    Qt::WindowFlags flags = Qt::FramelessWindowHint |
                            Qt::WindowStaysOnTopHint |
                            Qt::WindowDoesNotAcceptFocus |
                            Qt::WindowTransparentForInput;
    // On Wayland, Qt::ToolTip maps as an xdg_popup requiring a transientParent; use Qt::Window instead
    flags |= isWayland ? Qt::Window : Qt::ToolTip;
    setWindowFlags(flags);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(6);
    m_layout->setAlignment(Qt::AlignRight | Qt::AlignBottom);
}

void OsdWindow::applyTheme(const FluentThemePalette& theme) {
    m_accentColor = theme.accent;
    m_bgColor = QColor(theme.headerBand.red(), theme.headerBand.green(), theme.headerBand.blue(), 242);
}

QColor OsdWindow::toneColor(OsdTone tone) const {
    switch (tone) {
    case OsdTone::Success: return QColor(16, 185, 129);
    case OsdTone::Audio:   return QColor(56, 189, 248);
    case OsdTone::Warning: return QColor(251, 191, 36);
    case OsdTone::Accent:
    default:               return m_accentColor;
    }
}

void OsdWindow::showMessage(GlyphId icon, const QString& title, const QString& groupKey) {
    showNotification(icon, title, {}, OsdTone::Accent, groupKey);
}

QString OsdWindow::glyphToDesktopIconName(GlyphId id) {
    switch (id) {
    case GlyphId::Headset:      return QStringLiteral("audio-headphones");
    case GlyphId::Speaker:      return QStringLiteral("audio-speakers");
    case GlyphId::SpeakerMuted: return QStringLiteral("audio-volume-muted");
    case GlyphId::Mic:          return QStringLiteral("microphone-sensitivity-high");
    case GlyphId::MicMuted:     return QStringLiteral("microphone-sensitivity-muted");
    case GlyphId::Warning:      return QStringLiteral("dialog-warning");
    default:                    return QStringLiteral("mixers");
    }
}

bool OsdWindow::trySendDbusNotification(GlyphId icon,
                                        const QString& title,
                                        const QString& subtitle,
                                        OsdTone tone,
                                        const QString& groupKey) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    auto* iface = bus.interface();
    if (!iface || !iface->isServiceRegistered(QStringLiteral("org.freedesktop.Notifications"))) {
        return false;
    }

    const quint32 replacesId = groupKey.isEmpty() ? 0u : m_dbusNotificationIds.value(groupKey, 0u);
    const QString appIcon = glyphToDesktopIconName(icon);
    QVariantMap hints;
    hints.insert(QStringLiteral("transient"), true);
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("mixers"));
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue<uchar>(tone == OsdTone::Warning ? 1 : 0));
    const int expireMs = subtitle.trimmed().isEmpty() ? 1800 : 2500;

    QDBusInterface notify(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        bus);
    if (!notify.isValid()) return false;

    QDBusPendingCall call = notify.asyncCall(
        QStringLiteral("Notify"),
        QStringLiteral("Mixers"),
        replacesId,
        appIcon,
        title,
        subtitle,
        QStringList{},
        hints,
        expireMs);

    if (!groupKey.isEmpty()) {
        auto* watcher = new QDBusPendingCallWatcher(call, this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, groupKey](QDBusPendingCallWatcher* w) {
            QDBusPendingReply<quint32> reply = *w;
            if (reply.isValid()) {
                m_dbusNotificationIds.insert(groupKey, reply.value());
            }
            w->deleteLater();
        });
    }
    return true;
}

void OsdWindow::showNotification(GlyphId icon,
                                 const QString& title,
                                 const QString& subtitle,
                                 OsdTone tone,
                                 const QString& groupKey) {
    if (!m_enabled) return;

    // Prefer native desktop notification daemon (Noctalia / SwayNC / Dunst / Mako)
    // so Wayland tiling compositors NEVER open a tiled window/tab for OSD toasts.
    if (trySendDbusNotification(icon, title, subtitle, tone, groupKey)) {
        return;
    }

    const QColor col = toneColor(tone);
    const QString colCss = ThemeService::colorToRgbaCss(col);

    // Update existing toast with matching groupKey in-place
    if (!groupKey.isEmpty()) {
        for (ToastEntry* existing : m_toasts) {
            if (!existing->isClosing && existing->groupKey == groupKey) {
                existing->stripe->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 2px;").arg(colCss));
                existing->iconLabel->setPixmap(Icons::renderGlyph(icon, 16, col));
                existing->titleLabel->setText(title);
                if (!subtitle.trimmed().isEmpty()) {
                    existing->subtitleLabel->setText(subtitle);
                    existing->subtitleLabel->setVisible(true);
                } else {
                    existing->subtitleLabel->setVisible(false);
                }
                existing->timer->stop();
                existing->timer->setInterval(subtitle.trimmed().isEmpty() ? 1650 : 2400);
                existing->timer->start();
                repositionBottomRight();
                return;
            }
        }
    }

    while (static_cast<int>(m_toasts.size()) >= kMaxVisibleToasts) {
        removeToastImmediately(m_toasts.front());
    }

    auto* card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame#osdCard { background-color: %1; border: 1px solid rgba(255,255,255,64); border-radius: 8px; }")
        .arg(ThemeService::colorToRgbaCss(m_bgColor)));
    card->setObjectName(QStringLiteral("osdCard"));

    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(7, 8, 13, 8);
    row->setSpacing(10);

    auto* stripe = new QWidget(card);
    stripe->setFixedWidth(3);
    stripe->setMinimumHeight(20);
    stripe->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 2px;").arg(colCss));

    auto* iconLabel = new QLabel(card);
    iconLabel->setPixmap(Icons::renderGlyph(icon, 16, col));
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setStyleSheet(QStringLiteral("background: transparent; border: none;"));

    auto* textWrap = new QWidget(card);
    textWrap->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    auto* textLayout = new QVBoxLayout(textWrap);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(1);

    auto* titleLabel = new QLabel(title, textWrap);
    titleLabel->setStyleSheet(QStringLiteral("color: #FFFFFF; font-size: 12px; font-weight: 600; background: transparent; border: none;"));
    titleLabel->setMaximumWidth(285);
    textLayout->addWidget(titleLabel);

    auto* subLabel = new QLabel(subtitle, textWrap);
    subLabel->setStyleSheet(QStringLiteral("color: #B8B8C4; font-size: 10px; background: transparent; border: none;"));
    subLabel->setMaximumWidth(285);
    subLabel->setVisible(!subtitle.trimmed().isEmpty());
    textLayout->addWidget(subLabel);

    row->addWidget(stripe);
    row->addWidget(iconLabel);
    row->addWidget(textWrap);

    auto* effect = new QGraphicsOpacityEffect(card);
    effect->setOpacity(0.0);
    card->setGraphicsEffect(effect);

    auto* entry = new ToastEntry();
    entry->groupKey = groupKey;
    entry->card = card;
    entry->iconLabel = iconLabel;
    entry->titleLabel = titleLabel;
    entry->subtitleLabel = subLabel;
    entry->stripe = stripe;
    entry->timer = new QTimer(this);
    entry->timer->setSingleShot(true);
    entry->timer->setInterval(subtitle.trimmed().isEmpty() ? 1650 : 2400);
    connect(entry->timer, &QTimer::timeout, this, [this, entry]() { dismissToast(entry); });

    m_toasts.push_back(entry);
    m_layout->addWidget(card, 0, Qt::AlignRight);

    show();
    repositionBottomRight();

    auto* fadeIn = new QPropertyAnimation(effect, "opacity", card);
    fadeIn->setDuration(130);
    fadeIn->setStartValue(0.0);
    fadeIn->setEndValue(0.97);
    fadeIn->start(QAbstractAnimation::DeleteWhenStopped);

    entry->timer->start();
}

void OsdWindow::dismissToast(ToastEntry* entry) {
    if (!entry || entry->isClosing) return;
    entry->isClosing = true;
    entry->timer->stop();

    auto* effect = qobject_cast<QGraphicsOpacityEffect*>(entry->card->graphicsEffect());
    if (!effect) {
        removeToastImmediately(entry);
        return;
    }

    auto* fadeOut = new QPropertyAnimation(effect, "opacity", entry->card);
    fadeOut->setDuration(160);
    fadeOut->setStartValue(effect->opacity());
    fadeOut->setEndValue(0.0);
    connect(fadeOut, &QPropertyAnimation::finished, this, [this, entry]() {
        removeToastImmediately(entry);
    });
    fadeOut->start(QAbstractAnimation::DeleteWhenStopped);
}

void OsdWindow::removeToastImmediately(ToastEntry* entry) {
    if (!entry) return;
    entry->timer->stop();
    auto it = std::find(m_toasts.begin(), m_toasts.end(), entry);
    if (it != m_toasts.end()) m_toasts.erase(it);
    m_layout->removeWidget(entry->card);
    entry->card->deleteLater();
    entry->timer->deleteLater();
    delete entry;

    if (m_toasts.empty()) {
        hide();
    } else {
        repositionBottomRight();
    }
}

void OsdWindow::repositionBottomRight() {
    adjustSize();
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect area = screen->availableGeometry();
    move(area.right() - width() - 14, area.bottom() - height() - 14);
}

} // namespace Mixers
