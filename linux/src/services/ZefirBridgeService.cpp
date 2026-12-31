#include "services/ZefirBridgeService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <csignal>

namespace Mixers {

ZefirBridgeService::ZefirBridgeService(QObject* parent) : QObject(parent) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &ZefirBridgeService::onFileChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &ZefirBridgeService::onFileChanged);
}

ZefirBridgeService::~ZefirBridgeService() {
    stop();
}

QString ZefirBridgeService::bridgeFilePath() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/zefir/bridge_state.json");
}

std::optional<ZefirBridgeService::BridgeState> ZefirBridgeService::readCurrentState() {
    const QString path = bridgeFilePath();
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return std::nullopt;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) return std::nullopt;

    const QJsonObject o = doc.object();
    BridgeState s;
    s.gameModeActive = o.value(QStringLiteral("GameModeActive")).toBool(false);
    s.senderPid = o.value(QStringLiteral("SenderPid")).toInt(0);
    s.duckBackgroundPercent = o.value(QStringLiteral("DuckBackgroundPercent")).toInt(20);
    s.activeGameProcess = o.value(QStringLiteral("ActiveGameProcess")).toString();
    return s;
}

bool ZefirBridgeService::isProcessAlive(int pid) {
    if (pid <= 0) return false;
    return ::kill(pid, 0) == 0;
}

void ZefirBridgeService::start() {
    if (m_running) return;
    m_running = true;
    const QString path = bridgeFilePath();
    const QString dir = QFileInfo(path).absolutePath();
    // Only watch if Zefir directory already exists (0% overhead otherwise)
    if (QDir(dir).exists()) {
        m_watcher.addPath(dir);
        if (QFileInfo::exists(path)) m_watcher.addPath(path);
    }
}

void ZefirBridgeService::stop() {
    if (!m_running) return;
    m_running = false;
    const QStringList files = m_watcher.files();
    const QStringList dirs = m_watcher.directories();
    if (!files.isEmpty()) m_watcher.removePaths(files);
    if (!dirs.isEmpty()) m_watcher.removePaths(dirs);
}

void ZefirBridgeService::onFileChanged() {
    if (!m_running) return;
    const QString path = bridgeFilePath();
    if (QFileInfo::exists(path) && !m_watcher.files().contains(path)) {
        m_watcher.addPath(path);
    }
    const auto st = readCurrentState();
    emit stateChanged(st.value_or(BridgeState{}));
}

} // namespace Mixers
