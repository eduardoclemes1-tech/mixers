#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Mixers {

struct ProcessSnapEntry {
    uint32_t pid = 0;
    uint32_t parentPid = 0;
    QString exeName;
    QString exePath;
    QString cmdlineExe; // Extracted .exe name for Wine/Proton apps
    bool isSteamOrProtonGame = false;
};

struct OpenAppInfo {
    QString appId;
    QString displayName;
    QString exePath;
    QString iconName;
};

using ProcessSnapshot = std::unordered_map<uint32_t, ProcessSnapEntry>;

class OpenAppsService {
public:
    static ProcessSnapshot captureProcessSnapshot();
    static QString getProcessExePathSafe(uint32_t pid);
    static QString extractWindowsExeFromCmdline(const QByteArray& rawCmdline);
    static QString extractExecBinary(const QString& execLine);

    static std::tuple<uint32_t, QString, QString> resolveHostProcess(
        uint32_t pid,
        const QString& rawName,
        const QString& exePath,
        const ProcessSnapshot& procSnapshot);

    static std::pair<QString, QString> normalizeAppIdentity(const QString& rawName);
    static bool isIgnoredShellApp(const QString& appId);
    static bool isHostedAudioHelper(const QString& processName);
    static bool isExcludedGameLauncherOrHelper(const QString& name);
    static QString findRunningSteamOrProtonGame(const ProcessSnapshot& snap);

    static std::vector<OpenAppInfo> listOpenApps(const ProcessSnapshot* existingSnapshot = nullptr);
    static std::vector<uint32_t> listX11WindowPids();
};

class WindowEventWatcher : public QObject {
    Q_OBJECT
public:
    explicit WindowEventWatcher(QObject* parent = nullptr);
    ~WindowEventWatcher() override;

    void start();
    void stop();

signals:
    void appsChanged();

private slots:
    void poll();

private:
    QTimer m_timer;
    QSet<QString> m_lastAppIds;
    bool m_running = false;
};

} // namespace Mixers
