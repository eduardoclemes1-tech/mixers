#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

namespace Mixers {

struct UpdateInfo {
    QString version;
    QString downloadUrl;
    QString releaseUrl;
};

class UpdateService : public QObject {
    Q_OBJECT
public:
    explicit UpdateService(QObject* parent = nullptr);

    void checkForUpdate();
    static bool isNewer(const QString& latest, const QString& current);

signals:
    void updateAvailable(const UpdateInfo& info);
    void upToDate();
    void checkFailed(const QString& errorMessage);

private:
    QNetworkAccessManager m_nam;
};

} // namespace Mixers
