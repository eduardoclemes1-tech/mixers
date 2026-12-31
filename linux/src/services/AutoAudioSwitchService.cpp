#include "services/AutoAudioSwitchService.h"

#include <QStringList>

namespace Mixers {

namespace {

const CaseInsensitiveMap<QString>& friendlyVoiceCallNames() {
    static const CaseInsensitiveMap<QString> m = {
        { QStringLiteral("Discord"), QStringLiteral("Discord") },
        { QStringLiteral("DiscordPTB"), QStringLiteral("Discord PTB") },
        { QStringLiteral("discord-ptb"), QStringLiteral("Discord PTB") },
        { QStringLiteral("DiscordCanary"), QStringLiteral("Discord Canary") },
        { QStringLiteral("discord-canary"), QStringLiteral("Discord Canary") },
        { QStringLiteral("DiscordSystemHelper"), QStringLiteral("Discord") },
        { QStringLiteral("Vesktop"), QStringLiteral("Vesktop") },
        { QStringLiteral("ArmCord"), QStringLiteral("ArmCord") },
        { QStringLiteral("ts3client_win64"), QStringLiteral("TeamSpeak 3") },
        { QStringLiteral("ts3client_win32"), QStringLiteral("TeamSpeak 3") },
        { QStringLiteral("ts3client_linux_amd64"), QStringLiteral("TeamSpeak 3") },
        { QStringLiteral("ts5client_win64"), QStringLiteral("TeamSpeak 5") },
        { QStringLiteral("ts5client_linux_amd64"), QStringLiteral("TeamSpeak 5") },
        { QStringLiteral("TeamSpeak"), QStringLiteral("TeamSpeak") },
        { QStringLiteral("teamspeak3"), QStringLiteral("TeamSpeak 3") },
        { QStringLiteral("WhatsApp"), QStringLiteral("WhatsApp") },
        { QStringLiteral("WhatsApp.Root"), QStringLiteral("WhatsApp") },
        { QStringLiteral("ms-teams"), QStringLiteral("Teams") },
        { QStringLiteral("Teams"), QStringLiteral("Teams") },
        { QStringLiteral("Zoom"), QStringLiteral("Zoom") },
        { QStringLiteral("Telegram"), QStringLiteral("Telegram") },
        { QStringLiteral("telegram-desktop"), QStringLiteral("Telegram") },
        { QStringLiteral("Skype"), QStringLiteral("Skype") },
        { QStringLiteral("slack"), QStringLiteral("Slack") }
    };
    return m;
}

const CaseInsensitiveMap<QStringList>& gameProcessAliases() {
    static const CaseInsensitiveMap<QStringList> m = {
        { QStringLiteral("VALORANT-Win64-Shipping"), { QStringLiteral("VALORANT") } },
        { QStringLiteral("VALORANT"), { QStringLiteral("VALORANT-Win64-Shipping") } },
        { QStringLiteral("r5apex"), { QStringLiteral("r5apex_dx12") } },
        { QStringLiteral("RainbowSix"), { QStringLiteral("RainbowSix_Vulkan"), QStringLiteral("RainbowSix_DX11"), QStringLiteral("RainbowSix_BE") } },
        { QStringLiteral("GTA5"), { QStringLiteral("GTA5_Enhanced"), QStringLiteral("GTAV") } },
        { QStringLiteral("FiveM_GTAProcess"), { QStringLiteral("FiveM"), QStringLiteral("FiveM_ChromeBrowser") } },
        { QStringLiteral("cod"), { QStringLiteral("ModernWarfare"), QStringLiteral("cod22-cod"), QStringLiteral("cod23-cod"), QStringLiteral("cod24-cod") } }
    };
    return m;
}

const CaseInsensitiveMap<QString>& friendlyGameNames() {
    static const CaseInsensitiveMap<QString> m = {
        { QStringLiteral("VALORANT-Win64-Shipping"), QStringLiteral("Valorant") },
        { QStringLiteral("VALORANT"), QStringLiteral("Valorant") },
        { QStringLiteral("cs2"), QStringLiteral("CS2") },
        { QStringLiteral("League of Legends"), QStringLiteral("League of Legends") },
        { QStringLiteral("FortniteClient-Win64-Shipping"), QStringLiteral("Fortnite") },
        { QStringLiteral("r5apex"), QStringLiteral("Apex Legends") },
        { QStringLiteral("r5apex_dx12"), QStringLiteral("Apex Legends") },
        { QStringLiteral("RainbowSix"), QStringLiteral("Rainbow Six Siege") },
        { QStringLiteral("Overwatch"), QStringLiteral("Overwatch 2") },
        { QStringLiteral("RocketLeague"), QStringLiteral("Rocket League") },
        { QStringLiteral("TslGame"), QStringLiteral("PUBG") },
        { QStringLiteral("GTA5"), QStringLiteral("GTA V") },
        { QStringLiteral("GTA5_Enhanced"), QStringLiteral("GTA V") },
        { QStringLiteral("FiveM_GTAProcess"), QStringLiteral("FiveM") },
        { QStringLiteral("cod"), QStringLiteral("Call of Duty") },
        { QStringLiteral("dota2"), QStringLiteral("Dota 2") },
        { QStringLiteral("eldenring"), QStringLiteral("Elden Ring") },
        { QStringLiteral("Cyberpunk2077"), QStringLiteral("Cyberpunk 2077") },
        { QStringLiteral("RobloxPlayerBeta"), QStringLiteral("Roblox") },
        { QStringLiteral("Marvel-Win64-Shipping"), QStringLiteral("Marvel Rivals") },
        { QStringLiteral("bf2042"), QStringLiteral("Battlefield 2042") }
    };
    return m;
}

QString resolveMatchingDeviceId(
    const std::vector<AudioEndpointOption>& devices,
    const QString& deviceId,
    const QString& fallbackName) {
    if (!deviceId.isEmpty()) {
        for (const auto& d : devices) {
            if (d.deviceId.compare(deviceId, Qt::CaseInsensitive) == 0) return d.deviceId;
        }
        // Do not fall back by name for multi-port composite IDs
        if (deviceId.contains(QStringLiteral("::"))) return {};
    }
    if (!fallbackName.isEmpty()) {
        for (const auto& d : devices) {
            if (d.name.compare(fallbackName, Qt::CaseInsensitive) == 0) return d.deviceId;
        }
    }
    return {};
}

} // namespace

QString AutoAudioSwitchService::getFriendlyVoiceAppName(const QString& processName) {
    const QString norm = normalizeProcessName(processName);
    if (norm.isEmpty()) return QStringLiteral("Call");
    const auto& map = friendlyVoiceCallNames();
    auto it = map.find(norm);
    return it != map.end() ? it->second : norm;
}

int AutoAudioSwitchService::getResponseIntervalMs(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m == QStringLiteral("balanced")) return 1500;
    if (m == QStringLiteral("eco")) return 2500;
    return 500;
}

QString AutoAudioSwitchService::normalizeProcessName(const QString& rawInput) {
    QString name = rawInput.trimmed();
    if (name.startsWith(QLatin1Char('"')) && name.endsWith(QLatin1Char('"')) && name.size() >= 2) {
        name = name.mid(1, name.size() - 2).trimmed();
    }
    if (name.isEmpty()) return {};

    const int lastSep = qMax(name.lastIndexOf(QLatin1Char('\\')), name.lastIndexOf(QLatin1Char('/')));
    if (lastSep == name.size() - 1) return {};
    if (lastSep >= 0) name = name.mid(lastSep + 1);

    if (name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        name.chop(4);
    }
    return name.trimmed();
}

QString AutoAudioSwitchService::getFriendlyGameName(const QString& processName) {
    const QString norm = normalizeProcessName(processName);
    if (norm.isEmpty()) return QStringLiteral("Jogo");

    const auto& map = friendlyGameNames();
    auto it = map.find(norm);
    if (it != map.end()) return it->second;

    if (norm.startsWith(QStringLiteral("FiveM_"), Qt::CaseInsensitive)) {
        return QStringLiteral("FiveM");
    }
    return norm;
}

bool AutoAudioSwitchService::isProcessOrAliasRunning(const QString& watchedProcess, const CaseInsensitiveSet& runningProcessNames) {
    if (runningProcessNames.empty()) return false;
    const QString norm = normalizeProcessName(watchedProcess);
    if (norm.isEmpty()) return false;

    if (runningProcessNames.find(norm) != runningProcessNames.end()) return true;

    const auto& aliases = gameProcessAliases();
    auto it = aliases.find(norm);
    if (it != aliases.end()) {
        for (const QString& alias : it->second) {
            if (runningProcessNames.find(alias) != runningProcessNames.end()) return true;
        }
    }

    if (norm.compare(QStringLiteral("FiveM_GTAProcess"), Qt::CaseInsensitive) == 0) {
        for (const QString& proc : runningProcessNames) {
            if (proc.startsWith(QStringLiteral("FiveM_b"), Qt::CaseInsensitive) &&
                proc.contains(QStringLiteral("GTAProcess"), Qt::CaseInsensitive)) {
                return true;
            }
        }
    }
    return false;
}

QString AutoAudioSwitchService::findRunningWatchedGame(
    const CaseInsensitiveSet& runningProcessNames,
    const CaseInsensitiveSet& watchedGames,
    const QString& zefirActiveGame,
    const ProcessSnapshot* procSnap) {
    if (!runningProcessNames.empty()) {
        if (!zefirActiveGame.trimmed().isEmpty()) {
            const QString zNorm = normalizeProcessName(zefirActiveGame);
            if (!zNorm.isEmpty() && isProcessOrAliasRunning(zNorm, runningProcessNames)) return zNorm;
        }

        for (const QString& raw : watchedGames) {
            const QString norm = normalizeProcessName(raw);
            if (!norm.isEmpty() && isProcessOrAliasRunning(norm, runningProcessNames)) return norm;
        }
    }

    if (procSnap) {
        const QString steamGame = OpenAppsService::findRunningSteamOrProtonGame(*procSnap);
        if (!steamGame.isEmpty()) return steamGame;
    }
    return {};
}

bool AutoAudioSwitchService::isLikelyBluetoothHandsFree(const QString& deviceName) {
    if (deviceName.trimmed().isEmpty()) return false;
    return deviceName.contains(QStringLiteral("Hands-Free"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("AG Audio"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("Bluetooth"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("HFP"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("HSP"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("bluez"), Qt::CaseInsensitive) ||
           deviceName.contains(QStringLiteral("headset-head-unit"), Qt::CaseInsensitive);
}

bool AutoAudioSwitchService::isLikelyHeadsetOutput(const QString& deviceId, const QString& name) {
    const QString hay = deviceId + QLatin1Char(' ') + name;
    return hay.contains(QStringLiteral("headphone"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("headset"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("fone"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("earphone"), Qt::CaseInsensitive);
}

bool AutoAudioSwitchService::isLikelySpeakerOutput(const QString& deviceId, const QString& name) {
    const QString hay = deviceId + QLatin1Char(' ') + name;
    return hay.contains(QStringLiteral("lineout"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("speaker"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("alto-falante"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("saída de linha"), Qt::CaseInsensitive);
}

bool AutoAudioSwitchService::isLikelyWebcamMic(const QString& deviceId, const QString& name) {
    const QString hay = deviceId + QLatin1Char(' ') + name;
    return hay.contains(QStringLiteral("webcam"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("c920"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral("camera"), Qt::CaseInsensitive) ||
           hay.contains(QStringLiteral(" cam "), Qt::CaseInsensitive);
}

std::vector<AudioEndpointOption> AutoAudioSwitchService::buildComboList(
    const std::vector<AudioEndpointOption>& activeDevices,
    const QString& savedId,
    const QString& savedName,
    bool isCapture,
    bool includeNone) {
    std::vector<AudioEndpointOption> list;
    if (includeNone) {
        list.push_back(AudioEndpointOption{ QString(), QStringLiteral("Não alterar"), false, isCapture, false });
    }
    for (const auto& d : activeDevices) list.push_back(d);

    if (!savedId.trimmed().isEmpty()) {
        bool exists = false;
        for (const auto& d : list) {
            if (d.deviceId.compare(savedId, Qt::CaseInsensitive) == 0) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            list.push_back(AudioEndpointOption{
                savedId,
                savedName.trimmed().isEmpty() ? QStringLiteral("Dispositivo salvo") : savedName,
                false,
                isCapture,
                true
            });
        }
    }
    return list;
}

std::vector<AudioEndpointOption> AutoAudioSwitchService::getPlaybackDevices(AudioService& audio) {
    std::vector<AudioEndpointOption> out;
    for (const auto& d : audio.listOutputDevices()) {
        out.push_back(AudioEndpointOption{ d.deviceId, d.name, d.isDefault, false, false });
    }
    return out;
}

std::vector<AudioEndpointOption> AutoAudioSwitchService::getCaptureDevices(AudioService& audio) {
    std::vector<AudioEndpointOption> out;
    for (const auto& m : audio.listInputDevices()) {
        out.push_back(AudioEndpointOption{ m.deviceId, m.name, m.isDefault, true, false });
    }
    return out;
}

std::optional<AudioEndpointOption> AutoAudioSwitchService::getDefaultPlaybackDevice(AudioService& audio) {
    for (const auto& d : getPlaybackDevices(audio)) {
        if (d.isDefault) return d;
    }
    return std::nullopt;
}

std::optional<AudioEndpointOption> AutoAudioSwitchService::getDefaultCaptureDevice(AudioService& audio) {
    for (const auto& d : getCaptureDevices(audio)) {
        if (d.isDefault) return d;
    }
    return std::nullopt;
}

bool AutoAudioSwitchService::isDeviceCurrentlyDefault(
    AudioService& audio,
    const QString& deviceId,
    const QString& fallbackName,
    bool isCapture) {
    if (deviceId.trimmed().isEmpty() && fallbackName.trimmed().isEmpty()) return false;
    const auto def = isCapture ? getDefaultCaptureDevice(audio) : getDefaultPlaybackDevice(audio);
    if (!def.has_value()) return false;
    if (!deviceId.isEmpty() && def->deviceId.compare(deviceId, Qt::CaseInsensitive) == 0) return true;
    // Prevent multi-port composite IDs (e.g. analog-stereo::headphones) from matching another port by name
    if (!deviceId.contains(QStringLiteral("::")) &&
        !fallbackName.isEmpty() && def->name.compare(fallbackName, Qt::CaseInsensitive) == 0) {
        return true;
    }
    return false;
}

ProfileSwitchResult AutoAudioSwitchService::setDefaultDevice(
    AudioService& audio,
    const QString& deviceId,
    const QString& fallbackName,
    bool isCapture) {
    if (deviceId.trimmed().isEmpty() && fallbackName.trimmed().isEmpty()) {
        return { false, QStringLiteral("Nenhum dispositivo selecionado."), {} };
    }

    const auto devices = isCapture ? getCaptureDevices(audio) : getPlaybackDevices(audio);
    const AudioEndpointOption* match = nullptr;
    if (!deviceId.isEmpty()) {
        for (const auto& d : devices) {
            if (d.deviceId.compare(deviceId, Qt::CaseInsensitive) == 0) {
                match = &d;
                break;
            }
        }
    }
    if (!match && !deviceId.contains(QStringLiteral("::")) && !fallbackName.isEmpty()) {
        for (const auto& d : devices) {
            if (d.name.compare(fallbackName, Qt::CaseInsensitive) == 0) {
                match = &d;
                break;
            }
        }
    }

    if (!match) {
        const QString lbl = fallbackName.trimmed().isEmpty() ? QStringLiteral("Dispositivo") : fallbackName;
        return { false, lbl + QStringLiteral(" não está conectado no momento."), {} };
    }
    if (match->isDefault) {
        return { true, QStringLiteral("Áudio já está em ") + match->name, match->name };
    }

    const bool ok = isCapture
        ? audio.setDefaultInputDevice(match->deviceId)
        : audio.setDefaultOutputDevice(match->deviceId);

    if (!ok) {
        return { false, QStringLiteral("Não foi possível trocar áudio para ") + match->name + QLatin1Char('.'), {} };
    }
    return { true, QStringLiteral("Áudio alterado para ") + match->name, match->name };
}

ProfileSwitchResult AutoAudioSwitchService::applyAudioProfile(
    AudioService& audio,
    const UserSettings& settings,
    bool toHeadset) {
    const QString outId = toHeadset ? settings.gameAudioDeviceId : settings.desktopAudioDeviceId;
    const QString outName = toHeadset ? settings.gameAudioDeviceName : settings.desktopAudioDeviceName;
    auto res = setDefaultDevice(audio, outId, outName, false);
    if (!res.ok) return res;

    const QString micId = toHeadset ? settings.gameMicDeviceId : settings.desktopMicDeviceId;
    const QString micName = toHeadset ? settings.gameMicDeviceName : settings.desktopMicDeviceName;
    if (!micId.trimmed().isEmpty()) {
        setDefaultDevice(audio, micId, micName, true);
    }
    return res;
}

std::optional<float> AutoAudioSwitchService::getDeviceMasterVolume(
    AudioService& audio,
    const QString& deviceId,
    const QString& fallbackName) {
    const auto devs = getPlaybackDevices(audio);
    const QString id = resolveMatchingDeviceId(devs, deviceId, fallbackName);
    if (id.isEmpty()) return std::nullopt;
    return audio.getSinkVolume(id);
}

bool AutoAudioSwitchService::setDeviceMasterVolume(
    AudioService& audio,
    const QString& deviceId,
    const QString& fallbackName,
    float scalarVolume) {
    const auto devs = getPlaybackDevices(audio);
    const QString id = resolveMatchingDeviceId(devs, deviceId, fallbackName);
    if (id.isEmpty()) return false;
    return audio.setSinkVolume(id, scalarVolume);
}

bool AutoAudioSwitchService::isVoiceCallActive(
    AudioService& audio,
    const ProcessSnapshot* procSnapshot,
    const CaseInsensitiveSet* runningProcessNames,
    QString& outVoiceAppLabel,
    const CaseInsensitiveSet* watchedVoiceApps) {
    outVoiceAppLabel.clear();
    const CaseInsensitiveSet defaultWatched = UserSettings::createDefaultWatchedVoiceApps();
    const CaseInsensitiveSet& watched = (watchedVoiceApps && !watchedVoiceApps->empty())
        ? *watchedVoiceApps
        : defaultWatched;

    auto isWatchedName = [&](const QString& name) -> bool {
        const QString norm = normalizeProcessName(name);
        if (norm.isEmpty()) return false;
        if (watched.find(norm) != watched.end()) return true;
        // Linux binary equivalents for Discord/TeamSpeak/Telegram
        if ((norm.compare(QStringLiteral("discord-ptb"), Qt::CaseInsensitive) == 0 && watched.find(QStringLiteral("DiscordPTB")) != watched.end()) ||
            (norm.compare(QStringLiteral("discord-canary"), Qt::CaseInsensitive) == 0 && watched.find(QStringLiteral("DiscordCanary")) != watched.end()) ||
            (norm.compare(QStringLiteral("teamspeak3"), Qt::CaseInsensitive) == 0 && watched.find(QStringLiteral("TeamSpeak")) != watched.end()) ||
            (norm.compare(QStringLiteral("telegram-desktop"), Qt::CaseInsensitive) == 0 && watched.find(QStringLiteral("Telegram")) != watched.end())) {
            return true;
        }
        return false;
    };

    if (runningProcessNames && !runningProcessNames->empty()) {
        bool anyRunning = false;
        for (const QString& p : *runningProcessNames) {
            if (isWatchedName(p)) {
                anyRunning = true;
                break;
            }
        }
        // Also allow Chromium/Electron wrappers running Discord/Vesktop web/app
        if (!anyRunning) {
            bool hasWrapper = false;
            for (const QString& w : { QStringLiteral("electron"), QStringLiteral("WEBRTC VoiceEngine") }) {
                if (runningProcessNames->find(w) != runningProcessNames->end()) {
                    hasWrapper = true;
                    break;
                }
            }
            if (!hasWrapper) return false;
        }
    }

    // 1. Check active capture streams (source-output)
    const auto streams = audio.getActiveCaptureStreams();
    for (const auto& s : streams) {
        if (s.corked) continue;

        QString candidate;
        if (!s.appName.isEmpty() && isWatchedName(s.appName)) {
            candidate = s.appName;
        } else if (!s.binary.isEmpty() && isWatchedName(s.binary)) {
            candidate = s.binary;
        } else if (s.pid != 0 && procSnapshot) {
            auto it = procSnapshot->find(s.pid);
            if (it != procSnapshot->end() && isWatchedName(it->second.exeName)) {
                candidate = it->second.exeName;
            }
        }

        // Handle "WEBRTC VoiceEngine" used by Discord/Vesktop on Linux PipeWire
        if (candidate.isEmpty() &&
            (s.appName.contains(QStringLiteral("WEBRTC VoiceEngine"), Qt::CaseInsensitive) ||
             s.appName.contains(QStringLiteral("Discord"), Qt::CaseInsensitive))) {
            candidate = QStringLiteral("Discord");
        } else if (candidate.isEmpty() && s.appName.contains(QStringLiteral("Vesktop"), Qt::CaseInsensitive)) {
            candidate = QStringLiteral("Vesktop");
        }

        if (!candidate.isEmpty() && isWatchedName(candidate)) {
            outVoiceAppLabel = getFriendlyVoiceAppName(candidate);
            return true;
        }
    }

    // 2. Check active voice-call playback streams (detects listening-only / muted calls in Discord, Vesktop, TeamSpeak)
    const auto playbacks = audio.getActivePlaybackStreams();
    for (const auto& p : playbacks) {
        if (p.corked) continue;

        QString candidate;
        if (p.appName.contains(QStringLiteral("WEBRTC VoiceEngine"), Qt::CaseInsensitive)) {
            if (p.binary.contains(QStringLiteral("vesktop"), Qt::CaseInsensitive)) candidate = QStringLiteral("Vesktop");
            else if (p.binary.contains(QStringLiteral("armcord"), Qt::CaseInsensitive)) candidate = QStringLiteral("ArmCord");
            else candidate = QStringLiteral("Discord");
        } else if (p.binary.contains(QStringLiteral("ts3client"), Qt::CaseInsensitive) ||
                   p.binary.contains(QStringLiteral("ts5client"), Qt::CaseInsensitive) ||
                   p.binary.contains(QStringLiteral("teamspeak"), Qt::CaseInsensitive) ||
                   p.appName.contains(QStringLiteral("TeamSpeak"), Qt::CaseInsensitive)) {
            candidate = !p.binary.isEmpty() ? p.binary : p.appName;
        }

        if (!candidate.isEmpty() && isWatchedName(candidate)) {
            outVoiceAppLabel = getFriendlyVoiceAppName(candidate);
            return true;
        }
    }
    return false;
}

} // namespace Mixers
