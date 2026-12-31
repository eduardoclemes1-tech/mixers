#include "services/SettingsService.h"
#include "AppLog.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace Mixers {

namespace {

// Helper to look up JSON values case-insensitively
QJsonValue findJsonValueCI(const QJsonObject& obj, const QString& key) {
    auto it = obj.find(key);
    if (it != obj.end()) return it.value();
    for (auto i = obj.begin(); i != obj.end(); ++i) {
        if (i.key().compare(key, Qt::CaseInsensitive) == 0) {
            return i.value();
        }
    }
    return QJsonValue::Undefined;
}

bool readBool(const QJsonObject& obj, const QString& key, bool def) {
    const auto v = findJsonValueCI(obj, key);
    return v.isBool() ? v.toBool() : def;
}

double readDouble(const QJsonObject& obj, const QString& key, double def) {
    const auto v = findJsonValueCI(obj, key);
    return v.isDouble() ? v.toDouble() : def;
}

int readInt(const QJsonObject& obj, const QString& key, int def) {
    const auto v = findJsonValueCI(obj, key);
    return v.isDouble() ? v.toInt() : def;
}

QString readString(const QJsonObject& obj, const QString& key, const QString& def) {
    const auto v = findJsonValueCI(obj, key);
    return v.isString() ? v.toString() : def;
}

CaseInsensitiveSet readStringSet(const QJsonObject& obj, const QString& key, const CaseInsensitiveSet& def, bool allowEmpty) {
    const auto v = findJsonValueCI(obj, key);
    if (!v.isArray()) return def;
    CaseInsensitiveSet set;
    for (const auto& item : v.toArray()) {
        const QString s = item.toString().trimmed();
        if (!s.isEmpty()) set.insert(s);
    }
    if (!allowEmpty && set.empty()) return def;
    return set;
}

QJsonArray toJsonArray(const CaseInsensitiveSet& set) {
    QJsonArray arr;
    for (const auto& s : set) arr.append(s);
    return arr;
}

} // namespace

CaseInsensitiveSet UserSettings::createDefaultWatchedGames() {
    return {
        QStringLiteral("VALORANT-Win64-Shipping"),
        QStringLiteral("cs2"),
        QStringLiteral("League of Legends"),
        QStringLiteral("FortniteClient-Win64-Shipping"),
        QStringLiteral("r5apex"),
        QStringLiteral("RainbowSix"),
        QStringLiteral("Overwatch"),
        QStringLiteral("RocketLeague"),
        QStringLiteral("TslGame"),
        QStringLiteral("GTA5"),
        QStringLiteral("FiveM_GTAProcess"),
        QStringLiteral("cod"),
        QStringLiteral("dota2"),
        QStringLiteral("eldenring"),
        QStringLiteral("Cyberpunk2077"),
        QStringLiteral("RobloxPlayerBeta"),
        QStringLiteral("Marvel-Win64-Shipping"),
        QStringLiteral("bf2042")
    };
}

CaseInsensitiveSet UserSettings::createDefaultWatchedVoiceApps() {
    return {
        QStringLiteral("Discord"),
        QStringLiteral("DiscordPTB"),
        QStringLiteral("DiscordCanary"),
        QStringLiteral("DiscordSystemHelper"),
        QStringLiteral("Vesktop"),
        QStringLiteral("ArmCord"),
        QStringLiteral("ts3client_win64"),
        QStringLiteral("ts3client_win32"),
        QStringLiteral("ts5client_win64"),
        QStringLiteral("TeamSpeak"),
        QStringLiteral("ts3client_linux_amd64"),
        QStringLiteral("ts5client_linux_amd64")
    };
}

SettingsService::SettingsService()
    : SettingsService(AppLog::configDir()) {}

SettingsService::SettingsService(const QString& baseDir)
    : m_baseDir(baseDir)
    , m_settingsPath(baseDir + QStringLiteral("/settings.json")) {
    load();
}

void SettingsService::load() {
    QFile file(m_settingsPath);
    if (!file.exists()) {
        m_settings = UserSettings{};
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        m_settings = UserSettings{};
        return;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        m_settings = UserSettings{};
        return;
    }

    const QJsonObject o = doc.object();
    UserSettings s;
    s.alpha = readDouble(o, QStringLiteral("Alpha"), s.alpha);
    s.transparentGlass = readBool(o, QStringLiteral("TransparentGlass"), s.transparentGlass);
    s.animations = readBool(o, QStringLiteral("Animations"), s.animations);
    s.hotkey = readString(o, QStringLiteral("Hotkey"), s.hotkey);
    s.micMuteHotkey = readString(o, QStringLiteral("MicMuteHotkey"), s.micMuteHotkey);
    s.cycleOutputHotkey = readString(o, QStringLiteral("CycleOutputHotkey"), s.cycleOutputHotkey);
    s.micsExpanded = readBool(o, QStringLiteral("MicsExpanded"), s.micsExpanded);
    s.showMediaControls = readBool(o, QStringLiteral("ShowMediaControls"), s.showMediaControls);
    s.showOsdNotifications = readBool(o, QStringLiteral("ShowOsdNotifications"), s.showOsdNotifications);
    s.autoDuckOnCall = readBool(o, QStringLiteral("AutoDuckOnCall"), s.autoDuckOnCall);
    s.syncWithZefir = readBool(o, QStringLiteral("SyncWithZefir"), s.syncWithZefir);
    s.rememberAppVolumes = readBool(o, QStringLiteral("RememberAppVolumes"), s.rememberAppVolumes);
    s.onlyActiveApps = readBool(o, QStringLiteral("OnlyActiveApps"), s.onlyActiveApps);
    s.showAllOpenApps = readBool(o, QStringLiteral("ShowAllOpenApps"), s.showAllOpenApps);
    s.showInTaskbar = readBool(o, QStringLiteral("ShowInTaskbar"), s.showInTaskbar);
    s.pinPanel = readBool(o, QStringLiteral("PinPanel"), s.pinPanel);

    s.autoAudioSwitchOnGame = readBool(o, QStringLiteral("AutoAudioSwitchOnGame"), s.autoAudioSwitchOnGame);
    s.autoAudioSwitchOnVoiceCall = readBool(o, QStringLiteral("AutoAudioSwitchOnVoiceCall"), s.autoAudioSwitchOnVoiceCall);
    s.autoAudioOnlyRestoreIfSwitched = readBool(o, QStringLiteral("AutoAudioOnlyRestoreIfSwitched"), s.autoAudioOnlyRestoreIfSwitched);
    s.autoAudioResponseMode = readString(o, QStringLiteral("AutoAudioResponseMode"), s.autoAudioResponseMode);
    s.autoAudioCallGraceSeconds = readInt(o, QStringLiteral("AutoAudioCallGraceSeconds"), s.autoAudioCallGraceSeconds);
    s.autoAudioRememberProfileVolume = readBool(o, QStringLiteral("AutoAudioRememberProfileVolume"), s.autoAudioRememberProfileVolume);
    s.gameProfileMasterVolume = static_cast<float>(readDouble(o, QStringLiteral("GameProfileMasterVolume"), s.gameProfileMasterVolume));
    s.desktopProfileMasterVolume = static_cast<float>(readDouble(o, QStringLiteral("DesktopProfileMasterVolume"), s.desktopProfileMasterVolume));
    s.gameAudioDeviceId = readString(o, QStringLiteral("GameAudioDeviceId"), s.gameAudioDeviceId);
    s.gameAudioDeviceName = readString(o, QStringLiteral("GameAudioDeviceName"), s.gameAudioDeviceName);
    s.desktopAudioDeviceId = readString(o, QStringLiteral("DesktopAudioDeviceId"), s.desktopAudioDeviceId);
    s.desktopAudioDeviceName = readString(o, QStringLiteral("DesktopAudioDeviceName"), s.desktopAudioDeviceName);
    s.gameMicDeviceId = readString(o, QStringLiteral("GameMicDeviceId"), s.gameMicDeviceId);
    s.gameMicDeviceName = readString(o, QStringLiteral("GameMicDeviceName"), s.gameMicDeviceName);
    s.desktopMicDeviceId = readString(o, QStringLiteral("DesktopMicDeviceId"), s.desktopMicDeviceId);
    s.desktopMicDeviceName = readString(o, QStringLiteral("DesktopMicDeviceName"), s.desktopMicDeviceName);

    s.watchedGameProcesses = readStringSet(o, QStringLiteral("WatchedGameProcesses"), UserSettings::createDefaultWatchedGames(), true);
    s.watchedVoiceCallProcesses = readStringSet(o, QStringLiteral("WatchedVoiceCallProcesses"), UserSettings::createDefaultWatchedVoiceApps(), true);
    s.pinnedApps = readStringSet(o, QStringLiteral("PinnedApps"), {}, true);
    s.hiddenApps = readStringSet(o, QStringLiteral("HiddenApps"), {}, true);

    const auto volsVal = findJsonValueCI(o, QStringLiteral("SavedAppVolumes"));
    if (volsVal.isObject()) {
        const auto vo = volsVal.toObject();
        for (auto it = vo.begin(); it != vo.end(); ++it) {
            const QString k = it.key().trimmed();
            if (!k.isEmpty() && it.value().isDouble()) {
                s.savedAppVolumes[k] = static_cast<float>(it.value().toDouble());
            }
        }
    }

    const auto mutesVal = findJsonValueCI(o, QStringLiteral("SavedAppMutes"));
    if (mutesVal.isObject()) {
        const auto mo = mutesVal.toObject();
        for (auto it = mo.begin(); it != mo.end(); ++it) {
            const QString k = it.key().trimmed();
            if (!k.isEmpty() && it.value().isBool()) {
                s.savedAppMutes[k] = it.value().toBool();
            }
        }
    }

    normalizeLoadedSettings(s);
    m_settings = s;
}

void SettingsService::normalizeLoadedSettings(UserSettings& s) {
    s.alpha = std::clamp(s.alpha, 0.65, 1.0);
    if (s.hotkey.isNull()) s.hotkey = QStringLiteral("Ctrl+Alt+M");

    const QString mode = s.autoAudioResponseMode.trimmed().toLower();
    if (mode == QStringLiteral("fast") || mode == QStringLiteral("balanced") || mode == QStringLiteral("eco")) {
        s.autoAudioResponseMode = mode;
    } else {
        s.autoAudioResponseMode = QStringLiteral("fast");
    }

    const int g = s.autoAudioCallGraceSeconds;
    if (g != 0 && g != 1 && g != 2 && g != 5) {
        s.autoAudioCallGraceSeconds = 1;
    }

    s.gameProfileMasterVolume = s.gameProfileMasterVolume >= 0.0f
        ? std::clamp(s.gameProfileMasterVolume, 0.0f, 1.0f)
        : -1.0f;
    s.desktopProfileMasterVolume = s.desktopProfileMasterVolume >= 0.0f
        ? std::clamp(s.desktopProfileMasterVolume, 0.0f, 1.0f)
        : -1.0f;

    CaseInsensitiveMap<float> normVols;
    for (const auto& [k, v] : s.savedAppVolumes) {
        const QString tk = k.trimmed();
        if (!tk.isEmpty()) normVols[tk] = std::clamp(v, 0.0f, 1.0f);
    }
    s.savedAppVolumes = std::move(normVols);

    CaseInsensitiveMap<bool> normMutes;
    for (const auto& [k, v] : s.savedAppMutes) {
        const QString tk = k.trimmed();
        if (!tk.isEmpty()) normMutes[tk] = v;
    }
    s.savedAppMutes = std::move(normMutes);

    CaseInsensitiveSet normCalls;
    for (const auto& c : s.watchedVoiceCallProcesses) {
        const QString tc = c.trimmed();
        if (!tc.isEmpty()) normCalls.insert(tc);
    }
    s.watchedVoiceCallProcesses = std::move(normCalls);

    CaseInsensitiveSet normGames;
    for (const auto& gm : s.watchedGameProcesses) {
        const QString tg = gm.trimmed();
        if (!tg.isEmpty()) normGames.insert(tg);
    }
    s.watchedGameProcesses = std::move(normGames);
}

void SettingsService::saveSettings() const {
    try {
        QDir().mkpath(m_baseDir);
        QJsonObject o;
        o[QStringLiteral("Alpha")] = m_settings.alpha;
        o[QStringLiteral("TransparentGlass")] = m_settings.transparentGlass;
        o[QStringLiteral("Animations")] = m_settings.animations;
        o[QStringLiteral("Hotkey")] = m_settings.hotkey;
        o[QStringLiteral("MicMuteHotkey")] = m_settings.micMuteHotkey;
        o[QStringLiteral("CycleOutputHotkey")] = m_settings.cycleOutputHotkey;
        o[QStringLiteral("MicsExpanded")] = m_settings.micsExpanded;
        o[QStringLiteral("ShowMediaControls")] = m_settings.showMediaControls;
        o[QStringLiteral("ShowOsdNotifications")] = m_settings.showOsdNotifications;
        o[QStringLiteral("AutoDuckOnCall")] = m_settings.autoDuckOnCall;
        o[QStringLiteral("SyncWithZefir")] = m_settings.syncWithZefir;
        o[QStringLiteral("RememberAppVolumes")] = m_settings.rememberAppVolumes;
        o[QStringLiteral("OnlyActiveApps")] = m_settings.onlyActiveApps;
        o[QStringLiteral("ShowAllOpenApps")] = m_settings.showAllOpenApps;
        o[QStringLiteral("ShowInTaskbar")] = m_settings.showInTaskbar;
        o[QStringLiteral("PinPanel")] = m_settings.pinPanel;

        o[QStringLiteral("AutoAudioSwitchOnGame")] = m_settings.autoAudioSwitchOnGame;
        o[QStringLiteral("AutoAudioSwitchOnVoiceCall")] = m_settings.autoAudioSwitchOnVoiceCall;
        o[QStringLiteral("AutoAudioOnlyRestoreIfSwitched")] = m_settings.autoAudioOnlyRestoreIfSwitched;
        o[QStringLiteral("AutoAudioResponseMode")] = m_settings.autoAudioResponseMode;
        o[QStringLiteral("AutoAudioCallGraceSeconds")] = m_settings.autoAudioCallGraceSeconds;
        o[QStringLiteral("AutoAudioRememberProfileVolume")] = m_settings.autoAudioRememberProfileVolume;
        o[QStringLiteral("GameProfileMasterVolume")] = static_cast<double>(m_settings.gameProfileMasterVolume);
        o[QStringLiteral("DesktopProfileMasterVolume")] = static_cast<double>(m_settings.desktopProfileMasterVolume);
        o[QStringLiteral("GameAudioDeviceId")] = m_settings.gameAudioDeviceId;
        o[QStringLiteral("GameAudioDeviceName")] = m_settings.gameAudioDeviceName;
        o[QStringLiteral("DesktopAudioDeviceId")] = m_settings.desktopAudioDeviceId;
        o[QStringLiteral("DesktopAudioDeviceName")] = m_settings.desktopAudioDeviceName;
        o[QStringLiteral("GameMicDeviceId")] = m_settings.gameMicDeviceId;
        o[QStringLiteral("GameMicDeviceName")] = m_settings.gameMicDeviceName;
        o[QStringLiteral("DesktopMicDeviceId")] = m_settings.desktopMicDeviceId;
        o[QStringLiteral("DesktopMicDeviceName")] = m_settings.desktopMicDeviceName;

        o[QStringLiteral("WatchedGameProcesses")] = toJsonArray(m_settings.watchedGameProcesses);
        o[QStringLiteral("WatchedVoiceCallProcesses")] = toJsonArray(m_settings.watchedVoiceCallProcesses);

        QJsonObject vols;
        for (const auto& [k, v] : m_settings.savedAppVolumes) {
            vols[k] = static_cast<double>(v);
        }
        o[QStringLiteral("SavedAppVolumes")] = vols;

        QJsonObject mutes;
        for (const auto& [k, v] : m_settings.savedAppMutes) {
            mutes[k] = v;
        }
        o[QStringLiteral("SavedAppMutes")] = mutes;

        o[QStringLiteral("PinnedApps")] = toJsonArray(m_settings.pinnedApps);
        o[QStringLiteral("HiddenApps")] = toJsonArray(m_settings.hiddenApps);

        QFile file(m_settingsPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
            file.close();
        }
    } catch (...) {
    }
}

} // namespace Mixers
