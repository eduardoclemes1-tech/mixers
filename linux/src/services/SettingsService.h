#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace Mixers {

struct CaseInsensitiveLess {
    bool operator()(const QString& a, const QString& b) const {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    }
};

using CaseInsensitiveSet = std::set<QString, CaseInsensitiveLess>;
template <typename V>
using CaseInsensitiveMap = std::map<QString, V, CaseInsensitiveLess>;

struct UserSettings {
    double alpha = 0.94;
    bool transparentGlass = true;
    bool animations = true;
    QString hotkey = QStringLiteral("Ctrl+Alt+M");
    QString micMuteHotkey;
    QString cycleOutputHotkey;
    bool micsExpanded = true;
    bool showMediaControls = true;
    bool showOsdNotifications = true;
    bool autoDuckOnCall = false;
    bool syncWithZefir = true;
    bool rememberAppVolumes = true;
    bool onlyActiveApps = false;
    bool showAllOpenApps = true;
    bool showInTaskbar = true;
    bool pinPanel = true;

    // Troca Automática de Áudio (Headset <-> Caixa de Som + Microfone opcional)
    bool autoAudioSwitchOnGame = false;
    bool autoAudioSwitchOnVoiceCall = false;
    bool autoAudioOnlyRestoreIfSwitched = true;
    QString autoAudioResponseMode = QStringLiteral("fast"); // "fast", "balanced", "eco"
    int autoAudioCallGraceSeconds = 1; // 0, 1, 2, 5
    bool autoAudioRememberProfileVolume = false;
    float gameProfileMasterVolume = -1.0f;    // -1 = não salvo
    float desktopProfileMasterVolume = -1.0f; // -1 = não salvo
    QString gameAudioDeviceId;
    QString gameAudioDeviceName;
    QString desktopAudioDeviceId;
    QString desktopAudioDeviceName;
    QString gameMicDeviceId;
    QString gameMicDeviceName;
    QString desktopMicDeviceId;
    QString desktopMicDeviceName;
    CaseInsensitiveSet watchedGameProcesses = createDefaultWatchedGames();
    CaseInsensitiveSet watchedVoiceCallProcesses = createDefaultWatchedVoiceApps();

    CaseInsensitiveMap<float> savedAppVolumes;
    CaseInsensitiveMap<bool> savedAppMutes;
    CaseInsensitiveSet pinnedApps;
    CaseInsensitiveSet hiddenApps;

    static CaseInsensitiveSet createDefaultWatchedGames();
    static CaseInsensitiveSet createDefaultWatchedVoiceApps();

    bool containsPinned(const QString& appId) const { return pinnedApps.find(appId) != pinnedApps.end(); }
    bool containsHidden(const QString& appId) const { return hiddenApps.find(appId) != hiddenApps.end(); }
};

class SettingsService {
public:
    SettingsService();
    explicit SettingsService(const QString& baseDir);

    const UserSettings& settings() const { return m_settings; }
    UserSettings& settings() { return m_settings; }
    QString settingsPath() const { return m_settingsPath; }

    void load();
    void saveSettings() const;

    static void normalizeLoadedSettings(UserSettings& s);

private:
    QString m_baseDir;
    QString m_settingsPath;
    UserSettings m_settings;
};

} // namespace Mixers
