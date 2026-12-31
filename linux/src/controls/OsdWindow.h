#pragma once

#include "controls/Icons.h"
#include "services/ThemeService.h"

#include <QColor>
#include <QHash>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <vector>

namespace Mixers {

enum class OsdTone {
    Accent,
    Success,
    Audio,
    Warning
};

class OsdWindow : public QWidget {
    Q_OBJECT
public:
    explicit OsdWindow(QWidget* parent = nullptr);

    void setNotificationsEnabled(bool enabled) { m_enabled = enabled; }
    bool notificationsEnabled() const { return m_enabled; }

    void applyTheme(const FluentThemePalette& theme);
    void showMessage(GlyphId icon, const QString& title, const QString& groupKey = {});
    void showNotification(GlyphId icon,
                          const QString& title,
                          const QString& subtitle = {},
                          OsdTone tone = OsdTone::Accent,
                          const QString& groupKey = {});

    static QString glyphToDesktopIconName(GlyphId id);

private:
    bool trySendDbusNotification(GlyphId icon,
                                 const QString& title,
                                 const QString& subtitle,
                                 OsdTone tone,
                                 const QString& groupKey);
    struct ToastEntry {
        QString groupKey;
        QWidget* card = nullptr;
        QLabel* iconLabel = nullptr;
        QLabel* titleLabel = nullptr;
        QLabel* subtitleLabel = nullptr;
        QWidget* stripe = nullptr;
        QTimer* timer = nullptr;
        bool isClosing = false;
    };

    QColor toneColor(OsdTone tone) const;
    void dismissToast(ToastEntry* entry);
    void removeToastImmediately(ToastEntry* entry);
    void repositionBottomRight();

    QVBoxLayout* m_layout = nullptr;
    std::vector<ToastEntry*> m_toasts;
    QHash<QString, quint32> m_dbusNotificationIds;
    QColor m_bgColor{ 22, 22, 26, 242 };
    QColor m_accentColor{ 0, 120, 212 };
    bool m_enabled = true;
};

} // namespace Mixers
