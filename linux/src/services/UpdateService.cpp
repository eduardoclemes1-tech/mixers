#include "services/UpdateService.h"
#include "AppLog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QVersionNumber>

namespace Mixers {

UpdateService::UpdateService(QObject* parent) : QObject(parent) {}

bool UpdateService::isNewer(const QString& latest, const QString& current) {
    QString l = latest.trimmed();
    QString c = current.trimmed();
    if (l.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) l.remove(0, 1);
    if (c.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) c.remove(0, 1);
    return QVersionNumber::compare(QVersionNumber::fromString(l), QVersionNumber::fromString(c)) > 0;
}

void UpdateService::checkForUpdate() {
    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/%2/releases/latest")
                       .arg(QLatin1String(AppOwner), QLatin1String(AppRepo)));
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    req.setRawHeader("User-Agent", QByteArray("Mixers-Linux/") + AppVersion);
    req.setTransferTimeout(12000);

    QNetworkReply* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFailed(reply->errorString());
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            emit checkFailed(QStringLiteral("Resposta inválida da API do GitHub."));
            return;
        }

        const QJsonObject root = doc.object();
        const QString tag = root.value(QStringLiteral("tag_name")).toString().trimmed();
        if (tag.isEmpty()) {
            emit upToDate();
            return;
        }

        QString cleanVer = tag;
        if (cleanVer.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) cleanVer.remove(0, 1);
        if (!isNewer(cleanVer, QLatin1String(AppVersion))) {
            emit upToDate();
            return;
        }

        const QString releaseUrl = root.value(QStringLiteral("html_url")).toString(
            QStringLiteral("https://github.com/%1/%2/releases").arg(QLatin1String(AppOwner), QLatin1String(AppRepo)));
        QString downloadUrl = releaseUrl;

        const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
        for (const auto& val : assets) {
            const QJsonObject a = val.toObject();
            const QString name = a.value(QStringLiteral("name")).toString();
            const QString dl = a.value(QStringLiteral("browser_download_url")).toString();
            if (!dl.isEmpty() && name.contains(QStringLiteral("linux"), Qt::CaseInsensitive)) {
                downloadUrl = dl;
                break;
            }
        }

        emit updateAvailable(UpdateInfo{ cleanVer, downloadUrl, releaseUrl });
    });
}

} // namespace Mixers
