#pragma once

#include "services/OpenAppsService.h"
#include "services/SettingsService.h"

#include <QColor>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <cstdint>
#include <map>
#include <optional>
#include <pulse/def.h>
#include <utility>
#include <vector>

struct pa_threaded_mainloop;
struct pa_context;
struct pa_stream;
struct pa_sink_input_info;

namespace Mixers {

struct AppSessionInfo {
    QString appId;
    QString displayName;
    QString exePath;
    QString iconName;
    float volume = 1.0f;
    bool muted = false;
    float peakLevel = 0.0f;
    bool isActive = false;
    bool hasAudioSession = true;
    bool isSystemSounds = false;
    QStringList sessionInstanceIds;
};

struct OutputDeviceInfo {
    QString deviceId; // PulseAudio sink name
    QString name;     // Friendly description
    bool isDefault = false;
};

struct MicrophoneInfo {
    QString deviceId; // PulseAudio source name
    QString name;     // Friendly description
    float volume = 1.0f;
    bool muted = false;
    float peakLevel = 0.0f;
    bool isDefault = false;
};

struct CaptureStreamInfo {
    uint32_t index = 0;
    uint32_t pid = 0;
    QString binary;
    QString appName;
    bool corked = false;
};

struct PlaybackStreamInfo {
    uint32_t index = 0;
    uint32_t pid = 0;
    QString binary;
    QString appName;
    QString mediaName;
    bool corked = false;
};

struct DesiredAppState {
    std::optional<float> volume;
    std::optional<bool> muted;
};

class AudioService : public QObject {
    Q_OBJECT
public:
    static inline const QString SystemSoundsId = QStringLiteral("__system_sounds__");

    explicit AudioService(QObject* parent = nullptr);
    ~AudioService() override;

    bool connectToServer(int timeoutMs = 1500);
    bool isConnected() const { return m_connected.load(); }
    QString serverInfoSummary() const;

    void markEndpointsDirty();
    void ensureCaptureEndpointsReady();
    void setPeakMonitoringEnabled(bool enabled);
    void setMicPeakMonitoringEnabled(bool enabled);

    QString getOutputDeviceName();
    QString getDefaultOutputDeviceId();
    QString getDefaultInputDeviceId();
    float getMasterVolume();
    void setMasterVolume(float volume);
    bool getMasterMute();
    void setMasterMute(bool muted);
    float getMasterPeak();

    std::optional<float> getSinkVolume(const QString& sinkName);
    bool setSinkVolume(const QString& sinkName, float volume);

    std::vector<OutputDeviceInfo> listOutputDevices();
    std::vector<MicrophoneInfo> listInputDevices();
    bool setDefaultOutputDevice(const QString& sinkName);
    bool setDefaultInputDevice(const QString& sourceName);

    void setDesiredAppState(const QString& appId, std::optional<float> volume, std::optional<bool> muted);
    void clearDesiredAppState(const QString& appId);

    std::vector<AppSessionInfo> refreshAppSessions(const ProcessSnapshot* procSnap = nullptr);
    std::map<QString, float, CaseInsensitiveLess> getAppPeaks();
    void setAppVolume(const QString& appId, float volume);
    void setAppMute(const QString& appId, bool muted);
    QString getAppOutputSinkName(const QString& appId);
    bool moveAppToOutputDevice(const QString& appId, const QString& deviceId);

    std::vector<MicrophoneInfo> refreshMicrophones();
    std::map<QString, float, CaseInsensitiveLess> getMicPeaks();
    void setMicVolume(const QString& sourceName, float volume);
    void setMicMute(const QString& sourceName, bool muted);
    bool areAllMicsMuted();
    bool toggleAllMicsMute();

    std::vector<CaptureStreamInfo> getActiveCaptureStreams();
    std::vector<PlaybackStreamInfo> getActivePlaybackStreams();

    static std::pair<QString, QString> splitEndpointId(const QString& deviceId);
    static QString simplifyOutputLabel(const QString& portName, const QString& portDesc, const QString& sinkDesc);
    static QString simplifyInputLabel(const QString& portName, const QString& portDesc, const QString& sourceDesc);
    static void ensureAlsaAutoMuteDisabled();

    bool isMicTesting() const { return m_micTestStream != nullptr; }
    bool startMicTest();
    void stopMicTest();

    static std::pair<QString, QColor> classifyMicQuality(float peak, bool muted);

signals:
    void sessionsChanged();
    void devicesChanged();
    void captureActivityChanged();

private:
    struct CachedSinkInput {
        uint32_t index = 0;
        uint32_t channels = 2;
        uint32_t sinkIndex = 0;
        QString sinkName;
        QString appId;
    };

    struct PeakMonitor {
        pa_stream* stream = nullptr;
        uint32_t targetIndex = 0; // sink-input index (0 if monitoring a source directly)
        QString key;              // appId or sourceName or "__master__"
        bool isMic = false;
        std::atomic<float> peak{ 0.0f };
    };

    static void contextStateCb(pa_context* ctx, void* userdata);
    static void subscribeCb(pa_context* ctx, pa_subscription_event_type_t type, uint32_t idx, void* userdata);
    static void newSinkInputInfoCb(pa_context* ctx, const pa_sink_input_info* info, int eol, void* userdata);
    static void peakStreamReadCb(pa_stream* s, size_t length, void* userdata);
    static void orphanStreamStateCb(pa_stream* s, void* userdata);

    void teardownPulse();
    void handleSubscriptionEvent(int facility, int eventType, uint32_t idx);
    void applyPreStateToSinkInput(const pa_sink_input_info* info);
    void syncPeakStreamsLocked(const QString& defaultSinkMonitor,
                               const std::vector<std::pair<QString, uint32_t>>& activeSinkInputs,
                               const std::vector<QString>& micSources);
    void destroyAllPeakStreamsLocked();
    void destroyStreamLocked(PeakMonitor* mon);
    PeakMonitor* takeOrphanLocked(bool isMic, const QString& key, uint32_t targetIndex);
    bool waitForOperationLocked(void* op, int timeoutMs = 1000);

    pa_threaded_mainloop* m_mainloop = nullptr;
    pa_context* m_context = nullptr;
    std::atomic<bool> m_connected{ false };
    std::atomic<bool> m_shuttingDown{ false };
    std::atomic<bool> m_peaksEnabled{ false };
    std::atomic<bool> m_micPeaksEnabled{ true };
    std::atomic<bool> m_endpointsDirty{ true };

    QString m_defaultSinkName;
    QString m_defaultSinkPort;
    QString m_defaultSinkDesc;
    QString m_defaultSinkMonitor;
    QString m_defaultSourceName;
    QString m_defaultSourcePort;
    QString m_serverName;

    mutable QMutex m_stateMutex;
    CaseInsensitiveMap<DesiredAppState> m_desiredAppStates;
    CaseInsensitiveMap<std::vector<CachedSinkInput>> m_appSinkInputs;
    CaseInsensitiveMap<uint32_t> m_micChannels;
    std::map<QString, float, CaseInsensitiveLess> m_smoothedAppPeaks;
    std::map<QString, float, CaseInsensitiveLess> m_smoothedMicPeaks;
    float m_smoothedMasterPeak = 0.0f;

    PeakMonitor* m_masterPeak = nullptr;
    std::vector<PeakMonitor*> m_appPeakMonitors;
    std::vector<PeakMonitor*> m_micPeakMonitors;
    std::vector<PeakMonitor*> m_pendingDisconnect;
    pa_stream* m_micTestStream = nullptr;
};

} // namespace Mixers
