#include "services/IconService.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QImageReader>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>

namespace Mixers {

namespace {

QMutex g_iconMutex;
QHash<QString, QPixmap> g_iconCache;
bool g_desktopIconsLoaded = false;
QHash<QString, QString> g_desktopIconMap;
bool g_iconFilesLoaded = false;
bool g_svgSupported = false;
QHash<QString, QString> g_iconFileMap;
QHash<QString, int> g_iconFilePriority;
constexpr int kMaxCacheEntries = 200;

QString extractExecBase(const QString& execLine) {
    QString s = execLine.trimmed();
    if (s.isEmpty()) return {};
    QStringList tokens;
    QString cur;
    bool inQuotes = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (c == QLatin1Char('"')) {
            inQuotes = !inQuotes;
        } else if (c.isSpace() && !inQuotes) {
            if (!cur.isEmpty()) {
                tokens.append(cur);
                cur.clear();
            }
        } else {
            cur.append(c);
        }
    }
    if (!cur.isEmpty()) tokens.append(cur);

    for (const QString& tok : tokens) {
        if (tok == QStringLiteral("env") || tok.contains(QLatin1Char('=')) || tok.startsWith(QLatin1Char('%'))) continue;
        return QFileInfo(tok).fileName().toLower();
    }
    return {};
}

void insertDesktopAlias(const QString& rawKey, const QString& icon) {
    const QString key = rawKey.trimmed().toLower();
    if (key.isEmpty() || icon.isEmpty()) return;
    if (!g_desktopIconMap.contains(key)) {
        g_desktopIconMap.insert(key, icon);
    }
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
            const QString filePath = it.next();
            QFile f(filePath);
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            bool inMain = false;
            QString icon;
            QString execBin;
            QString wmClass;
            QString appName;
            QTextStream in(&f);
            while (!in.atEnd()) {
                const QString line = in.readLine().trimmed();
                if (line.startsWith(QLatin1Char('['))) {
                    if (inMain) break;
                    inMain = (line == QStringLiteral("[Desktop Entry]"));
                    continue;
                }
                if (!inMain || line.startsWith(QLatin1Char('#'))) continue;
                if (line.startsWith(QStringLiteral("Icon=")) && icon.isEmpty()) {
                    icon = line.mid(5).trimmed();
                } else if (line.startsWith(QStringLiteral("Exec=")) && execBin.isEmpty()) {
                    execBin = extractExecBase(line.mid(5));
                } else if (line.startsWith(QStringLiteral("StartupWMClass=")) && wmClass.isEmpty()) {
                    wmClass = line.mid(15).trimmed();
                } else if (line.startsWith(QStringLiteral("Name=")) && appName.isEmpty()) {
                    appName = line.mid(5).trimmed();
                }
            }
            if (icon.isEmpty()) continue;

            if (!execBin.isEmpty() && execBin != QStringLiteral("flatpak") &&
                execBin != QStringLiteral("sh") && execBin != QStringLiteral("bash")) {
                insertDesktopAlias(execBin, icon);
            }
            if (!wmClass.isEmpty()) insertDesktopAlias(wmClass, icon);
            if (!appName.isEmpty()) insertDesktopAlias(appName, icon);

            const QString stem = QFileInfo(filePath).completeBaseName();
            insertDesktopAlias(stem, icon);
            const int lastDot = stem.lastIndexOf(QLatin1Char('.'));
            if (lastDot > 0 && lastDot + 1 < stem.size()) {
                insertDesktopAlias(stem.mid(lastDot + 1), icon);
            }
        }
    }
}

int iconPathScore(const QString& path) {
    const QString low = path.toLower();
    int score = 10;
    if (low.contains(QStringLiteral("/256x256/"))) score = 100;
    else if (low.contains(QStringLiteral("/512x512/"))) score = 96;
    else if (low.contains(QStringLiteral("/128x128@2/"))) score = 95;
    else if (low.contains(QStringLiteral("/128x128/"))) score = 88;
    else if (low.contains(QStringLiteral("/scalable/"))) score = g_svgSupported ? 92 : 0;
    else if (low.contains(QStringLiteral("/64x64@2/"))) score = 84;
    else if (low.contains(QStringLiteral("/64x64/"))) score = 70;
    else if (low.contains(QStringLiteral("/48x48/"))) score = 60;
    else if (low.contains(QStringLiteral("/32x32/"))) score = 40;
    if (low.endsWith(QStringLiteral(".png"))) score += 4;
    else if (low.endsWith(QStringLiteral(".svg"))) score += g_svgSupported ? 3 : -100;
    return score;
}

void scanIconDirectory(const QString& rootDir, bool svgSupported) {
    if (!QDir(rootDir).exists()) return;
    QStringList filters = { QStringLiteral("*.png"), QStringLiteral("*.xpm") };
    if (svgSupported) filters.append(QStringLiteral("*.svg"));
    QDirIterator it(rootDir, filters, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString stem = QFileInfo(path).completeBaseName().toLower();
        if (stem.isEmpty()) continue;
        const int score = iconPathScore(path);
        if (score <= 0) continue;
        auto pit = g_iconFilePriority.find(stem);
        if (pit == g_iconFilePriority.end() || score > pit.value()) {
            g_iconFilePriority.insert(stem, score);
            g_iconFileMap.insert(stem, path);
        }
    }
}

void ensureIconFilesIndex() {
    if (g_iconFilesLoaded) return;
    g_iconFilesLoaded = true;
    g_svgSupported = QImageReader::supportedImageFormats().contains("svg");

    const QString home = QDir::homePath();
    const QStringList roots = {
        home + QStringLiteral("/.local/share/icons/hicolor"),
        home + QStringLiteral("/.local/share/flatpak/exports/share/icons/hicolor"),
        QStringLiteral("/var/lib/flatpak/exports/share/icons/hicolor"),
        QStringLiteral("/usr/share/icons/hicolor"),
        QStringLiteral("/usr/share/pixmaps"),
        QStringLiteral("/usr/share/icons/Adwaita/scalable/apps")
    };
    for (const QString& root : roots) {
        scanIconDirectory(root, g_svgSupported);
    }

    // Also scan Flatpak appstream and installed app-info PNG icons (critical when qt6-svg is absent)
    const QStringList flatpakRoots = {
        home + QStringLiteral("/.local/share/flatpak"),
        QStringLiteral("/var/lib/flatpak")
    };
    for (const QString& fpRoot : flatpakRoots) {
        scanIconDirectory(fpRoot + QStringLiteral("/appstream"), g_svgSupported);
        const QString appsDir = fpRoot + QStringLiteral("/app");
        QDir d(appsDir);
        if (!d.exists()) continue;
        for (const QString& appId : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            scanIconDirectory(
                appsDir + QLatin1Char('/') + appId + QStringLiteral("/current/active/files/share/app-info/icons/flatpak"),
                g_svgSupported);
        }
    }
}

QStringList candidateThemeIcons(const QString& appId, const QString& iconName) {
    QStringList out;
    auto addUnique = [&out](const QString& s) {
        const QString trimmed = s.trimmed();
        if (!trimmed.isEmpty() && !out.contains(trimmed)) out.append(trimmed);
    };

    if (!iconName.isEmpty()) {
        addUnique(iconName);
        if (iconName.endsWith(QStringLiteral(" (deleted)"), Qt::CaseInsensitive)) {
            addUnique(iconName.left(iconName.size() - 10));
        }
    }

    static const QHash<QString, QStringList> aliases = {
        { QStringLiteral("antigravity"), { QStringLiteral("antigravity"), QStringLiteral("antigravity-app") } },
        { QStringLiteral("antigravity-app"), { QStringLiteral("antigravity"), QStringLiteral("antigravity-app") } },
        { QStringLiteral("zapzap"), { QStringLiteral("com.rtosta.zapzap"), QStringLiteral("zapzap"), QStringLiteral("whatsapp") } },
        { QStringLiteral("whatsapp"), { QStringLiteral("whatsapp"), QStringLiteral("com.rtosta.zapzap"), QStringLiteral("zapzap") } },
        { QStringLiteral("code"), { QStringLiteral("visual-studio-code"), QStringLiteral("code"), QStringLiteral("com.visualstudio.code") } },
        { QStringLiteral("vscode"), { QStringLiteral("visual-studio-code"), QStringLiteral("code"), QStringLiteral("com.visualstudio.code") } },
        { QStringLiteral("alacritty"), { QStringLiteral("Alacritty"), QStringLiteral("alacritty") } },
        { QStringLiteral("nautilus"), { QStringLiteral("org.gnome.Nautilus"), QStringLiteral("nautilus"), QStringLiteral("system-file-manager") } },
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

    const QString lowerId = appId.trimmed().toLower();
    if (aliases.contains(lowerId)) {
        for (const QString& a : aliases.value(lowerId)) addUnique(a);
    }
    addUnique(lowerId);
    return out;
}

QPixmap loadIconPixmap(const QString& iconSpec, int size) {
    if (iconSpec.isEmpty()) return {};
    ensureIconFilesIndex();

    if (QFileInfo::exists(iconSpec)) {
        const bool isSvg = iconSpec.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive);
        if (!isSvg || g_svgSupported) {
            QPixmap pm(iconSpec);
            if (!pm.isNull()) {
                return pm.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
    }
    QIcon icon = QIcon::fromTheme(iconSpec);
    if (icon.isNull() && iconSpec != iconSpec.toLower()) {
        icon = QIcon::fromTheme(iconSpec.toLower());
    }
    if (!icon.isNull()) {
        const QPixmap pm = icon.pixmap(size, size);
        if (!pm.isNull()) return pm;
    }

    const QString lower = iconSpec.toLower();
    QString filePath = g_iconFileMap.value(lower);
    if (filePath.isEmpty()) {
        const int lastDot = lower.lastIndexOf(QLatin1Char('.'));
        if (lastDot > 0 && lastDot + 1 < lower.size()) {
            filePath = g_iconFileMap.value(lower.mid(lastDot + 1));
        }
    }
    if (!filePath.isEmpty()) {
        QPixmap pm(filePath);
        if (!pm.isNull()) {
            return pm.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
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

    // 2. .desktop index by binary name, appId, or iconName
    auto tryDesktopKey = [&found, size](const QString& k) {
        if (!found.isNull() || k.isEmpty()) return;
        const QString deskIcon = g_desktopIconMap.value(k.toLower());
        if (!deskIcon.isEmpty()) found = loadIconPixmap(deskIcon, size);
    };

    if (!exePath.isEmpty()) {
        QString bin = QFileInfo(exePath).fileName();
        if (bin.endsWith(QStringLiteral(" (deleted)"), Qt::CaseInsensitive)) bin.chop(10);
        tryDesktopKey(bin);
    }
    tryDesktopKey(appId);
    tryDesktopKey(iconName);

    if (g_iconCache.size() >= kMaxCacheEntries) {
        g_iconCache.clear();
    }
    g_iconCache.insert(key, found);
    return found;
}

void IconService::clearCache() {
    QMutexLocker locker(&g_iconMutex);
    g_iconCache.clear();
    g_desktopIconsLoaded = false;
    g_desktopIconMap.clear();
    g_iconFilesLoaded = false;
    g_iconFileMap.clear();
    g_iconFilePriority.clear();
}

} // namespace Mixers
