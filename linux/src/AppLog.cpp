#include "AppLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>

namespace Mixers {

namespace {
QMutex g_logMutex;
constexpr qint64 kMaxLogBytes = 512 * 1024;
constexpr qint64 kKeepBytes = 128 * 1024;

void writeLine(const char* level, const QString& context, const QString& message) {
    QMutexLocker locker(&g_logMutex);
    const QString dirPath = AppLog::configDir();
    QDir().mkpath(dirPath);

    const QString path = AppLog::logFilePath();
    QFileInfo fi(path);
    if (fi.exists() && fi.size() > kMaxLogBytes) {
        QFile readFile(path);
        if (readFile.open(QIODevice::ReadOnly)) {
            QByteArray data = readFile.readAll();
            readFile.close();
            const qint64 keepFrom = qMax<qint64>(0, data.size() - kKeepBytes);
            QFile writeFile(path);
            if (writeFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                writeFile.write(data.mid(static_cast<int>(keepFrom)));
                writeFile.close();
            }
        }
    }

    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        const QString line = QStringLiteral("[%1] [%2] %3: %4\n").arg(ts, QLatin1String(level), context, message);
        file.write(line.toUtf8());
        file.close();
    }
}
} // namespace

QString AppLog::configDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config");
    }
    return base + QStringLiteral("/mixers");
}

QString AppLog::logFilePath() {
    return configDir() + QStringLiteral("/mixers.log");
}

void AppLog::logError(const QString& context, const QString& message) {
    writeLine("ERROR", context, message);
}

void AppLog::logInfo(const QString& context, const QString& message) {
    writeLine("INFO", context, message);
}

} // namespace Mixers
