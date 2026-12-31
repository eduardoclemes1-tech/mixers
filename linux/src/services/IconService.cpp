#include "services/IconService.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>

namespace Mixers {

namespace {

QMutex g_iconMutex;
QHash<QString, QPixmap> g_iconCache;
bool g_desktopIconsLoaded = false;
QHash<QString, QString> g_desktopIconMap;
constexpr int kMaxCacheEntries = 200;

QString extractExecBase(const QString& execLine) {
    const QStringList tokens = execLine.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& t : tokens) {
        if (t == QStringLiteral("env") || t.contains(QLatin1Char('=')) || t.startsWith(QLatin1Char('%'))) continue;
        return QFileInfo(t.mid(t.startsWith(QLatin1Char('"')) ? 1 : 0).remove(QLatin1Char('"'))).fileName().toLower();
    }
    return {};
}

void ensureDesktopIconsIndex() {
    if (g_desktopIconsLoaded) return;
    g_desktopIconsLoaded = true;

    const QString home = QDir::homePath();
    const QStringList dirs = {
        home + QStringLiteral("/.local/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications"),
        home + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
        QStringLiteral("/var/lib/flatpak/exports/share/applications")
    };

    for (const QString& dirPath : dirs) {
        if (!QDir(dirPath).exists()) continue;
        QDirIterator it(dirPath, { QStringLiteral("*.desktop") }, QDir::Files);
        while (it.hasNext()) {
            QFile f(it.next());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            bool inMain = false;
            QString icon;
            QString execBin;
            QTextStream in(&f);
            while (!in.atEnd()) {
                const QString line = in.readLine().trimmed();
                if (line.startsWith(QLatin1Char('['))) {
                    if (inMain) break;
                    inMain = (line == QStringLiteral("[Desktop Entry]"));
                    continue;
                }
                if (!inMain) continue;
                if (line.startsWith(QStringLiteral("Icon="))) icon = line.mid(5).trimmed();
                else if (line.startsWith(QStringLiteral("Exec=")) && execBin.isEmpty()) execBin = extractExecBase(line.mid(5));
            }
            if (!icon.isEmpty() && !execBin.isEmpty() && !g_desktopIconMap.contains(execBin)) {
                g_desktopIconMap.insert(execBin, icon);
            }
        }
    }
}

QStringList candidateThemeIcons(const QString& appId, const QString& iconName) {
    QStringList out;
    if (!iconName.isEmpty()) out.append(iconName);

    static const QHash<QString, QStringList> aliases = {
        { QStringLiteral("firefox"), { QStringLiteral("firefox"), QStringLiteral("org.mozilla.firefox") } },
        { QStringLiteral("chrome"), { QStringLiteral("google-chrome"), QStringLiteral("chromium") } },
        { QStringLiteral("chromium"), { QStringLiteral("chromium"), QStringLiteral("google-chrome") } },
        { QStringLiteral("brave"), { QStringLiteral("brave-browser"), QStringLiteral("brave-desktop") } },
        { QStringLiteral("msedge"), { QStringLiteral("microsoft-edge"), QStringLiteral("edge") } },
        { QStringLiteral("discord"), { QStringLiteral("discord"), QStringLiteral("com.discordapp.Discord") } },
        { QStringLiteral("discordptb"), { QStringLiteral("discord-ptb") } },
        { QStringLiteral("discordcanary"), { QStringLiteral("discord-canary") } },
        { QStringLiteral("vesktop"), { QStringLiteral("vesktop"), QStringLiteral("dev.vencord.Vesktop") } },
        { QStringLiteral("armcord"), { QStringLiteral("armcord") } },
        { QStringLiteral("spotify"), { QStringLiteral("spotify"), QStringLiteral("spotify-client"), QStringLiteral("com.spotify.Client") } },
        { QStringLiteral("steam"), { QStringLiteral("steam"), QStringLiteral("com.valvesoftware.Steam") } },
        { QStringLiteral("obs"), { QStringLiteral("com.obsproject.Studio"), QStringLiteral("obs") } },
        { QStringLiteral("vlc"), { QStringLiteral("vlc"), QStringLiteral("org.videolan.VLC") } },
        { QStringLiteral("mpv"), { QStringLiteral("mpv"), QStringLiteral("io.mpv.Mpv") } },
        { QStringLiteral("telegram"), { QStringLiteral("telegram"), QStringLiteral("org.telegram.desktop") } },
        { QStringLiteral("slack"), { QStringLiteral("slack"), QStringLiteral("com.slack.Slack") } },
        { QStringLiteral("zoom"), { QStringLiteral("Zoom"), QStringLiteral("us.zoom.Zoom") } },
        { QStringLiteral("ms-teams"), { QStringLiteral("teams-for-linux"), QStringLiteral("teams") } },
        { QStringLiteral("teamspeak"), { QStringLiteral("teamspeak3"), QStringLiteral("com.teamspeak.TeamSpeak") } },
        { QStringLiteral("ts3client_linux_amd64"), { QStringLiteral("teamspeak3") } },
        { QStringLiteral("ts5client_linux_amd64"), { QStringLiteral("teamspeak") } },
        { QStringLiteral("zen"), { QStringLiteral("zen-browser"), QStringLiteral("zen") } },
        { QStringLiteral("librewolf"), { QStringLiteral("librewolf"), QStringLiteral("io.gitlab.librewolf-community") } },
        { QStringLiteral("heroic"), { QStringLiteral("heroic"), QStringLiteral("com.heroicgameslauncher.hgl") } },
        { QStringLiteral("lutris"), { QStringLiteral("lutris"), QStringLiteral("net.lutris.Lutris") } }
    };

    const QString lowerId = appId.toLower();
    if (aliases.contains(lowerId)) {
        out.append(aliases.value(lowerId));
    }
    if (!lowerId.isEmpty()) out.append(lowerId);
    return out;
}

QPixmap loadIconPixmap(const QString& iconSpec, int size) {
    if (iconSpec.isEmpty()) return {};
    if (QFileInfo::exists(iconSpec)) {
        QPixmap pm(iconSpec);
        if (!pm.isNull()) {
            return pm.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    }
    const QIcon icon = QIcon::fromTheme(iconSpec);
    if (!icon.isNull()) {
        return icon.pixmap(size, size);
    }
    return {};
}

} // namespace

QPixmap IconService::getAppIcon(const QString& appId, const QString& exePath, const QString& iconName, int size) {
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(appId, exePath, iconName).arg(size);
    if (appId.isEmpty() && exePath.isEmpty() && iconName.isEmpty()) return {};

    QMutexLocker locker(&g_iconMutex);
    auto it = g_iconCache.find(key);
    if (it != g_iconCache.end()) return it.value();

    ensureDesktopIconsIndex();

    QPixmap found;
    // 1. Direct PulseAudio icon_name or candidate aliases
    for (const QString& cand : candidateThemeIcons(appId, iconName)) {
        found = loadIconPixmap(cand, size);
        if (!found.isNull()) break;
    }

    // 2. .desktop index by binary name
    if (found.isNull() && !exePath.isEmpty()) {
        const QString bin = QFileInfo(exePath).fileName().toLower();
        const QString deskIcon = g_desktopIconMap.value(bin);
        if (!deskIcon.isEmpty()) found = loadIconPixmap(deskIcon, size);
    }
    if (found.isNull() && !appId.isEmpty()) {
        const QString deskIcon = g_desktopIconMap.value(appId.toLower());
        if (!deskIcon.isEmpty()) found = loadIconPixmap(deskIcon, size);
    }

    if (g_iconCache.size() >= kMaxCacheEntries) {
        g_iconCache.clear();
    }
    g_iconCache.insert(key, found);
    return found;
}

void IconService::clearCache() {
    QMutexLocker locker(&g_iconMutex);
    g_iconCache.clear();
}

} // namespace Mixers
