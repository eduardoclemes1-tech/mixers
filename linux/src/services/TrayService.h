#pragma once

#include <QAction>
#include <QColor>
#include <QHash>
#include <QIcon>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <functional>

namespace Mixers {

class TrayService : public QObject {
    Q_OBJECT
public:
    TrayService(
        std::function<void()> onToggle,
        std::function<void()> onToggleMicMute,
        std::function<void()> onCycleOutput,
        std::function<void()> onToggleAutostart,
        std::function<bool()> isAutostart,
        std::function<void()> onCheckUpdates,
        std::function<void()> onQuit,
        std::function<void(int)> onTrayWheelDelta = nullptr,
        QObject* parent = nullptr);
    ~TrayService() override;

    void updateIconState(bool masterMuted, bool micMuted);
    void refreshAccentColors(const QColor& accent);
    void show();

    static QIcon createWindowIcon(const QColor& accent);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QIcon getOrCreateIcon(bool masterMuted, bool micMuted);

    QSystemTrayIcon m_tray;
    QMenu m_menu;
    QAction* m_autostartAction = nullptr;
    std::function<void()> m_onToggle;
    std::function<bool()> m_isAutostart;
    std::function<void(int)> m_onTrayWheelDelta;
    QColor m_accent{ 0, 120, 212 };
    QHash<int, QIcon> m_iconCache;
    int m_currentStateKey = -1;
};

} // namespace Mixers
