#include "services/MediaInfoService.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QVariantMap>

namespace Mixers {

QString MediaInfoService::findActivePlayerService(bool* outIsPlaying) {
    if (outIsPlaying) *outIsPlaying = false;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return {};

    auto* iface = bus.interface();
    if (!iface) return {};
    const QDBusReply<QStringList> namesReply = iface->registeredServiceNames();
    if (!namesReply.isValid()) return {};

    QString firstAvailable;
    for (const QString& svc : namesReply.value()) {
        if (!svc.startsWith(QStringLiteral("org.mpris.MediaPlayer2."))) continue;
        if (firstAvailable.isEmpty()) firstAvailable = svc;

        QDBusInterface props(
            svc,
            QStringLiteral("/org/mpris/MediaPlayer2"),
            QStringLiteral("org.freedesktop.DBus.Properties"),
            bus);
        if (!props.isValid()) continue;

        const QDBusReply<QVariant> statusReply = props.call(
            QStringLiteral("Get"),
            QStringLiteral("org.mpris.MediaPlayer2.Player"),
            QStringLiteral("PlaybackStatus"));
        if (statusReply.isValid() && statusReply.value().toString() == QStringLiteral("Playing")) {
            if (outIsPlaying) *outIsPlaying = true;
            return svc;
        }
    }
    return firstAvailable;
}

MediaStateInfo MediaInfoService::getCurrentMediaState() {
    MediaStateInfo info;
    const QString svc = findActivePlayerService(&info.isPlaying);
    if (svc.isEmpty()) return info;

    auto bus = QDBusConnection::sessionBus();
    QDBusInterface props(
        svc,
        QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        bus);
    if (!props.isValid()) return info;

    const QDBusReply<QVariant> metaReply = props.call(
        QStringLiteral("Get"),
        QStringLiteral("org.mpris.MediaPlayer2.Player"),
        QStringLiteral("Metadata"));
    if (!metaReply.isValid()) return info;

    QVariantMap meta;
    const QVariant raw = metaReply.value();
    if (raw.canConvert<QDBusArgument>()) {
        raw.value<QDBusArgument>() >> meta;
    } else {
        meta = raw.toMap();
    }

    const QString title = meta.value(QStringLiteral("xesam:title")).toString().trimmed();
    QString artist;
    const QVariant artistVar = meta.value(QStringLiteral("xesam:artist"));
    if (artistVar.typeId() == QMetaType::QStringList) {
        artist = artistVar.toStringList().join(QStringLiteral(", ")).trimmed();
    } else {
        artist = artistVar.toString().trimmed();
    }

    if (!title.isEmpty()) {
        if (!artist.isEmpty() && !title.contains(artist, Qt::CaseInsensitive)) {
            info.title = artist + QStringLiteral(" — ") + title;
        } else {
            info.title = title;
        }
    }
    return info;
}

void MediaInfoService::sendPlayPause() {
    const QString svc = findActivePlayerService();
    if (svc.isEmpty()) return;
    QDBusInterface player(
        svc,
        QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.mpris.MediaPlayer2.Player"),
        QDBusConnection::sessionBus());
    if (player.isValid()) player.asyncCall(QStringLiteral("PlayPause"));
}

void MediaInfoService::sendNext() {
    const QString svc = findActivePlayerService();
    if (svc.isEmpty()) return;
    QDBusInterface player(
        svc,
        QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.mpris.MediaPlayer2.Player"),
        QDBusConnection::sessionBus());
    if (player.isValid()) player.asyncCall(QStringLiteral("Next"));
}

void MediaInfoService::sendPrevious() {
    const QString svc = findActivePlayerService();
    if (svc.isEmpty()) return;
    QDBusInterface player(
        svc,
        QStringLiteral("/org/mpris/MediaPlayer2"),
        QStringLiteral("org.mpris.MediaPlayer2.Player"),
        QDBusConnection::sessionBus());
    if (player.isValid()) player.asyncCall(QStringLiteral("Previous"));
}

} // namespace Mixers
