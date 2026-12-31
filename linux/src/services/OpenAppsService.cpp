#include "services/OpenAppsService.h"
#include "services/SettingsService.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>
#include <QRegularExpression>
#include <unistd.h>

// X11 includes (after Qt headers to avoid macro clashes like None/Bool)
#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace Mixers {

namespace {

const CaseInsensitiveSet& hostedAudioHelpers() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("msedgewebview2"),
        QStringLiteral("steamwebhelper"),
        QStringLiteral("cefsharp.browsersubprocess"),
        QStringLiteral("qtwebengineprocess"),
        QStringLiteral("webviewhost"),
        QStringLiteral("wwahost"),
        QStringLiteral("chrome_crashpad_handler"),
        QStringLiteral("electron"),
        QStringLiteral("wine64-preloader"),
        QStringLiteral("wine-preloader"),
        QStringLiteral("wineserver"),
        QStringLiteral("reaper"),
        QStringLiteral("pressure-vessel-wrap"),
        QStringLiteral("bwrap"),
        QStringLiteral("xdg-dbus-proxy")
    };
    return s;
}

const CaseInsensitiveSet& systemHostAncestorsStrict() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("systemd"),
        QStringLiteral("init"),
        QStringLiteral("dbus-daemon"),
        QStringLiteral("dbus-broker"),
        QStringLiteral("bash"),
        QStringLiteral("zsh"),
        QStringLiteral("fish"),
        QStringLiteral("sh"),
        QStringLiteral("dash"),
        QStringLiteral("explorer"),
        QStringLiteral("svchost"),
        QStringLiteral("services"),
        QStringLiteral("sihost"),
        QStringLiteral("umbriel"),
        QStringLiteral("hyprland"),
        QStringLiteral("sway"),
        QStringLiteral("kwin_wayland"),
        QStringLiteral("kwin_x11"),
        QStringLiteral("gnome-shell"),
        QStringLiteral("plasmashell"),
        QStringLiteral("noctalia"),
        QStringLiteral("waybar"),
        QStringLiteral("polybar"),
        QStringLiteral("mutter"),
        QStringLiteral("niri"),
        QStringLiteral("labwc"),
        QStringLiteral("river")
    };
    return s;
}

const CaseInsensitiveSet& ignoredShellApps() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("mixers"),
        QStringLiteral("mixers_tests"),
        QStringLiteral("explorer"),
        QStringLiteral("shellexperiencehost"),
        QStringLiteral("startmenuexperiencehost"),
        QStringLiteral("searchhost"),
        QStringLiteral("searchapp"),
        QStringLiteral("textinputhost"),
        QStringLiteral("lockapp"),
        QStringLiteral("applicationframehost"),
        QStringLiteral("screenclippinghost"),
        QStringLiteral("systemsettings"),
        QStringLiteral("taskmgr"),
        QStringLiteral("msedgewebview2"),
        QStringLiteral("systemd"),
        QStringLiteral("dbus-daemon"),
        QStringLiteral("dbus-broker"),
        QStringLiteral("pipewire"),
        QStringLiteral("pipewire-pulse"),
        QStringLiteral("wireplumber"),
        QStringLiteral("pulseaudio"),
        QStringLiteral("xdg-desktop-portal"),
        QStringLiteral("xdg-desktop-portal-gtk"),
        QStringLiteral("xdg-desktop-portal-kde"),
        QStringLiteral("xdg-desktop-portal-wlr"),
        QStringLiteral("xdg-desktop-portal-hyprland"),
        QStringLiteral("xdg-desktop-portal-umbriel"),
        QStringLiteral("umbriel"),
        QStringLiteral("noctalia"),
        QStringLiteral("hyprland"),
        QStringLiteral("sway"),
        QStringLiteral("kwin_wayland"),
        QStringLiteral("kwin_x11"),
        QStringLiteral("gnome-shell"),
        QStringLiteral("plasmashell"),
        QStringLiteral("waybar"),
        QStringLiteral("polybar"),
        QStringLiteral("mako"),
        QStringLiteral("dunst"),
        QStringLiteral("swaync"),
        QStringLiteral("xwayland"),
        QStringLiteral("xorg"),
        QStringLiteral("polkit-gnome-authentication-agent-1"),
        QStringLiteral("polkit-kde-authentication-agent-1"),
        QStringLiteral("gnome-keyring-daemon"),
        QStringLiteral("kded6"),
        QStringLiteral("kded5"),
        QStringLiteral("kglobalacceld"),
        QStringLiteral("kactivitymanagerd"),
        QStringLiteral("arch-update-tray"),
        QStringLiteral("nm-applet"),
        QStringLiteral("blueman-applet"),
        QStringLiteral("udiskie"),
        QStringLiteral("rofi"),
        QStringLiteral("wofi"),
        QStringLiteral("fuzzel"),
        QStringLiteral("walker"),
        QStringLiteral("wlogout"),
        QStringLiteral("swayidle"),
        QStringLiteral("hypridle"),
        QStringLiteral("hyprpaper"),
        QStringLiteral("swww-daemon")
    };
    return s;
}

const CaseInsensitiveSet& nonAudioUtilityWindows() {
    static const CaseInsensitiveSet s = {
        QStringLiteral("snippingtool"),
        QStringLiteral("screensketch"),
        QStringLiteral("calculatorapp"),
        QStringLiteral("calculator"),
        QStringLiteral("gnome-calculator"),
        QStringLiteral("kcalc"),
        QStringLiteral("notepad"),
        QStringLiteral("gedit"),
        QStringLiteral("kate"),
        QStringLiteral("kwrite"),
        QStringLiteral("gnome-text-editor"),
        QStringLiteral("mousepad"),
        QStringLiteral("mspaint"),
        QStringLiteral("regedit"),
        QStringLiteral("alacritty"),
        QStringLiteral("kitty"),
        QStringLiteral("wezterm"),
        QStringLiteral("wezterm-gui"),
        QStringLiteral("foot"),
        QStringLiteral("konsole"),
        QStringLiteral("gnome-terminal"),
        QStringLiteral("gnome-terminal-server"),
        QStringLiteral("xterm"),
        QStringLiteral("tilix"),
        QStringLiteral("terminator"),
        QStringLiteral("ghostty"),
        QStringLiteral("rio"),
        QStringLiteral("nautilus"),
        QStringLiteral("dolphin"),
        QStringLiteral("thunar"),
        QStringLiteral("nemo"),
        QStringLiteral("pcmanfm"),
        QStringLiteral("pcmanfm-qt"),
        QStringLiteral("htop"),
        QStringLiteral("btop"),
        QStringLiteral("gnome-system-monitor"),
        QStringLiteral("plasma-systemmonitor"),
        QStringLiteral("pavucontrol"),
        QStringLiteral("helvum"),
        QStringLiteral("qpwgraph"),
        QStringLiteral("flameshot"),
        QStringLiteral("spectacle"),
        QStringLiteral("swappy"),
        QStringLiteral("code"),
        QStringLiteral("codium"),
        QStringLiteral("cursor"),
        QStringLiteral("antigravity"),
        QStringLiteral("zed"),
        QStringLiteral("zed-editor"),
        QStringLiteral("subl"),
        QStringLiteral("sublime_text"),
        QStringLiteral("obsidian"),
        QStringLiteral("bitwarden"),
        QStringLiteral("keepassxc"),
        QStringLiteral("1password"),
        QStringLiteral("gparted"),
        QStringLiteral("gnome-control-center"),
        QStringLiteral("systemsettings"),
        QStringLiteral("blueman-manager"),
        QStringLiteral("nm-connection-editor")
    };
    return s;
}

const CaseInsensitiveMap<std::pair<QString, QString>>& friendlyAppAliases() {
    static const CaseInsensitiveMap<std::pair<QString, QString>> m = {
        { QStringLiteral("whatsapp.root"), { QStringLiteral("whatsapp"), QStringLiteral("WhatsApp") } },
        { QStringLiteral("whatsapp"), { QStringLiteral("whatsapp"), QStringLiteral("WhatsApp") } },
        { QStringLiteral("discord"), { QStringLiteral("discord"), QStringLiteral("Discord") } },
        { QStringLiteral("discordptb"), { QStringLiteral("discordptb"), QStringLiteral("Discord PTB") } },
        { QStringLiteral("discord-ptb"), { QStringLiteral("discordptb"), QStringLiteral("Discord PTB") } },
        { QStringLiteral("discordcanary"), { QStringLiteral("discordcanary"), QStringLiteral("Discord Canary") } },
        { QStringLiteral("discord-canary"), { QStringLiteral("discordcanary"), QStringLiteral("Discord Canary") } },
        { QStringLiteral("vesktop"), { QStringLiteral("vesktop"), QStringLiteral("Vesktop") } },
        { QStringLiteral("armcord"), { QStringLiteral("armcord"), QStringLiteral("ArmCord") } },
        { QStringLiteral("ts3client_win64"), { QStringLiteral("ts3client_win64"), QStringLiteral("TeamSpeak 3") } },
        { QStringLiteral("ts3client_linux_amd64"), { QStringLiteral("ts3client_linux_amd64"), QStringLiteral("TeamSpeak 3") } },
        { QStringLiteral("ts5client_win64"), { QStringLiteral("ts5client_win64"), QStringLiteral("TeamSpeak 5") } },
        { QStringLiteral("ts5client_linux_amd64"), { QStringLiteral("ts5client_linux_amd64"), QStringLiteral("TeamSpeak 5") } },
        { QStringLiteral("teamspeak"), { QStringLiteral("teamspeak"), QStringLiteral("TeamSpeak") } },
        { QStringLiteral("teamspeak3"), { QStringLiteral("teamspeak"), QStringLiteral("TeamSpeak 3") } },
        { QStringLiteral("ms-teams"), { QStringLiteral("ms-teams"), QStringLiteral("Microsoft Teams") } },
        { QStringLiteral("teams-for-linux"), { QStringLiteral("ms-teams"), QStringLiteral("Microsoft Teams") } },
        { QStringLiteral("msedge"), { QStringLiteral("msedge"), QStringLiteral("Microsoft Edge") } },
        { QStringLiteral("microsoft-edge"), { QStringLiteral("msedge"), QStringLiteral("Microsoft Edge") } },
        { QStringLiteral("chrome"), { QStringLiteral("chrome"), QStringLiteral("Google Chrome") } },
        { QStringLiteral("google-chrome"), { QStringLiteral("chrome"), QStringLiteral("Google Chrome") } },
        { QStringLiteral("google-chrome-stable"), { QStringLiteral("chrome"), QStringLiteral("Google Chrome") } },
        { QStringLiteral("chromium"), { QStringLiteral("chromium"), QStringLiteral("Chromium") } },
        { QStringLiteral("brave"), { QStringLiteral("brave"), QStringLiteral("Brave") } },
        { QStringLiteral("brave-browser"), { QStringLiteral("brave"), QStringLiteral("Brave") } },
        { QStringLiteral("firefox"), { QStringLiteral("firefox"), QStringLiteral("Firefox") } },
        { QStringLiteral("firefox-esr"), { QStringLiteral("firefox"), QStringLiteral("Firefox") } },
        { QStringLiteral("librewolf"), { QStringLiteral("librewolf"), QStringLiteral("LibreWolf") } },
        { QStringLiteral("zen-bin"), { QStringLiteral("zen"), QStringLiteral("Zen Browser") } },
        { QStringLiteral("zen"), { QStringLiteral("zen"), QStringLiteral("Zen Browser") } },
        { QStringLiteral("opera"), { QStringLiteral("opera"), QStringLiteral("Opera") } },
        { QStringLiteral("vivaldi"), { QStringLiteral("vivaldi"), QStringLiteral("Vivaldi") } },
        { QStringLiteral("vivaldi-bin"), { QStringLiteral("vivaldi"), QStringLiteral("Vivaldi") } },
        { QStringLiteral("spotify"), { QStringLiteral("spotify"), QStringLiteral("Spotify") } },
        { QStringLiteral("steam"), { QStringLiteral("steam"), QStringLiteral("Steam") } },
        { QStringLiteral("obs64"), { QStringLiteral("obs"), QStringLiteral("OBS Studio") } },
        { QStringLiteral("obs32"), { QStringLiteral("obs"), QStringLiteral("OBS Studio") } },
        { QStringLiteral("obs"), { QStringLiteral("obs"), QStringLiteral("OBS Studio") } },
        { QStringLiteral("vlc"), { QStringLiteral("vlc"), QStringLiteral("VLC") } },
        { QStringLiteral("mpv"), { QStringLiteral("mpv"), QStringLiteral("mpv") } },
        { QStringLiteral("applemusic"), { QStringLiteral("applemusic"), QStringLiteral("Apple Music") } },
        { QStringLiteral("telegram"), { QStringLiteral("telegram"), QStringLiteral("Telegram") } },
        { QStringLiteral("telegram-desktop"), { QStringLiteral("telegram"), QStringLiteral("Telegram") } },
        { QStringLiteral("leagueclientux"), { QStringLiteral("leagueclient"), QStringLiteral("League of Legends") } },
        { QStringLiteral("leagueclient"), { QStringLiteral("leagueclient"), QStringLiteral("League of Legends") } },
        { QStringLiteral("league of legends"), { QStringLiteral("league of legends"), QStringLiteral("League of Legends") } },
        { QStringLiteral("epicgameslauncher"), { QStringLiteral("epicgameslauncher"), QStringLiteral("Epic Games") } },
        { QStringLiteral("heroic"), { QStringLiteral("heroic"), QStringLiteral("Heroic Games") } },
        { QStringLiteral("lutris"), { QStringLiteral("lutris"), QStringLiteral("Lutris") } },
        { QStringLiteral("riotclientux"), { QStringLiteral("riotclient"), QStringLiteral("Riot Client") } },
        { QStringLiteral("riotclientservices"), { QStringLiteral("riotclientservices"), QStringLiteral("Riot Client") } },
        { QStringLiteral("xboxpcapp"), { QStringLiteral("xboxpcapp"), QStringLiteral("Xbox") } },
        { QStringLiteral("eadesktop"), { QStringLiteral("eadesktop"), QStringLiteral("EA App") } },
        { QStringLiteral("cs2"), { QStringLiteral("cs2"), QStringLiteral("CS2") } },
        { QStringLiteral("dota2"), { QStringLiteral("dota2"), QStringLiteral("Dota 2") } },
        { QStringLiteral("zoom"), { QStringLiteral("zoom"), QStringLiteral("Zoom") } },
        { QStringLiteral("slack"), { QStringLiteral("slack"), QStringLiteral("Slack") } },
        { QStringLiteral("element-desktop"), { QStringLiteral("element"), QStringLiteral("Element") } },
        { QStringLiteral("antigravity"), { QStringLiteral("antigravity"), QStringLiteral("Antigravity") } },
        { QStringLiteral("antigravity-app"), { QStringLiteral("antigravity"), QStringLiteral("Antigravity") } },
        { QStringLiteral("zapzap"), { QStringLiteral("zapzap"), QStringLiteral("ZapZap") } }
    };
    return m;
}

struct DesktopAppEntry {
    QString name;
    QString iconName;
};

QMutex g_desktopCacheMutex;
bool g_desktopCacheLoaded = false;
QHash<QString, DesktopAppEntry> g_desktopAppsByBin;

bool isInterpreterBinary(const QString& lowerName) {
    if (lowerName == QStringLiteral("python") ||
        lowerName == QStringLiteral("python2") ||
        lowerName == QStringLiteral("python3") ||
        lowerName.startsWith(QStringLiteral("python3.")) ||
        lowerName.startsWith(QStringLiteral("python2.")) ||
        lowerName == QStringLiteral("perl") ||
        lowerName == QStringLiteral("ruby") ||
        lowerName == QStringLiteral("node") ||
        lowerName == QStringLiteral("sh") ||
        lowerName == QStringLiteral("bash") ||
        lowerName == QStringLiteral("dash") ||
        lowerName == QStringLiteral("zsh")) {
        return true;
    }
    return false;
}

QString extractFirstScriptFromCmdline(const QByteArray& rawCmdline) {
    if (rawCmdline.isEmpty()) return {};
    const QList<QByteArray> parts = rawCmdline.split('\0');
    for (int i = 1; i < parts.size(); ++i) {
        const QString s = QString::fromUtf8(parts[i]).trimmed();
        if (s.isEmpty() || s.startsWith(QLatin1Char('-'))) continue;
        return QFileInfo(s).fileName();
    }
    return {};
}

QString lastDotSegment(const QString& id) {
    const int dot = id.lastIndexOf(QLatin1Char('.'));
    if (dot > 0 && dot + 1 < id.size()) return id.mid(dot + 1);
    return id;
}

} // namespace

QString OpenAppsService::extractExecBinary(const QString& execLine) {
    QString s = execLine.trimmed();
    if (s.isEmpty()) return {};
    // Strip env prefixes like "env FOO=bar cmd"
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

    int cmdIdx = -1;
    QString firstBin;
    for (int i = 0; i < tokens.size(); ++i) {
        const QString& tok = tokens[i];
        if (tok == QStringLiteral("env") || tok.contains(QLatin1Char('='))) continue;
        if (tok.startsWith(QLatin1Char('%'))) continue;
        cmdIdx = i;
        firstBin = QFileInfo(tok).fileName().toLower();
        break;
    }
    if (firstBin.isEmpty()) return {};

    // Handle Flatpak launcher entries: prefer --command=<bin>, fallback to app ID tail
    if (firstBin == QStringLiteral("flatpak")) {
        for (int i = cmdIdx + 1; i < tokens.size(); ++i) {
            const QString& tok = tokens[i];
            if (tok.startsWith(QStringLiteral("--command="))) {
                const QString c = QFileInfo(tok.mid(10)).fileName().toLower();
                if (!c.isEmpty()) return c;
            }
        }
        bool afterRun = false;
        for (int i = cmdIdx + 1; i < tokens.size(); ++i) {
            const QString& tok = tokens[i];
            if (tok == QStringLiteral("run")) {
                afterRun = true;
                continue;
            }
            if (!afterRun || tok.startsWith(QLatin1Char('-')) || tok.startsWith(QLatin1Char('@')) || tok.startsWith(QLatin1Char('%'))) {
                continue;
            }
            return lastDotSegment(tok).toLower();
        }
    }
    return firstBin;
}

namespace {

void insertDesktopAppKey(const QString& rawKey, const DesktopAppEntry& entry) {
    const QString key = rawKey.trimmed().toLower();
    if (key.isEmpty() || key == QStringLiteral("flatpak") || key == QStringLiteral("sh") || key == QStringLiteral("bash")) {
        return;
    }
    if (!g_desktopAppsByBin.contains(key)) {
        g_desktopAppsByBin.insert(key, entry);
    }
}

void ensureDesktopAppsCache() {
    QMutexLocker locker(&g_desktopCacheMutex);
    if (g_desktopCacheLoaded) return;
    g_desktopCacheLoaded = true;

    const QString home = QDir::homePath();
    const QStringList dirs = {
        home + QStringLiteral("/.local/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications"),
        home + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
        QStringLiteral("/var/lib/flatpak/exports/share/applications")
    };

    for (const QString& dirPath : dirs) {
        QDir d(dirPath);
        if (!d.exists()) continue;
        QDirIterator it(dirPath, { QStringLiteral("*.desktop") }, QDir::Files);
        while (it.hasNext()) {
            const QString filePath = it.next();
            QFile f(filePath);
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;

            bool inMain = false;
            bool noDisplay = false;
            bool terminal = false;
            QString type;
            QString name;
            QString icon;
            QString execBin;
            QString wmClass;
            QString flatpakId;

            QTextStream in(&f);
            while (!in.atEnd()) {
                const QString line = in.readLine().trimmed();
                if (line.startsWith(QLatin1Char('['))) {
                    if (inMain) break;
                    inMain = (line == QStringLiteral("[Desktop Entry]"));
                    continue;
                }
                if (!inMain || line.startsWith(QLatin1Char('#')) || !line.contains(QLatin1Char('='))) continue;

                const int eq = line.indexOf(QLatin1Char('='));
                const QString k = line.left(eq).trimmed();
                const QString v = line.mid(eq + 1).trimmed();
                if (k == QStringLiteral("Type")) type = v;
                else if (k == QStringLiteral("NoDisplay") && v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) noDisplay = true;
                else if (k == QStringLiteral("Terminal") && v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) terminal = true;
                else if (k == QStringLiteral("Name") && name.isEmpty()) name = v;
                else if (k == QStringLiteral("Icon") && icon.isEmpty()) icon = v;
                else if (k == QStringLiteral("Exec") && execBin.isEmpty()) execBin = OpenAppsService::extractExecBinary(v);
                else if (k == QStringLiteral("StartupWMClass") && wmClass.isEmpty()) wmClass = v;
                else if (k == QStringLiteral("X-Flatpak") && flatpakId.isEmpty()) flatpakId = v;
            }

            if (type == QStringLiteral("Application") && !noDisplay && !terminal) {
                const DesktopAppEntry entry{ name, icon };
                insertDesktopAppKey(execBin, entry);
                if (!wmClass.isEmpty()) insertDesktopAppKey(wmClass, entry);
                if (!flatpakId.isEmpty()) {
                    insertDesktopAppKey(flatpakId, entry);
                    insertDesktopAppKey(lastDotSegment(flatpakId), entry);
                }
            }
        }
    }
}

bool parseProcStat(const QString& statPath, uint32_t& outPpid, QString& outComm) {
    QFile f(statPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray data = f.readAll();
    const int lp = data.indexOf('(');
    const int rp = data.lastIndexOf(')');
    if (lp < 0 || rp <= lp) return false;

    outComm = QString::fromUtf8(data.mid(lp + 1, rp - lp - 1));
    const QByteArray rest = data.mid(rp + 2).trimmed();
    const QList<QByteArray> fields = rest.split(' ');
    if (fields.size() < 2) return false;
    bool ok = false;
    const uint32_t ppid = fields[1].toUInt(&ok);
    if (!ok) return false;
    outPpid = ppid;
    return true;
}

bool isScriptOrRuntimeBin(const QString& lowerName) {
    static const QStringList list = {
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("dash"), QStringLiteral("python"), QStringLiteral("python3"),
        QStringLiteral("perl"), QStringLiteral("env"), QStringLiteral("proton"),
        QStringLiteral("reaper"), QStringLiteral("pressure-vessel-wrap"),
        QStringLiteral("pressure-vessel-adverb"), QStringLiteral("bwrap"),
        QStringLiteral("wineserver"), QStringLiteral("wine64-preloader"),
        QStringLiteral("wine-preloader"), QStringLiteral("wine64"), QStringLiteral("wine")
    };
    return list.contains(lowerName);
}

} // namespace

bool OpenAppsService::isExcludedGameLauncherOrHelper(const QString& name) {
    const QString low = name.trimmed().toLower();
    if (low.isEmpty()) return true;
    static const QStringList exactExcludes = {
        QStringLiteral("steam"),
        QStringLiteral("steamwebhelper"),
        QStringLiteral("steamerrorreporter"),
        QStringLiteral("steamerrorreporter64"),
        QStringLiteral("crashhandler"),
        QStringLiteral("crashreporter"),
        QStringLiteral("unitycrashhandler64"),
        QStringLiteral("unitycrashhandler32"),
        QStringLiteral("ue4prereqsetup_x64"),
        QStringLiteral("battleye"),
        QStringLiteral("easyanticheat"),
        QStringLiteral("eac_launcher"),
        QStringLiteral("ubisoftconnect"),
        QStringLiteral("upc"),
        QStringLiteral("eadesktop"),
        QStringLiteral("eabackgroundservice"),
        QStringLiteral("epicgameslauncher"),
        QStringLiteral("riotclientservices"),
        QStringLiteral("riotclientux"),
        QStringLiteral("riotclientcrashhandler"),
        QStringLiteral("battle.net"),
        QStringLiteral("services"),
        QStringLiteral("svchost"),
        QStringLiteral("explorer"),
        QStringLiteral("conhost"),
        QStringLiteral("winedevice"),
        QStringLiteral("wineboot"),
        QStringLiteral("winemenubuilder"),
        QStringLiteral("plugplay"),
        QStringLiteral("rpcss"),
        QStringLiteral("tabtip"),
        QStringLiteral("start"),
        QStringLiteral("cmd"),
        QStringLiteral("rundll32"),
        QStringLiteral("regedit"),
        QStringLiteral("msiexec")
    };
    if (exactExcludes.contains(low)) return true;
    if (low.startsWith(QStringLiteral("wine")) ||
        low.startsWith(QStringLiteral("vcredist")) ||
        low.startsWith(QStringLiteral("dxsetup")) ||
        low.startsWith(QStringLiteral("dotnet")) ||
        low.contains(QStringLiteral("crashhandler")) ||
        low.contains(QStringLiteral("crashreporter")) ||
        low.contains(QStringLiteral("steamerrorreporter")) ||
        low.contains(QStringLiteral("updater")) ||
        low.endsWith(QStringLiteral("launcher"))) {
        return true;
    }
    return isScriptOrRuntimeBin(low);
}

QString OpenAppsService::findRunningSteamOrProtonGame(const ProcessSnapshot& snap) {
    for (const auto& [pid, entry] : snap) {
        if (!entry.isSteamOrProtonGame) continue;
        const QString candidate = !entry.cmdlineExe.isEmpty() ? entry.cmdlineExe : entry.exeName;
        if (!candidate.isEmpty() && !isExcludedGameLauncherOrHelper(candidate)) {
            return candidate;
        }
    }
    return {};
}

QString OpenAppsService::extractWindowsExeFromCmdline(const QByteArray& rawCmdline) {
    if (rawCmdline.isEmpty()) return {};
    const QList<QByteArray> parts = rawCmdline.split('\0');
    for (const QByteArray& part : parts) {
        if (part.isEmpty()) continue;
        const QString s = QString::fromUtf8(part).trimmed();
        if (s.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
            int sep = qMax(s.lastIndexOf(QLatin1Char('\\')), s.lastIndexOf(QLatin1Char('/')));
            const QString base = sep >= 0 ? s.mid(sep + 1) : s;
            const QString stem = base.left(base.size() - 4).trimmed();
            if (!stem.isEmpty() &&
                stem.compare(QStringLiteral("explorer"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("wineboot"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("winemenubuilder"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("services"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("winedevice"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("plugplay"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("svchost"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("rpcss"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("tabtip"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("conhost"), Qt::CaseInsensitive) != 0 &&
                stem.compare(QStringLiteral("steam"), Qt::CaseInsensitive) != 0) {
                return stem;
            }
        }
    }
    return {};
}

QString OpenAppsService::getProcessExePathSafe(uint32_t pid) {
    if (pid == 0) return {};
    const QFileInfo fi(QStringLiteral("/proc/%1/exe").arg(pid));
    if (fi.isSymLink()) {
        return fi.symLinkTarget();
    }
    return {};
}

ProcessSnapshot OpenAppsService::captureProcessSnapshot() {
    ProcessSnapshot map;
    QDir procDir(QStringLiteral("/proc"));
    const QStringList entries = procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QString& entry : entries) {
        bool ok = false;
        const uint32_t pid = entry.toUInt(&ok);
        if (!ok || pid == 0) continue;

        uint32_t ppid = 0;
        QString comm;
        if (!parseProcStat(QStringLiteral("/proc/%1/stat").arg(pid), ppid, comm)) continue;

        QString exePath = getProcessExePathSafe(pid);
        QString exeName;
        if (!exePath.isEmpty()) {
            exeName = QFileInfo(exePath).fileName();
            // Strip " (deleted)" suffix from replaced binaries
            if (exeName.endsWith(QStringLiteral(" (deleted)"))) {
                exeName.chop(10);
            }
        }
        if (exeName.isEmpty()) exeName = comm;

        // Resolve Python/interpreter-wrapped desktop apps (e.g. Flatpak ZapZap -> /usr/bin/python3.13 /app/bin/zapzap)
        if (isInterpreterBinary(exeName.toLower())) {
            if (!comm.isEmpty() && !isInterpreterBinary(comm.toLower())) {
                exeName = comm;
            } else {
                QFile cmdFile(QStringLiteral("/proc/%1/cmdline").arg(pid));
                if (cmdFile.open(QIODevice::ReadOnly)) {
                    const QString script = extractFirstScriptFromCmdline(cmdFile.read(4096));
                    if (!script.isEmpty() && !isInterpreterBinary(script.toLower())) {
                        exeName = script;
                    }
                }
            }
        }

        // Read cmdline for Wine/Proton/Steam/Shipping processes to identify real game executable
        QString cmdlineExe;
        QByteArray rawCmd;
        const bool inSteamApps = exePath.contains(QStringLiteral("/steamapps/common/"), Qt::CaseInsensitive);
        if (inSteamApps ||
            exeName.contains(QStringLiteral("wine"), Qt::CaseInsensitive) ||
            comm.contains(QStringLiteral(".exe"), Qt::CaseInsensitive) ||
            comm.contains(QStringLiteral("Shipping"), Qt::CaseInsensitive) ||
            exeName.compare(QStringLiteral("proton"), Qt::CaseInsensitive) == 0) {
            QFile cmdFile(QStringLiteral("/proc/%1/cmdline").arg(pid));
            if (cmdFile.open(QIODevice::ReadOnly)) {
                rawCmd = cmdFile.read(4096);
                cmdFile.close();
                cmdlineExe = extractWindowsExeFromCmdline(rawCmd);
                if (!cmdlineExe.isEmpty()) {
                    exeName = cmdlineExe;
                }
            }
        }

        // Handle truncated /proc/comm when exePath was unreadable
        if (exeName.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
            exeName.chop(4);
        }

        bool isGame = false;
        const bool cmdInSteamApps = !rawCmd.isEmpty() && rawCmd.contains("steamapps/common/");
        if (!cmdlineExe.isEmpty() && !isExcludedGameLauncherOrHelper(cmdlineExe) &&
            (inSteamApps || cmdInSteamApps ||
             exePath.contains(QStringLiteral("wine"), Qt::CaseInsensitive) ||
             exePath.contains(QStringLiteral("proton"), Qt::CaseInsensitive))) {
            isGame = true;
        } else if (inSteamApps && !isExcludedGameLauncherOrHelper(exeName)) {
            isGame = true;
        }

        map.emplace(pid, ProcessSnapEntry{ pid, ppid, exeName, exePath, cmdlineExe, isGame });
    }
    return map;
}

std::tuple<uint32_t, QString, QString> OpenAppsService::resolveHostProcess(
    uint32_t pid,
    const QString& rawName,
    const QString& exePath,
    const ProcessSnapshot& procSnapshot) {
    QString currentName = rawName;
    QString currentPath = exePath;

    auto selfIt = procSnapshot.find(pid);
    if (currentName.isEmpty() && selfIt != procSnapshot.end()) {
        currentName = selfIt->second.exeName;
        if (currentPath.isEmpty()) currentPath = selfIt->second.exePath;
    }

    if (!isHostedAudioHelper(currentName)) {
        return { pid, currentName, currentPath };
    }

    const auto& ancestors = systemHostAncestorsStrict();
    uint32_t curPid = pid;
    for (int depth = 0; depth < 8; ++depth) {
        auto it = procSnapshot.find(curPid);
        if (it == procSnapshot.end()) break;
        const uint32_t parentPid = it->second.parentPid;
        if (parentPid == 0 || parentPid == curPid) break;

        auto pit = procSnapshot.find(parentPid);
        if (pit == procSnapshot.end()) break;

        const QString pName = pit->second.exeName;
        if (pName.isEmpty() || ancestors.find(pName) != ancestors.end()) break;

        if (!isHostedAudioHelper(pName)) {
            const QString pExe = !pit->second.exePath.isEmpty() ? pit->second.exePath : getProcessExePathSafe(parentPid);
            return { parentPid, pName, !pExe.isEmpty() ? pExe : currentPath };
        }
        curPid = parentPid;
    }

    return { pid, currentName, currentPath };
}

std::pair<QString, QString> OpenAppsService::normalizeAppIdentity(const QString& rawName) {
    QString cleaned = rawName.trimmed();
    if (cleaned.endsWith(QStringLiteral(" (deleted)"), Qt::CaseInsensitive)) {
        cleaned.chop(10);
        cleaned = cleaned.trimmed();
    }
    if (cleaned.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        cleaned.chop(4);
    }

    const auto& aliases = friendlyAppAliases();
    auto it = aliases.find(cleaned);
    if (it != aliases.end()) return it->second;

    if (cleaned.endsWith(QStringLiteral(".root"), Qt::CaseInsensitive) && cleaned.size() > 5) {
        cleaned.chop(5);
        it = aliases.find(cleaned);
        if (it != aliases.end()) return it->second;
    }

    if (cleaned.endsWith(QStringLiteral("-bin"), Qt::CaseInsensitive) && cleaned.size() > 4) {
        QString noBin = cleaned.left(cleaned.size() - 4);
        it = aliases.find(noBin);
        if (it != aliases.end()) return it->second;
        cleaned = noBin;
    }

    if (cleaned.isEmpty()) {
        return { QStringLiteral("app"), QStringLiteral("Aplicativo") };
    }

    const QString appId = cleaned.toLower();
    QString display = cleaned;
    display[0] = display[0].toUpper();
    return { appId, display };
}

bool OpenAppsService::isIgnoredShellApp(const QString& appId) {
    const auto& ignored = ignoredShellApps();
    return ignored.find(appId) != ignored.end();
}

bool OpenAppsService::isHostedAudioHelper(const QString& processName) {
    if (processName.trimmed().isEmpty()) return false;
    const auto& helpers = hostedAudioHelpers();
    return helpers.find(processName.trimmed()) != helpers.end();
}

std::vector<uint32_t> OpenAppsService::listX11WindowPids() {
    std::vector<uint32_t> pids;
    const QByteArray displayEnv = qgetenv("DISPLAY");
    if (displayEnv.isEmpty()) return pids;

    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) return pids;

    const Atom netClientList = XInternAtom(dpy, "_NET_CLIENT_LIST", True);
    const Atom netWmPid = XInternAtom(dpy, "_NET_WM_PID", True);

    if (netClientList != 0 && netWmPid != 0) {
        Window root = DefaultRootWindow(dpy);
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long nitems = 0;
        unsigned long bytesAfter = 0;
        unsigned char* prop = nullptr;

        if (XGetWindowProperty(dpy, root, netClientList, 0, 4096, False, XA_WINDOW,
                               &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
            auto* windows = reinterpret_cast<Window*>(prop);
            for (unsigned long i = 0; i < nitems; ++i) {
                Atom pType = 0;
                int pFmt = 0;
                unsigned long pCount = 0;
                unsigned long pBytes = 0;
                unsigned char* pData = nullptr;
                if (XGetWindowProperty(dpy, windows[i], netWmPid, 0, 1, False, XA_CARDINAL,
                                       &pType, &pFmt, &pCount, &pBytes, &pData) == Success && pData) {
                    if (pCount >= 1) {
                        const uint32_t pid = static_cast<uint32_t>(*reinterpret_cast<unsigned long*>(pData));
                        if (pid > 0) pids.push_back(pid);
                    }
                    XFree(pData);
                }
            }
            XFree(prop);
        }
    }

    XCloseDisplay(dpy);
    return pids;
}

std::vector<OpenAppInfo> OpenAppsService::listOpenApps(const ProcessSnapshot* existingSnapshot) {
    ProcessSnapshot localSnap;
    const ProcessSnapshot& procSnap = existingSnapshot ? *existingSnapshot : (localSnap = captureProcessSnapshot());
    ensureDesktopAppsCache();

    CaseInsensitiveMap<OpenAppInfo> result;
    const uint32_t ownPid = static_cast<uint32_t>(getpid());
    const auto& ignored = ignoredShellApps();
    const auto& utilities = nonAudioUtilityWindows();

    auto tryAddPid = [&](uint32_t pid, const QString& explicitIcon) {
        if (pid == 0 || pid == ownPid) return;
        auto it = procSnap.find(pid);
        if (it == procSnap.end() || it->second.exeName.isEmpty()) return;

        auto [hostPid, hostRawName, hostExePath] = resolveHostProcess(
            pid, it->second.exeName, it->second.exePath, procSnap);
        if (hostPid == ownPid || hostRawName.isEmpty()) return;

        auto [appId, displayName] = normalizeAppIdentity(hostRawName);
        if (ignored.find(appId) != ignored.end() || ignored.find(hostRawName) != ignored.end()) return;
        if (utilities.find(appId) != utilities.end() || utilities.find(hostRawName) != utilities.end()) return;

        QString icon = explicitIcon;
        if (icon.isEmpty()) {
            const auto dIt = g_desktopAppsByBin.find(hostRawName.toLower());
            if (dIt != g_desktopAppsByBin.end()) {
                icon = dIt->iconName;
            }
        }

        auto rIt = result.find(appId);
        if (rIt == result.end()) {
            result.emplace(appId, OpenAppInfo{ appId, displayName, hostExePath, icon });
        } else {
            if (rIt->second.exePath.isEmpty() && !hostExePath.isEmpty()) rIt->second.exePath = hostExePath;
            if (rIt->second.iconName.isEmpty() && !icon.isEmpty()) rIt->second.iconName = icon;
        }
    };

    // 1. X11 client window PIDs (X11 / XWayland)
    for (uint32_t pid : listX11WindowPids()) {
        tryAddPid(pid, {});
    }

    // 2. Wayland / native GUI apps backed by installed .desktop entries (or Wine/Proton games)
    QMutexLocker locker(&g_desktopCacheMutex);
    for (const auto& [pid, entry] : procSnap) {
        if (pid == ownPid) continue;
        if (!entry.cmdlineExe.isEmpty()) {
            tryAddPid(pid, {});
            continue;
        }
        const QString lowerName = entry.exeName.toLower();
        const auto dIt = g_desktopAppsByBin.find(lowerName);
        if (dIt != g_desktopAppsByBin.end()) {
            // Skip known non-audio desktop utilities even if they have a .desktop file
            tryAddPid(pid, dIt->iconName);
        }
    }

    std::vector<OpenAppInfo> out;
    out.reserve(result.size());
    for (auto& [k, v] : result) out.push_back(std::move(v));
    return out;
}

// ------------------------------------------------------------------
// WindowEventWatcher
// ------------------------------------------------------------------
WindowEventWatcher::WindowEventWatcher(QObject* parent) : QObject(parent) {
    m_timer.setInterval(1500);
    connect(&m_timer, &QTimer::timeout, this, &WindowEventWatcher::poll);
}

WindowEventWatcher::~WindowEventWatcher() {
    stop();
}

void WindowEventWatcher::start() {
    if (m_running) return;
    m_running = true;
    m_lastAppIds.clear();
    m_timer.start();
}

void WindowEventWatcher::stop() {
    if (!m_running) return;
    m_running = false;
    m_timer.stop();
}

void WindowEventWatcher::poll() {
    if (!m_running) return;
    const auto apps = OpenAppsService::listOpenApps();
    QSet<QString> current;
    for (const auto& a : apps) current.insert(a.appId);

    if (current != m_lastAppIds) {
        m_lastAppIds = current;
        emit appsChanged();
    }
}

} // namespace Mixers
