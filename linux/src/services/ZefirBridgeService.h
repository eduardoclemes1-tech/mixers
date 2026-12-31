#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <optional>

namespace Mixers {

class ZefirBridgeService : public QObject {
    Q_OBJECT
public:
    struct BridgeState {
        bool gameModeActive = false;
        int senderPid = 0;
        int duckBackgroundPercent = 20;
        QString activeGameProcess;
    };

    explicit ZefirBridgeService(QObject* parent = nullptr);
    ~ZefirBridgeService() override;

    void start();
    void stop();

    static QString bridgeFilePath();
    static std::optional<BridgeState> readCurrentState();
    static bool isProcessAlive(int pid);

signals:
    void stateChanged(const ZefirBridgeService::BridgeState& state);

private slots:
    void onFileChanged();

private:
    QFileSystemWatcher m_watcher;
    bool m_running = false;
};

} // namespace Mixers
