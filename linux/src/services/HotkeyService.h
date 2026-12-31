#pragma once

#include <QAbstractNativeEventFilter>
#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <Qt>
#include <functional>
#include <utility>

namespace Mixers {

class HotkeyService : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    static constexpr int OpenHotkeyId = 0x4D49;        // "MI"
    static constexpr int MicMuteHotkeyId = 0x4D4D;     // "MM"
    static constexpr int CycleOutputHotkeyId = 0x4D4F; // "MO"

    explicit HotkeyService(QObject* parent = nullptr);
    ~HotkeyService() override;

    void attach();
    QString getHotkeyLabel(int id) const;
    bool isPortalActive() const { return m_portalSessionActive; }

    std::pair<bool, QString> registerHotkey(int id, const QString& hotkeyStr, std::function<void()> callback);
    void unregisterHotkey(int id, bool syncCompositor = true);
    void unregisterAll();

    static bool tryParseHotkey(const QString& input, Qt::KeyboardModifiers& outMods, int& outKey, QString& outNormalized);
    static QString toUmbrielChord(const QString& normalized);
    static QString updateUmbrielKeybind(const QString& content, const QString& cliFlag, const QString& hotkeyLabel, const QString& exePath);

protected:
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

private slots:
    void onPortalActivated(const QDBusObjectPath& sessionHandle, const QString& shortcutId, qulonglong timestamp, const QVariantMap& options);

private:
    struct X11Binding {
        int id = 0;
        unsigned long keysym = 0;
        unsigned int keycode = 0;
        unsigned int mods = 0;
    };

    void trySetupX11();
    void trySetupWaylandPortal();
    void teardownX11();
    bool grabX11Key(int id, Qt::KeyboardModifiers mods, int qtKey);
    void ungrabX11Key(int id);
    bool syncUmbrielKeybind(int id, const QString& normalizedLabel, QString& outError) const;

    QHash<int, std::function<void()>> m_callbacks;
    QHash<int, QString> m_registeredLabels;
    QHash<int, X11Binding> m_x11Bindings;

    void* m_xDisplay = nullptr; // Display*
    bool m_isWayland = false;
    bool m_portalSessionActive = false;
    bool m_filterInstalled = false;
};

} // namespace Mixers
