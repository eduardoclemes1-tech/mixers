#pragma once

#include "services/AudioService.h"
#include "services/OpenAppsService.h"
#include "services/SettingsService.h"

#include <QString>
#include <optional>
#include <utility>
#include <vector>

namespace Mixers {

struct AudioEndpointOption {
    QString deviceId;
    QString name;
    bool isDefault = false;
    bool isCapture = false;
    bool isDisconnectedPlaceholder = false;

    QString displayLabel() const {
        if (isDisconnectedPlaceholder) return name + QStringLiteral(" (desconectado)");
        return isDefault ? (QStringLiteral("✓ ") + name) : name;
    }
};

struct ProfileSwitchResult {
    bool ok = false;
    QString message;
    QString appliedName;
};

class AutoAudioSwitchService {
public:
    static QString getFriendlyVoiceAppName(const QString& processName);
    static int getResponseIntervalMs(const QString& mode);
    static QString normalizeProcessName(const QString& rawInput);
    static QString getFriendlyGameName(const QString& processName);
    static bool isProcessOrAliasRunning(const QString& watchedProcess, const CaseInsensitiveSet& runningProcessNames);
    static QString findRunningWatchedGame(
        const CaseInsensitiveSet& runningProcessNames,
        const CaseInsensitiveSet& watchedGames,
        const QString& zefirActiveGame = {},
        const ProcessSnapshot* procSnap = nullptr);
    static bool isLikelyBluetoothHandsFree(const QString& deviceName);
    static bool isLikelyHeadsetOutput(const QString& deviceId, const QString& name);
    static bool isLikelySpeakerOutput(const QString& deviceId, const QString& name);
    static bool isLikelyWebcamMic(const QString& deviceId, const QString& name);

    static std::vector<AudioEndpointOption> buildComboList(
        const std::vector<AudioEndpointOption>& activeDevices,
        const QString& savedId,
        const QString& savedName,
        bool isCapture,
        bool includeNone);

    static std::vector<AudioEndpointOption> getPlaybackDevices(AudioService& audio);
    static std::vector<AudioEndpointOption> getCaptureDevices(AudioService& audio);
    static std::optional<AudioEndpointOption> getDefaultPlaybackDevice(AudioService& audio);
    static std::optional<AudioEndpointOption> getDefaultCaptureDevice(AudioService& audio);

    static bool isDeviceCurrentlyDefault(
        AudioService& audio,
        const QString& deviceId,
        const QString& fallbackName,
        bool isCapture);

    static ProfileSwitchResult setDefaultDevice(
        AudioService& audio,
        const QString& deviceId,
        const QString& fallbackName,
        bool isCapture);

    static ProfileSwitchResult applyAudioProfile(
        AudioService& audio,
        const UserSettings& settings,
        bool toHeadset);

    static std::optional<float> getDeviceMasterVolume(
        AudioService& audio,
        const QString& deviceId,
        const QString& fallbackName);

    static bool setDeviceMasterVolume(
        AudioService& audio,
        const QString& deviceId,
        const QString& fallbackName,
        float scalarVolume);

    static bool isVoiceCallActive(
        AudioService& audio,
        const ProcessSnapshot* procSnapshot,
        const CaseInsensitiveSet* runningProcessNames,
        QString& outVoiceAppLabel,
        const CaseInsensitiveSet* watchedVoiceApps = nullptr);
};

} // namespace Mixers
