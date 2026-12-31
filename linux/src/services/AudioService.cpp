#include "services/AudioService.h"
#include "AppLog.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <pulse/pulseaudio.h>
#include <unistd.h>

namespace Mixers {

namespace {

float volumeToScalar(const pa_cvolume& cv) {
    if (cv.channels == 0) return 1.0f;
    const pa_volume_t maxv = pa_cvolume_max(&cv);
    return std::clamp(static_cast<float>(maxv) / static_cast<float>(PA_VOLUME_NORM), 0.0f, 1.0f);
}

pa_cvolume scalarToVolume(float scalar, uint8_t channels) {
    pa_cvolume cv;
    const uint8_t ch = channels == 0 ? 2 : channels;
    const pa_volume_t v = static_cast<pa_volume_t>(std::lround(std::clamp(scalar, 0.0f, 1.0f) * PA_VOLUME_NORM));
    pa_cvolume_set(&cv, ch, v);
    return cv;
}

QString propString(const pa_proplist* pl, const char* key) {
    if (!pl) return {};
    const char* val = pa_proplist_gets(pl, key);
    return val ? QString::fromUtf8(val).trimmed() : QString();
}

uint32_t propUInt(const pa_proplist* pl, const char* key) {
    const QString s = propString(pl, key);
    bool ok = false;
    const uint32_t v = s.toUInt(&ok);
    return ok ? v : 0;
}

bool isOurOwnStream(const pa_proplist* pl, uint32_t ownPid) {
    if (!pl) return false;
    const uint32_t pid = propUInt(pl, PA_PROP_APPLICATION_PROCESS_ID);
    if (pid != 0 && pid == ownPid) return true;
    const QString appName = propString(pl, PA_PROP_APPLICATION_NAME);
    if (appName.startsWith(QStringLiteral("Mixers"), Qt::CaseInsensitive)) return true;
    return false;
}

QString shortSinkLabel(const QString& desc) {
    QString s = desc.trimmed();
    const QStringList suffixes = {
        QStringLiteral(" Estéreo analógico"),
        QStringLiteral(" Estéreo digital (HDMI)"),
        QStringLiteral(" Estéreo digital"),
        QStringLiteral(" Analog Stereo"),
        QStringLiteral(" Digital Stereo (HDMI)"),
        QStringLiteral(" Digital Stereo"),
        QStringLiteral(" High Definition Audio Controller")
    };
    for (const QString& suf : suffixes) {
        if (s.endsWith(suf, Qt::CaseInsensitive)) {
            s.chop(suf.size());
            break;
        }
    }
    if (s.compare(QStringLiteral("Áudio interno"), Qt::CaseInsensitive) == 0 ||
        s.compare(QStringLiteral("Built-in Audio"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    return s.trimmed();
}

QString stripDeletedSuffix(QString name) {
    name = name.trimmed();
    if (name.endsWith(QStringLiteral(" (deleted)"), Qt::CaseInsensitive)) {
        name.chop(10);
    }
    return name.trimmed();
}

std::pair<QString, QString> resolveStreamIdentity(
    uint32_t pid,
    const QString& binary,
    const QString& appName,
    const QString& mediaName,
    const ProcessSnapshot& procSnap,
    QString& outExePath) {
    QString rawName = stripDeletedSuffix(binary);
    if (rawName.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        rawName.chop(4);
    }

    // Electron/Chromium/QtWebEngine wrappers where application.name identifies the real app (e.g., Discord, Vesktop, ZapZap)
    const QString lowerBin = rawName.toLower();
    if ((lowerBin.isEmpty() || lowerBin == QStringLiteral("electron") ||
         lowerBin == QStringLiteral("chromium") || lowerBin == QStringLiteral("qtwebengineprocess")) &&
        !appName.isEmpty()) {
        const QString lowerApp = appName.toLower();
        if (lowerApp.contains(QStringLiteral("discord")) ||
            lowerApp.contains(QStringLiteral("vesktop")) ||
            lowerApp.contains(QStringLiteral("armcord")) ||
            lowerApp.contains(QStringLiteral("spotify")) ||
            lowerApp.contains(QStringLiteral("teamspeak")) ||
            lowerApp.contains(QStringLiteral("whatsapp")) ||
            lowerApp.contains(QStringLiteral("telegram")) ||
            lowerApp.contains(QStringLiteral("slack")) ||
            lowerApp.contains(QStringLiteral("teams")) ||
            lowerApp.contains(QStringLiteral("antigravity")) ||
            lowerApp.contains(QStringLiteral("zapzap"))) {
            rawName = appName;
        }
    }

    if (pid != 0) {
        auto [hostPid, hostName, hostPath] = OpenAppsService::resolveHostProcess(pid, rawName, {}, procSnap);
        if (!hostName.isEmpty()) {
            // If hostName is wine/electron, keep more descriptive appName/mediaName if available
            const QString lh = hostName.toLower();
            if ((lh == QStringLiteral("wine64-preloader") || lh == QStringLiteral("electron")) && !appName.isEmpty()) {
                rawName = appName;
            } else {
                rawName = hostName;
            }
        }
        outExePath = hostPath;
    }

    if (rawName.isEmpty()) rawName = !appName.isEmpty() ? appName : mediaName;
    return OpenAppsService::normalizeAppIdentity(rawName);
}

} // namespace

AudioService::AudioService(QObject* parent) : QObject(parent) {
    connectToServer(1200);
}

AudioService::~AudioService() {
    m_shuttingDown.store(true);
    stopMicTest();
    teardownPulse();
}

void AudioService::teardownPulse() {
    if (m_mainloop) {
        pa_threaded_mainloop_lock(m_mainloop);
        destroyAllPeakStreamsLocked();
        for (auto* mon : m_pendingDisconnect) {
            if (mon->stream) {
                pa_stream_set_read_callback(mon->stream, nullptr, nullptr);
                pa_stream_set_state_callback(mon->stream, nullptr, nullptr);
                if (pa_stream_get_state(mon->stream) == PA_STREAM_READY) {
                    pa_stream_disconnect(mon->stream);
                }
                pa_stream_unref(mon->stream);
                mon->stream = nullptr;
            }
            delete mon;
        }
        m_pendingDisconnect.clear();
        if (m_micTestStream) {
            pa_stream_set_read_callback(m_micTestStream, nullptr, nullptr);
            pa_stream_set_state_callback(m_micTestStream, nullptr, nullptr);
            if (pa_stream_get_state(m_micTestStream) == PA_STREAM_READY) {
                pa_stream_disconnect(m_micTestStream);
            }
            pa_stream_unref(m_micTestStream);
            m_micTestStream = nullptr;
        }
        if (m_context) {
            pa_context_set_state_callback(m_context, nullptr, nullptr);
            pa_context_set_subscribe_callback(m_context, nullptr, nullptr);
            pa_context_disconnect(m_context);
            pa_context_unref(m_context);
            m_context = nullptr;
        }
        m_connected.store(false);
        pa_threaded_mainloop_unlock(m_mainloop);
        pa_threaded_mainloop_stop(m_mainloop);
        pa_threaded_mainloop_free(m_mainloop);
        m_mainloop = nullptr;
    }
}

void AudioService::contextStateCb(pa_context* ctx, void* userdata) {
    auto* self = static_cast<AudioService*>(userdata);
    const pa_context_state_t state = pa_context_get_state(ctx);
    if (state == PA_CONTEXT_READY) {
        self->m_connected.store(true);
        pa_threaded_mainloop_signal(self->m_mainloop, 0);
    } else if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED) {
        self->m_connected.store(false);
        pa_threaded_mainloop_signal(self->m_mainloop, 0);
    }
}

void AudioService::subscribeCb(pa_context* /*ctx*/, pa_subscription_event_type_t type, uint32_t idx, void* userdata) {
    auto* self = static_cast<AudioService*>(userdata);
    if (self->m_shuttingDown.load()) return;
    self->handleSubscriptionEvent(static_cast<int>(type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK),
                                  static_cast<int>(type & PA_SUBSCRIPTION_EVENT_TYPE_MASK),
                                  idx);
}

void AudioService::newSinkInputInfoCb(pa_context* /*ctx*/, const pa_sink_input_info* info, int eol, void* userdata) {
    if (eol != 0 || !info) return;
    auto* self = static_cast<AudioService*>(userdata);
    if (self->m_shuttingDown.load()) return;
    self->applyPreStateToSinkInput(info);
}

void AudioService::peakStreamReadCb(pa_stream* s, size_t /*length*/, void* userdata) {
    auto* mon = static_cast<PeakMonitor*>(userdata);
    const void* data = nullptr;
    size_t nbytes = 0;
    while (pa_stream_peek(s, &data, &nbytes) == 0 && nbytes > 0) {
        if (data && nbytes >= sizeof(float)) {
            float sample = 0.0f;
            std::memcpy(&sample, data, sizeof(float));
            const float absPeak = std::clamp(std::fabs(sample), 0.0f, 1.0f);
            float prev = mon->peak.load(std::memory_order_relaxed);
            if (absPeak > prev) {
                mon->peak.store(absPeak, std::memory_order_relaxed);
            }
        }
        pa_stream_drop(s);
    }
}

void AudioService::handleSubscriptionEvent(int facility, int eventType, uint32_t idx) {
    bool emitSessions = false;
    bool emitDevices = false;
    bool emitCapture = false;

    if (facility == PA_SUBSCRIPTION_EVENT_SINK_INPUT) {
        if (eventType == PA_SUBSCRIPTION_EVENT_NEW && m_context) {
            // Immediately query new stream so pre-volume/pre-mute applies on first ms
            pa_operation* op = pa_context_get_sink_input_info(m_context, idx, &AudioService::newSinkInputInfoCb, this);
            if (op) pa_operation_unref(op);
        }
        emitSessions = true;
        emitCapture = true;
    } else if (facility == PA_SUBSCRIPTION_EVENT_SINK ||
               facility == PA_SUBSCRIPTION_EVENT_SOURCE ||
               facility == PA_SUBSCRIPTION_EVENT_SERVER) {
        m_endpointsDirty.store(true);
        emitDevices = true;
        emitSessions = true;
    } else if (facility == PA_SUBSCRIPTION_EVENT_SOURCE_OUTPUT) {
        emitCapture = true;
    }

    if (emitSessions) {
        QMetaObject::invokeMethod(this, [this]() { emit sessionsChanged(); }, Qt::QueuedConnection);
    }
    if (emitDevices) {
        QMetaObject::invokeMethod(this, [this]() { emit devicesChanged(); }, Qt::QueuedConnection);
    }
    if (emitCapture) {
        QMetaObject::invokeMethod(this, [this]() { emit captureActivityChanged(); }, Qt::QueuedConnection);
    }
}

void AudioService::applyPreStateToSinkInput(const pa_sink_input_info* info) {
    if (!info || !m_context) return;
    if (isOurOwnStream(info->proplist, static_cast<uint32_t>(getpid()))) return;

    const uint32_t pid = propUInt(info->proplist, PA_PROP_APPLICATION_PROCESS_ID);
    const QString bin = stripDeletedSuffix(propString(info->proplist, PA_PROP_APPLICATION_PROCESS_BINARY));
    const QString appName = propString(info->proplist, PA_PROP_APPLICATION_NAME);
    const QString mediaName = propString(info->proplist, PA_PROP_MEDIA_NAME);

    QString raw = !bin.isEmpty() ? bin : appName;
    if (raw.isEmpty()) raw = mediaName;
    auto [appId, _] = OpenAppsService::normalizeAppIdentity(raw);

    // Quick lookup by normalized identity (and fallback via PID if needed)
    DesiredAppState desired;
    bool found = false;
    {
        QMutexLocker locker(&m_stateMutex);
        auto it = m_desiredAppStates.find(appId);
        if (it != m_desiredAppStates.end()) {
            desired = it->second;
            found = true;
        }
    }
    if (!found && pid != 0) {
        const QString exePath = OpenAppsService::getProcessExePathSafe(pid);
        if (!exePath.isEmpty()) {
            auto [pAppId, __] = OpenAppsService::normalizeAppIdentity(QFileInfo(exePath).fileName());
            QMutexLocker locker(&m_stateMutex);
            auto it = m_desiredAppStates.find(pAppId);
            if (it != m_desiredAppStates.end()) {
                desired = it->second;
                found = true;
            }
        }
    }
    if (!found) return;

    if (desired.volume.has_value()) {
        const pa_cvolume cv = scalarToVolume(*desired.volume, info->channel_map.channels);
        pa_operation* op = pa_context_set_sink_input_volume(m_context, info->index, &cv, nullptr, nullptr);
        if (op) pa_operation_unref(op);
    }
    if (desired.muted.has_value()) {
        pa_operation* op = pa_context_set_sink_input_mute(m_context, info->index, *desired.muted ? 1 : 0, nullptr, nullptr);
        if (op) pa_operation_unref(op);
    }
}

bool AudioService::connectToServer(int timeoutMs) {
    if (m_connected.load()) return true;
    teardownPulse();

    m_mainloop = pa_threaded_mainloop_new();
    if (!m_mainloop) {
        AppLog::logError(QStringLiteral("AudioService"), QStringLiteral("Falha ao criar pa_threaded_mainloop"));
        return false;
    }

    pa_mainloop_api* api = pa_threaded_mainloop_get_api(m_mainloop);
    pa_proplist* pl = pa_proplist_new();
    pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Mixers");
    pa_proplist_sets(pl, PA_PROP_APPLICATION_ID, "dev.mixers.linux");
    pa_proplist_sets(pl, PA_PROP_APPLICATION_ICON_NAME, "audio-volume-high");
    m_context = pa_context_new_with_proplist(api, "Mixers", pl);
    pa_proplist_free(pl);

    if (!m_context) {
        pa_threaded_mainloop_free(m_mainloop);
        m_mainloop = nullptr;
        return false;
    }

    pa_context_set_state_callback(m_context, &AudioService::contextStateCb, this);
    pa_context_set_subscribe_callback(m_context, &AudioService::subscribeCb, this);

    pa_threaded_mainloop_lock(m_mainloop);
    if (pa_context_connect(m_context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0) {
        pa_threaded_mainloop_unlock(m_mainloop);
        teardownPulse();
        return false;
    }

    if (pa_threaded_mainloop_start(m_mainloop) < 0) {
        pa_threaded_mainloop_unlock(m_mainloop);
        teardownPulse();
        return false;
    }

    const pa_usec_t deadline = pa_rtclock_now() + static_cast<pa_usec_t>(timeoutMs) * 1000;
    while (true) {
        const pa_context_state_t st = pa_context_get_state(m_context);
        if (st == PA_CONTEXT_READY) {
            m_connected.store(true);
            break;
        }
        if (st == PA_CONTEXT_FAILED || st == PA_CONTEXT_TERMINATED) {
            m_connected.store(false);
            break;
        }
        if (pa_rtclock_now() >= deadline) {
            break;
        }
        pa_threaded_mainloop_wait(m_mainloop);
    }

    if (m_connected.load()) {
        const pa_subscription_mask_t mask = static_cast<pa_subscription_mask_t>(
            PA_SUBSCRIPTION_MASK_SINK |
            PA_SUBSCRIPTION_MASK_SOURCE |
            PA_SUBSCRIPTION_MASK_SINK_INPUT |
            PA_SUBSCRIPTION_MASK_SOURCE_OUTPUT |
            PA_SUBSCRIPTION_MASK_SERVER);
        pa_operation* op = pa_context_subscribe(m_context, mask, nullptr, nullptr);
        if (op) pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_mainloop);

    if (!m_connected.load()) {
        teardownPulse();
        return false;
    }
    // Disable ALSA hardware Auto-Mute Mode asynchronously so rear Line-Out speakers work
    // even when front headphones remain physically plugged in.
    QTimer::singleShot(0, this, []() { AudioService::ensureAlsaAutoMuteDisabled(); });
    return true;
}

void AudioService::ensureAlsaAutoMuteDisabled() {
    for (int card = 0; card < 8; ++card) {
        if (!QDir(QStringLiteral("/proc/asound/card%1").arg(card)).exists()) continue;

        QProcess check;
        check.start(QStringLiteral("amixer"), { QStringLiteral("-c"), QString::number(card),
                                                QStringLiteral("sget"), QStringLiteral("Auto-Mute Mode") });
        if (!check.waitForFinished(1200) || check.exitCode() != 0) continue;

        const QString out = QString::fromUtf8(check.readAllStandardOutput());
        if (out.contains(QStringLiteral("Item0: 'Enabled'"), Qt::CaseInsensitive)) {
            QProcess set;
            set.start(QStringLiteral("amixer"), { QStringLiteral("-c"), QString::number(card),
                                                  QStringLiteral("sset"), QStringLiteral("Auto-Mute Mode"),
                                                  QStringLiteral("Disabled") });
            if (set.waitForFinished(1200) && set.exitCode() == 0) {
                AppLog::logInfo(QStringLiteral("AudioService"),
                                QStringLiteral("Auto-Mute Mode desativado na placa ALSA card%1 para liberar alto-falantes traseiros.").arg(card));
            }
        }
    }
}

bool AudioService::waitForOperationLocked(void* opPtr, int /*timeoutMs*/) {
    auto* op = static_cast<pa_operation*>(opPtr);
    if (!op) return false;
    while (pa_operation_get_state(op) == PA_OPERATION_RUNNING) {
        if (!m_connected.load() || m_shuttingDown.load()) break;
        pa_threaded_mainloop_wait(m_mainloop);
    }
    const bool done = pa_operation_get_state(op) == PA_OPERATION_DONE;
    pa_operation_unref(op);
    return done;
}

QString AudioService::serverInfoSummary() const {
    if (!m_connected.load() || !m_context || !m_mainloop) {
        return QStringLiteral("Desconectado");
    }
    struct InfoCtx {
        pa_threaded_mainloop* ml;
        QString summary;
    } ctx{ m_mainloop, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_server_info(m_context, [](pa_context*, const pa_server_info* i, void* u) {
        auto* c = static_cast<InfoCtx*>(u);
        if (i) {
            c->summary = QStringLiteral("%1 v%2 | Default Sink: %3 | Default Source: %4")
                             .arg(QString::fromUtf8(i->server_name ? i->server_name : "?"),
                                  QString::fromUtf8(i->server_version ? i->server_version : "?"),
                                  QString::fromUtf8(i->default_sink_name ? i->default_sink_name : "?"),
                                  QString::fromUtf8(i->default_source_name ? i->default_source_name : "?"));
        }
        pa_threaded_mainloop_signal(c->ml, 0);
    }, &ctx);
    if (op) {
        while (pa_operation_get_state(op) == PA_OPERATION_RUNNING) {
            pa_threaded_mainloop_wait(m_mainloop);
        }
        pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_mainloop);
    return ctx.summary;
}

void AudioService::markEndpointsDirty() {
    m_endpointsDirty.store(true);
}

void AudioService::ensureCaptureEndpointsReady() {
    if (!m_connected.load()) connectToServer(800);
}

void AudioService::setPeakMonitoringEnabled(bool enabled) {
    m_peaksEnabled.store(enabled);
    if (!enabled && m_mainloop) {
        pa_threaded_mainloop_lock(m_mainloop);
        destroyAllPeakStreamsLocked();
        pa_threaded_mainloop_unlock(m_mainloop);
    }
}

void AudioService::setMicPeakMonitoringEnabled(bool enabled) {
    m_micPeaksEnabled.store(enabled);
}

std::pair<QString, QString> AudioService::splitEndpointId(const QString& deviceId) {
    const int sep = deviceId.indexOf(QStringLiteral("::"));
    if (sep < 0) return { deviceId, QString() };
    return { deviceId.left(sep), deviceId.mid(sep + 2) };
}

QString AudioService::simplifyOutputLabel(const QString& portName, const QString& portDesc, const QString& sinkDesc) {
    const QString pn = portName.trimmed().toLower();
    const QString pd = portDesc.trimmed().toLower();
    const QString sd = sinkDesc.trimmed().toLower();

    if (pn.contains(QStringLiteral("lineout")) || pn.contains(QStringLiteral("speaker")) ||
        pd.contains(QStringLiteral("saída de linha")) || pd.contains(QStringLiteral("alto-falante")) ||
        pd.contains(QStringLiteral("line out")) || pd.contains(QStringLiteral("speaker"))) {
        return QStringLiteral("Alto-falante");
    }
    if (pn.contains(QStringLiteral("headphone")) || pn.contains(QStringLiteral("headset")) ||
        pd.contains(QStringLiteral("fone")) || pd.contains(QStringLiteral("headphone")) ||
        pd.contains(QStringLiteral("headset"))) {
        return QStringLiteral("Fones de ouvido");
    }
    if (pn.contains(QStringLiteral("hdmi")) || pn.contains(QStringLiteral("displayport")) ||
        pd.contains(QStringLiteral("hdmi")) || sd.contains(QStringLiteral("hdmi"))) {
        return QStringLiteral("Monitor (HDMI)");
    }
    if (!portDesc.trimmed().isEmpty()) return portDesc.trimmed();
    const QString shortSink = shortSinkLabel(sinkDesc);
    return shortSink.isEmpty() ? sinkDesc.trimmed() : shortSink;
}

QString AudioService::simplifyInputLabel(const QString& portName, const QString& portDesc, const QString& sourceDesc) {
    const QString pn = portName.trimmed().toLower();
    const QString pd = portDesc.trimmed().toLower();
    const QString sd = sourceDesc.trimmed().toLower();

    if (pn.contains(QStringLiteral("front-mic")) || pd.contains(QStringLiteral("microfone frontal")) ||
        pd.contains(QStringLiteral("front microphone"))) {
        return QStringLiteral("Microfone frontal");
    }
    if (pn.contains(QStringLiteral("rear-mic")) || pd.contains(QStringLiteral("microfone traseiro")) ||
        pd.contains(QStringLiteral("rear microphone"))) {
        return QStringLiteral("Microfone traseiro");
    }
    if (sd.contains(QStringLiteral("webcam")) || pd.contains(QStringLiteral("webcam"))) {
        QString cam = shortSinkLabel(sourceDesc);
        if (cam.startsWith(QStringLiteral("Logi "), Qt::CaseInsensitive)) {
            cam = cam.mid(5).trimmed();
        }
        return cam.isEmpty() ? QStringLiteral("Webcam") : cam;
    }
    if (pn.contains(QStringLiteral("headset")) || pd.contains(QStringLiteral("headset"))) {
        return QStringLiteral("Microfone do headset");
    }
    if (pd.compare(QStringLiteral("microfone"), Qt::CaseInsensitive) == 0 ||
        pd.compare(QStringLiteral("microphone"), Qt::CaseInsensitive) == 0) {
        const QString shortSrc = shortSinkLabel(sourceDesc);
        return shortSrc.isEmpty() ? QStringLiteral("Microfone") : shortSrc;
    }
    if (!portDesc.trimmed().isEmpty()) return portDesc.trimmed();
    const QString shortSrc = shortSinkLabel(sourceDesc);
    return shortSrc.isEmpty() ? QStringLiteral("Microfone") : shortSrc;
}

void AudioService::orphanStreamStateCb(pa_stream* s, void* userdata) {
    if (!s || !userdata) return;
    auto* self = static_cast<AudioService*>(userdata);
    const pa_stream_state_t st = pa_stream_get_state(s);
    if (st != PA_STREAM_READY && st != PA_STREAM_FAILED && st != PA_STREAM_TERMINATED) return;

    // Called from PipeWire's threaded mainloop (already locked)
    for (auto it = self->m_pendingDisconnect.begin(); it != self->m_pendingDisconnect.end(); ++it) {
        if ((*it)->stream == s) {
            PeakMonitor* mon = *it;
            self->m_pendingDisconnect.erase(it);
            pa_stream_set_state_callback(s, nullptr, nullptr);
            pa_stream_set_read_callback(s, nullptr, nullptr);
            if (st == PA_STREAM_READY) pa_stream_disconnect(s);
            pa_stream_unref(s);
            mon->stream = nullptr;
            delete mon;
            return;
        }
    }
}

void AudioService::destroyStreamLocked(PeakMonitor* mon) {
    if (!mon) return;
    pa_stream* s = mon->stream;
    if (!s) {
        delete mon;
        return;
    }
    pa_stream_set_read_callback(s, nullptr, nullptr);
    const pa_stream_state_t st = pa_stream_get_state(s);
    if (st == PA_STREAM_CREATING) {
        // libpulse returns PA_ERR_BADSTATE (-15) on disconnect while CREATING in PipeWire.
        // Keep the monitor in m_pendingDisconnect so we either reuse it on next open OR
        // cleanly disconnect+unref it the moment PA_STREAM_READY arrives.
        pa_stream_set_state_callback(s, &AudioService::orphanStreamStateCb, this);
        m_pendingDisconnect.push_back(mon);
        return;
    }
    pa_stream_set_state_callback(s, nullptr, nullptr);
    if (st == PA_STREAM_READY) {
        pa_stream_disconnect(s);
    }
    pa_stream_unref(s);
    mon->stream = nullptr;
    delete mon;
}

AudioService::PeakMonitor* AudioService::takeOrphanLocked(bool isMic, const QString& key, uint32_t targetIndex) {
    for (auto it = m_pendingDisconnect.begin(); it != m_pendingDisconnect.end(); ++it) {
        PeakMonitor* mon = *it;
        if (mon->isMic == isMic && mon->key == key && mon->targetIndex == targetIndex && mon->stream) {
            m_pendingDisconnect.erase(it);
            pa_stream_set_state_callback(mon->stream, nullptr, nullptr);
            pa_stream_set_read_callback(mon->stream, &AudioService::peakStreamReadCb, mon);
            mon->peak.store(0.0f, std::memory_order_relaxed);
            return mon;
        }
    }
    return nullptr;
}

void AudioService::destroyAllPeakStreamsLocked() {
    if (m_masterPeak) {
        destroyStreamLocked(m_masterPeak);
        m_masterPeak = nullptr;
    }
    for (auto* mon : m_appPeakMonitors) {
        destroyStreamLocked(mon);
    }
    m_appPeakMonitors.clear();
    for (auto* mon : m_micPeakMonitors) {
        destroyStreamLocked(mon);
    }
    m_micPeakMonitors.clear();
}

void AudioService::syncPeakStreamsLocked(
    const QString& defaultSinkMonitor,
    const std::vector<std::pair<QString, uint32_t>>& activeSinkInputs,
    const std::vector<QString>& micSources) {
    // Also ensure source-output cleanup on Wayland: force destroy when disabling
    if (!m_peaksEnabled.load() || !m_context || !m_connected.load()) {
        destroyAllPeakStreamsLocked();
        return;
    }

    pa_sample_spec ss;
    ss.format = PA_SAMPLE_FLOAT32LE;
    ss.rate = 25;
    ss.channels = 1;

    pa_buffer_attr attr;
    attr.maxlength = static_cast<uint32_t>(-1);
    attr.tlength = static_cast<uint32_t>(-1);
    attr.prebuf = static_cast<uint32_t>(-1);
    attr.minreq = static_cast<uint32_t>(-1);
    attr.fragsize = sizeof(float);

    const pa_stream_flags_t flags = static_cast<pa_stream_flags_t>(
        PA_STREAM_PEAK_DETECT |
        PA_STREAM_DONT_MOVE |
        PA_STREAM_ADJUST_LATENCY |
        PA_STREAM_DONT_INHIBIT_AUTO_SUSPEND);

    // 1. Master peak monitor
    if (!defaultSinkMonitor.isEmpty()) {
        if (!m_masterPeak || m_masterPeak->key != defaultSinkMonitor) {
            if (m_masterPeak) {
                destroyStreamLocked(m_masterPeak);
                m_masterPeak = nullptr;
            }
            if (auto* reused = takeOrphanLocked(false, defaultSinkMonitor, 0)) {
                m_masterPeak = reused;
            } else {
                m_masterPeak = new PeakMonitor();
                m_masterPeak->key = defaultSinkMonitor;
                pa_proplist* pl = pa_proplist_new();
                pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Mixers Peak Monitor");
                pa_proplist_sets(pl, PA_PROP_MEDIA_ROLE, "event");
                m_masterPeak->stream = pa_stream_new_with_proplist(m_context, "Mixers Master Peak", &ss, nullptr, pl);
                pa_proplist_free(pl);
                if (m_masterPeak->stream) {
                    pa_stream_set_read_callback(m_masterPeak->stream, &AudioService::peakStreamReadCb, m_masterPeak);
                    const QByteArray dev = defaultSinkMonitor.toUtf8();
                    pa_stream_connect_record(m_masterPeak->stream, dev.constData(), &attr, flags);
                }
            }
        }
    }

    // 2. Per-sink-input peak monitors
    std::vector<PeakMonitor*> nextAppMonitors;
    for (const auto& [appId, siIndex] : activeSinkInputs) {
        PeakMonitor* existing = nullptr;
        for (auto it = m_appPeakMonitors.begin(); it != m_appPeakMonitors.end(); ++it) {
            if ((*it)->targetIndex == siIndex && (*it)->key == appId) {
                existing = *it;
                m_appPeakMonitors.erase(it);
                break;
            }
        }
        if (existing) {
            nextAppMonitors.push_back(existing);
        } else if (auto* reused = takeOrphanLocked(false, appId, siIndex)) {
            nextAppMonitors.push_back(reused);
        } else if (!defaultSinkMonitor.isEmpty()) {
            auto* mon = new PeakMonitor();
            mon->key = appId;
            mon->targetIndex = siIndex;
            pa_proplist* pl = pa_proplist_new();
            pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Mixers Peak Monitor");
            pa_proplist_sets(pl, PA_PROP_MEDIA_ROLE, "event");
            mon->stream = pa_stream_new_with_proplist(m_context, "Mixers App Peak", &ss, nullptr, pl);
            pa_proplist_free(pl);
            if (mon->stream) {
                pa_stream_set_monitor_stream(mon->stream, siIndex);
                pa_stream_set_read_callback(mon->stream, &AudioService::peakStreamReadCb, mon);
                const QByteArray dev = defaultSinkMonitor.toUtf8();
                pa_stream_connect_record(mon->stream, dev.constData(), &attr, flags);
            }
            nextAppMonitors.push_back(mon);
        }
    }
    for (auto* stale : m_appPeakMonitors) {
        destroyStreamLocked(stale);
    }
    m_appPeakMonitors = std::move(nextAppMonitors);

    // 3. Mic peak monitors
    std::vector<PeakMonitor*> nextMicMonitors;
    if (m_micPeaksEnabled.load()) {
        for (const QString& src : micSources) {
            PeakMonitor* existing = nullptr;
            for (auto it = m_micPeakMonitors.begin(); it != m_micPeakMonitors.end(); ++it) {
                if ((*it)->key == src) {
                    existing = *it;
                    m_micPeakMonitors.erase(it);
                    break;
                }
            }
            if (existing) {
                nextMicMonitors.push_back(existing);
            } else if (auto* reused = takeOrphanLocked(true, src, 0)) {
                nextMicMonitors.push_back(reused);
            } else {
                auto* mon = new PeakMonitor();
                mon->key = src;
                mon->isMic = true;
                pa_proplist* pl = pa_proplist_new();
                pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Mixers Peak Monitor");
                pa_proplist_sets(pl, PA_PROP_MEDIA_ROLE, "event");
                mon->stream = pa_stream_new_with_proplist(m_context, "Mixers Mic Peak", &ss, nullptr, pl);
                pa_proplist_free(pl);
                if (mon->stream) {
                    pa_stream_set_read_callback(mon->stream, &AudioService::peakStreamReadCb, mon);
                    const QByteArray dev = src.toUtf8();
                    pa_stream_connect_record(mon->stream, dev.constData(), &attr, flags);
                }
                nextMicMonitors.push_back(mon);
            }
        }
    }
    for (auto* stale : m_micPeakMonitors) {
        destroyStreamLocked(stale);
    }
    m_micPeakMonitors = std::move(nextMicMonitors);
}

QString AudioService::getDefaultOutputDeviceId() {
    if (!m_connected.load() || !m_context || !m_mainloop) return {};
    struct Ctx {
        pa_threaded_mainloop* ml;
        QString name;
    } ctx{ m_mainloop, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_server_info(m_context, [](pa_context*, const pa_server_info* i, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (i && i->default_sink_name) c->name = QString::fromUtf8(i->default_sink_name);
        pa_threaded_mainloop_signal(c->ml, 0);
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return ctx.name;
}

QString AudioService::getDefaultInputDeviceId() {
    if (!m_connected.load() || !m_context || !m_mainloop) return {};
    struct Ctx {
        pa_threaded_mainloop* ml;
        QString name;
    } ctx{ m_mainloop, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_server_info(m_context, [](pa_context*, const pa_server_info* i, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (i && i->default_source_name) c->name = QString::fromUtf8(i->default_source_name);
        pa_threaded_mainloop_signal(c->ml, 0);
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return ctx.name;
}

QString AudioService::getOutputDeviceName() {
    const auto devices = listOutputDevices();
    for (const auto& d : devices) {
        if (d.isDefault) return d.name;
    }
    if (!devices.empty()) return devices.front().name;
    return QStringLiteral("Sem saída de áudio");
}

std::vector<OutputDeviceInfo> AudioService::listOutputDevices() {
    std::vector<OutputDeviceInfo> list;
    if (!m_connected.load() || !m_context || !m_mainloop) return list;

    const QString defSink = getDefaultOutputDeviceId();
    struct Ctx {
        pa_threaded_mainloop* ml;
        QString defName;
        std::vector<OutputDeviceInfo>* out;
        QString defDesc;
        QString defPort;
        QString defMon;
    } ctx{ m_mainloop, defSink, &list, {}, {}, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_sink_info_list(m_context, [](pa_context*, const pa_sink_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (!i) return;
        const QString sinkName = QString::fromUtf8(i->name ? i->name : "");
        const QString sinkDesc = QString::fromUtf8(i->description ? i->description : i->name);
        const QString activePort = (i->active_port && i->active_port->name)
            ? QString::fromUtf8(i->active_port->name)
            : QString();
        const bool isDefSink = (!c->defName.isEmpty() && sinkName == c->defName);
        if (isDefSink) {
            c->defDesc = sinkDesc;
            c->defPort = activePort;
            c->defMon = QString::fromUtf8(i->monitor_source_name ? i->monitor_source_name : "");
        }

        // Collect available ports so multi-port ALSA cards expose Headphones and Line-Out separately
        std::vector<std::pair<QString, QString>> availPorts;
        if (i->ports && i->n_ports > 0) {
            for (uint32_t p = 0; p < i->n_ports; ++p) {
                const pa_sink_port_info* pi = i->ports[p];
                if (!pi || !pi->name) continue;
                if (pi->available == PA_PORT_AVAILABLE_NO) continue;
                const QString pn = QString::fromUtf8(pi->name);
                const QString pd = pi->description ? QString::fromUtf8(pi->description) : pn;
                availPorts.emplace_back(pn, pd);
            }
        }

        if (availPorts.size() >= 2) {
            for (const auto& [pn, pd] : availPorts) {
                const QString compositeId = sinkName + QStringLiteral("::") + pn;
                const QString label = simplifyOutputLabel(pn, pd, sinkDesc);
                const bool isDef = isDefSink && (activePort == pn);
                c->out->push_back(OutputDeviceInfo{ compositeId, label, isDef });
            }
        } else {
            const QString pn = availPorts.size() == 1 ? availPorts[0].first : activePort;
            const QString pd = availPorts.size() == 1 ? availPorts[0].second : QString();
            const QString label = simplifyOutputLabel(pn, pd, sinkDesc);
            c->out->push_back(OutputDeviceInfo{ sinkName, label, isDefSink });
        }
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);

    {
        QMutexLocker locker(&m_stateMutex);
        m_defaultSinkName = defSink;
        m_defaultSinkPort = ctx.defPort;
        if (!ctx.defDesc.isEmpty()) m_defaultSinkDesc = ctx.defDesc;
        if (!ctx.defMon.isEmpty()) m_defaultSinkMonitor = ctx.defMon;
    }

    std::sort(list.begin(), list.end(), [](const OutputDeviceInfo& a, const OutputDeviceInfo& b) {
        if (a.isDefault != b.isDefault) return a.isDefault;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

float AudioService::getMasterVolume() {
    if (!m_connected.load()) return 1.0f;
    const QString def = getDefaultOutputDeviceId();
    return getSinkVolume(def).value_or(1.0f);
}

std::optional<float> AudioService::getSinkVolume(const QString& deviceId) {
    const auto [sinkName, _port] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sinkName.isEmpty()) return std::nullopt;
    struct Ctx {
        pa_threaded_mainloop* ml;
        std::optional<float> vol;
    } ctx{ m_mainloop, std::nullopt };

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = sinkName.toUtf8();
    pa_operation* op = pa_context_get_sink_info_by_name(m_context, b.constData(), [](pa_context*, const pa_sink_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (i) c->vol = volumeToScalar(i->volume);
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return ctx.vol;
}

void AudioService::setMasterVolume(float volume) {
    const QString def = getDefaultOutputDeviceId();
    if (!def.isEmpty()) setSinkVolume(def, volume);
}

bool AudioService::setSinkVolume(const QString& deviceId, float volume) {
    const auto [sinkName, _port] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sinkName.isEmpty()) return false;
    struct InfoCtx {
        pa_threaded_mainloop* ml;
        uint8_t channels = 0;
    } ictx{ m_mainloop, 0 };

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = sinkName.toUtf8();
    pa_operation* infoOp = pa_context_get_sink_info_by_name(m_context, b.constData(), [](pa_context*, const pa_sink_info* i, int eol, void* u) {
        auto* c = static_cast<InfoCtx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (i) c->channels = i->channel_map.channels;
    }, &ictx);
    waitForOperationLocked(infoOp);

    if (ictx.channels == 0) {
        pa_threaded_mainloop_unlock(m_mainloop);
        return false;
    }
    const pa_cvolume cv = scalarToVolume(volume, ictx.channels);
    pa_operation* setOp = pa_context_set_sink_volume_by_name(m_context, b.constData(), &cv, nullptr, nullptr);
    if (setOp) pa_operation_unref(setOp);
    pa_threaded_mainloop_unlock(m_mainloop);
    return true;
}

bool AudioService::getMasterMute() {
    if (!m_connected.load() || !m_context || !m_mainloop) return false;
    const QString def = getDefaultOutputDeviceId();
    if (def.isEmpty()) return false;

    struct Ctx {
        pa_threaded_mainloop* ml;
        bool muted = false;
    } ctx{ m_mainloop, false };

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = def.toUtf8();
    pa_operation* op = pa_context_get_sink_info_by_name(m_context, b.constData(), [](pa_context*, const pa_sink_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (i) c->muted = (i->mute != 0);
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return ctx.muted;
}

void AudioService::setMasterMute(bool muted) {
    if (!m_connected.load() || !m_context || !m_mainloop) return;
    const QString def = getDefaultOutputDeviceId();
    if (def.isEmpty()) return;

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = def.toUtf8();
    pa_operation* op = pa_context_set_sink_mute_by_name(m_context, b.constData(), muted ? 1 : 0, nullptr, nullptr);
    if (op) pa_operation_unref(op);
    pa_threaded_mainloop_unlock(m_mainloop);
}

bool AudioService::setDefaultOutputDevice(const QString& deviceId) {
    const auto [sinkName, portName] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sinkName.isEmpty()) return false;

    struct MoveCtx {
        pa_threaded_mainloop* ml;
        std::vector<uint32_t> indices;
    } mctx{ m_mainloop, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray target = sinkName.toUtf8();
    pa_operation* op = pa_context_set_default_sink(m_context, target.constData(), [](pa_context*, int, void* u) {
        pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
    }, m_mainloop);
    bool ok = waitForOperationLocked(op);

    // Switch port if this is a multi-port endpoint (e.g. analog-output-headphones <-> analog-output-lineout)
    if (ok && !portName.isEmpty()) {
        const QByteArray portBytes = portName.toUtf8();
        pa_operation* pop = pa_context_set_sink_port_by_name(m_context, target.constData(), portBytes.constData(), [](pa_context*, int, void* u) {
            pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
        }, m_mainloop);
        const bool portOk = waitForOperationLocked(pop);
        if (!portOk) {
            AppLog::logError(QStringLiteral("AudioService"),
                             QStringLiteral("Falha ao trocar porta do sink %1 para %2").arg(sinkName, portName));
        }
        ok = ok && portOk;
    }

    // Move existing sink-inputs to the newly selected default sink
    if (ok) {
        pa_operation* listOp = pa_context_get_sink_input_info_list(m_context, [](pa_context*, const pa_sink_input_info* i, int eol, void* u) {
            auto* c = static_cast<MoveCtx*>(u);
            if (eol != 0) {
                pa_threaded_mainloop_signal(c->ml, 0);
                return;
            }
            if (i) c->indices.push_back(i->index);
        }, &mctx);
        waitForOperationLocked(listOp);

        for (uint32_t idx : mctx.indices) {
            pa_operation* mop = pa_context_move_sink_input_by_name(m_context, idx, target.constData(), nullptr, nullptr);
            if (mop) pa_operation_unref(mop);
        }
    }
    pa_threaded_mainloop_unlock(m_mainloop);
    m_endpointsDirty.store(true);
    if (!portName.isEmpty()) {
        ensureAlsaAutoMuteDisabled();
    }
    return ok;
}

bool AudioService::setDefaultInputDevice(const QString& deviceId) {
    const auto [sourceName, portName] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sourceName.isEmpty()) return false;
    const uint32_t ownPid = static_cast<uint32_t>(getpid());

    struct MoveCtx {
        pa_threaded_mainloop* ml;
        uint32_t ownPid;
        std::vector<uint32_t> indices;
    } mctx{ m_mainloop, ownPid, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray target = sourceName.toUtf8();
    pa_operation* op = pa_context_set_default_source(m_context, target.constData(), [](pa_context*, int, void* u) {
        pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
    }, m_mainloop);
    bool ok = waitForOperationLocked(op);

    if (ok && !portName.isEmpty()) {
        const QByteArray portBytes = portName.toUtf8();
        pa_operation* pop = pa_context_set_source_port_by_name(m_context, target.constData(), portBytes.constData(), [](pa_context*, int, void* u) {
            pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
        }, m_mainloop);
        const bool portOk = waitForOperationLocked(pop);
        if (!portOk) {
            AppLog::logError(QStringLiteral("AudioService"),
                             QStringLiteral("Falha ao trocar porta do source %1 para %2").arg(sourceName, portName));
        }
        ok = ok && portOk;
    }

    if (ok) {
        pa_operation* listOp = pa_context_get_source_output_info_list(m_context, [](pa_context*, const pa_source_output_info* i, int eol, void* u) {
            auto* c = static_cast<MoveCtx*>(u);
            if (eol != 0) {
                pa_threaded_mainloop_signal(c->ml, 0);
                return;
            }
            if (!i) return;
            if (isOurOwnStream(i->proplist, c->ownPid)) return;
            // Skip monitor/spectrum streams
            const QString appName = propString(i->proplist, PA_PROP_APPLICATION_NAME);
            if (appName.contains(QStringLiteral("spectrum"), Qt::CaseInsensitive) ||
                appName.contains(QStringLiteral("cava"), Qt::CaseInsensitive)) return;
            c->indices.push_back(i->index);
        }, &mctx);
        waitForOperationLocked(listOp);

        for (uint32_t idx : mctx.indices) {
            pa_operation* mop = pa_context_move_source_output_by_name(m_context, idx, target.constData(), nullptr, nullptr);
            if (mop) pa_operation_unref(mop);
        }
    }
    pa_threaded_mainloop_unlock(m_mainloop);
    m_endpointsDirty.store(true);
    return ok;
}

void AudioService::setDesiredAppState(const QString& appId, std::optional<float> volume, std::optional<bool> muted) {
    QMutexLocker locker(&m_stateMutex);
    auto& st = m_desiredAppStates[appId];
    if (volume.has_value()) st.volume = std::clamp(*volume, 0.0f, 1.0f);
    if (muted.has_value()) st.muted = *muted;
}

void AudioService::clearDesiredAppState(const QString& appId) {
    QMutexLocker locker(&m_stateMutex);
    m_desiredAppStates.erase(appId);
}

std::vector<AppSessionInfo> AudioService::refreshAppSessions(const ProcessSnapshot* procSnap) {
    std::vector<AppSessionInfo> result;
    if (!m_connected.load() || !m_context || !m_mainloop) return result;

    ProcessSnapshot localSnap;
    const ProcessSnapshot& snap = procSnap ? *procSnap : (localSnap = OpenAppsService::captureProcessSnapshot());
    const uint32_t ownPid = static_cast<uint32_t>(getpid());

    struct RawSI {
        uint32_t index = 0;
        uint32_t sinkIndex = 0;
        uint32_t pid = 0;
        uint8_t channels = 2;
        float volume = 1.0f;
        bool muted = false;
        bool corked = false;
        QString binary;
        QString appName;
        QString mediaName;
        QString iconName;
    };

    struct Ctx {
        pa_threaded_mainloop* ml;
        uint32_t ownPid;
        std::vector<RawSI> items;
        std::map<uint32_t, QString> sinkNames;
        QString defSinkMonitor;
    } ctx{ m_mainloop, ownPid, {}, {}, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* sinkOp = pa_context_get_sink_info_list(m_context, [](pa_context*, const pa_sink_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (i && i->name) {
            c->sinkNames[i->index] = QString::fromUtf8(i->name);
        }
    }, &ctx);
    waitForOperationLocked(sinkOp);

    pa_operation* op = pa_context_get_sink_input_info_list(m_context, [](pa_context*, const pa_sink_input_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (!i) return;
        if (isOurOwnStream(i->proplist, c->ownPid)) return;

        RawSI r;
        r.index = i->index;
        r.sinkIndex = i->sink;
        r.pid = propUInt(i->proplist, PA_PROP_APPLICATION_PROCESS_ID);
        r.channels = i->channel_map.channels == 0 ? 2 : i->channel_map.channels;
        r.volume = volumeToScalar(i->volume);
        r.muted = (i->mute != 0);
        r.corked = (i->corked != 0);
        r.binary = propString(i->proplist, PA_PROP_APPLICATION_PROCESS_BINARY);
        r.appName = propString(i->proplist, PA_PROP_APPLICATION_NAME);
        r.mediaName = propString(i->proplist, PA_PROP_MEDIA_NAME);
        r.iconName = propString(i->proplist, PA_PROP_APPLICATION_ICON_NAME);
        c->items.push_back(std::move(r));
    }, &ctx);
    waitForOperationLocked(op);

    // Ensure we know default sink monitor for peak streams
    QString monitorSource;
    {
        QMutexLocker locker(&m_stateMutex);
        monitorSource = m_defaultSinkMonitor;
    }
    if (monitorSource.isEmpty() && m_peaksEnabled.load()) {
        pa_threaded_mainloop_unlock(m_mainloop);
        listOutputDevices();
        {
            QMutexLocker locker(&m_stateMutex);
            monitorSource = m_defaultSinkMonitor;
        }
        pa_threaded_mainloop_lock(m_mainloop);
    }

    CaseInsensitiveMap<AppSessionInfo> grouped;
    CaseInsensitiveMap<std::vector<CachedSinkInput>> newCache;
    std::vector<std::pair<QString, uint32_t>> activeMonitors;

    for (const auto& r : ctx.items) {
        QString exePath;
        auto [appId, displayName] = resolveStreamIdentity(r.pid, r.binary, r.appName, r.mediaName, snap, exePath);
        if (OpenAppsService::isIgnoredShellApp(appId)) continue;

        auto sinkIt = ctx.sinkNames.find(r.sinkIndex);
        const QString sinkName = (sinkIt != ctx.sinkNames.end()) ? sinkIt->second : QString();
        newCache[appId].push_back(CachedSinkInput{ r.index, r.channels, r.sinkIndex, sinkName, appId });
        if (!r.corked) {
            activeMonitors.emplace_back(appId, r.index);
        }

        auto it = grouped.find(appId);
        if (it == grouped.end()) {
            AppSessionInfo info;
            info.appId = appId;
            info.displayName = displayName;
            info.exePath = exePath;
            info.iconName = r.iconName;
            info.volume = r.volume;
            info.muted = r.muted;
            info.isActive = !r.corked;
            info.hasAudioSession = true;
            info.sessionInstanceIds.append(QString::number(r.index));
            grouped.emplace(appId, std::move(info));
        } else {
            it->second.volume = std::max(it->second.volume, r.volume);
            it->second.muted = it->second.muted && r.muted;
            it->second.isActive = it->second.isActive || !r.corked;
            if (it->second.exePath.isEmpty() && !exePath.isEmpty()) it->second.exePath = exePath;
            if (it->second.iconName.isEmpty() && !r.iconName.isEmpty()) it->second.iconName = r.iconName;
            it->second.sessionInstanceIds.append(QString::number(r.index));
        }
    }

    std::vector<QString> micSources;
    {
        QMutexLocker locker(&m_stateMutex);
        m_appSinkInputs = std::move(newCache);
        for (const auto& [src, _] : m_micChannels) {
            micSources.push_back(src);
        }
    }

    syncPeakStreamsLocked(monitorSource, activeMonitors, micSources);
    pa_threaded_mainloop_unlock(m_mainloop);

    result.reserve(grouped.size());
    for (auto& [k, v] : grouped) result.push_back(std::move(v));
    return result;
}

void AudioService::setAppVolume(const QString& appId, float volume) {
    if (!m_connected.load() || !m_context || !m_mainloop) return;
    std::vector<CachedSinkInput> targets;
    {
        QMutexLocker locker(&m_stateMutex);
        auto it = m_appSinkInputs.find(appId);
        if (it == m_appSinkInputs.end()) return;
        targets = it->second;
    }

    pa_threaded_mainloop_lock(m_mainloop);
    for (const auto& si : targets) {
        const pa_cvolume cv = scalarToVolume(volume, static_cast<uint8_t>(si.channels));
        pa_operation* op = pa_context_set_sink_input_volume(m_context, si.index, &cv, nullptr, nullptr);
        if (op) pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_mainloop);
}

void AudioService::setAppMute(const QString& appId, bool muted) {
    if (!m_connected.load() || !m_context || !m_mainloop) return;
    std::vector<CachedSinkInput> targets;
    {
        QMutexLocker locker(&m_stateMutex);
        auto it = m_appSinkInputs.find(appId);
        if (it == m_appSinkInputs.end()) return;
        targets = it->second;
    }

    pa_threaded_mainloop_lock(m_mainloop);
    for (const auto& si : targets) {
        pa_operation* op = pa_context_set_sink_input_mute(m_context, si.index, muted ? 1 : 0, nullptr, nullptr);
        if (op) pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_mainloop);
}

QString AudioService::getAppOutputSinkName(const QString& appId) {
    QMutexLocker locker(&m_stateMutex);
    auto it = m_appSinkInputs.find(appId);
    if (it == m_appSinkInputs.end() || it->second.empty()) return QString();
    return it->second.front().sinkName;
}

bool AudioService::moveAppToOutputDevice(const QString& appId, const QString& deviceId) {
    const auto [targetSink, targetPort] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || targetSink.isEmpty()) return false;

    std::vector<CachedSinkInput> targets;
    {
        QMutexLocker locker(&m_stateMutex);
        auto it = m_appSinkInputs.find(appId);
        if (it == m_appSinkInputs.end()) return false;
        targets = it->second;
    }

    const QByteArray sinkUtf8 = targetSink.toUtf8();
    bool movedAny = false;
    bool portOk = false;

    pa_threaded_mainloop_lock(m_mainloop);
    for (const auto& si : targets) {
        pa_operation* mop = pa_context_move_sink_input_by_name(
            m_context, si.index, sinkUtf8.constData(),
            [](pa_context*, int success, void* u) {
                if (success && u) {
                    pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
                } else if (u) {
                    pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
                }
            },
            m_mainloop);
        if (waitForOperationLocked(mop)) {
            movedAny = true;
        }
    }

    if (!targetPort.isEmpty()) {
        const QByteArray portUtf8 = targetPort.toUtf8();
        pa_operation* pop = pa_context_set_sink_port_by_name(
            m_context, sinkUtf8.constData(), portUtf8.constData(),
            [](pa_context*, int, void* u) {
                pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(u), 0);
            },
            m_mainloop);
        portOk = waitForOperationLocked(pop);
    }
    pa_threaded_mainloop_unlock(m_mainloop);

    if (!targetPort.isEmpty() && portOk) {
        ensureAlsaAutoMuteDisabled();
    }
    if (movedAny || portOk) {
        m_endpointsDirty.store(true);
        emit sessionsChanged();
        return true;
    }
    return false;
}

std::vector<MicrophoneInfo> AudioService::listInputDevices() {
    return refreshMicrophones();
}

std::vector<MicrophoneInfo> AudioService::refreshMicrophones() {
    std::vector<MicrophoneInfo> list;
    if (!m_connected.load() || !m_context || !m_mainloop) return list;

    const QString defSrc = getDefaultInputDeviceId();
    struct Ctx {
        pa_threaded_mainloop* ml;
        QString defName;
        QString defPort;
        std::vector<MicrophoneInfo>* out;
        CaseInsensitiveMap<uint32_t> channels;
    } ctx{ m_mainloop, defSrc, {}, &list, {} };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_source_info_list(m_context, [](pa_context*, const pa_source_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (!i) return;
        // Skip monitor sources (output loopbacks)
        if (i->monitor_of_sink != PA_INVALID_INDEX) return;

        const QString sourceName = QString::fromUtf8(i->name ? i->name : "");
        const QString sourceDesc = QString::fromUtf8(i->description ? i->description : i->name);
        const QString activePort = (i->active_port && i->active_port->name)
            ? QString::fromUtf8(i->active_port->name)
            : QString();
        const bool isDefSrc = (!c->defName.isEmpty() && sourceName == c->defName);
        if (isDefSrc) c->defPort = activePort;

        const float vol = volumeToScalar(i->volume);
        const bool muted = (i->mute != 0);
        const uint32_t ch = i->channel_map.channels == 0 ? 1 : i->channel_map.channels;
        c->channels[sourceName] = ch;

        std::vector<std::pair<QString, QString>> availPorts;
        if (i->ports && i->n_ports > 0) {
            for (uint32_t p = 0; p < i->n_ports; ++p) {
                const pa_source_port_info* pi = i->ports[p];
                if (!pi || !pi->name) continue;
                if (pi->available == PA_PORT_AVAILABLE_NO) continue;
                const QString pn = QString::fromUtf8(pi->name);
                const QString pd = pi->description ? QString::fromUtf8(pi->description) : pn;
                availPorts.emplace_back(pn, pd);
            }
        }

        if (availPorts.size() >= 2) {
            for (const auto& [pn, pd] : availPorts) {
                MicrophoneInfo m;
                m.deviceId = sourceName + QStringLiteral("::") + pn;
                m.name = simplifyInputLabel(pn, pd, sourceDesc);
                m.volume = vol;
                m.muted = muted;
                m.isDefault = isDefSrc && (activePort == pn);
                c->out->push_back(std::move(m));
            }
        } else {
            MicrophoneInfo m;
            m.deviceId = sourceName;
            const QString pn = availPorts.size() == 1 ? availPorts[0].first : activePort;
            const QString pd = availPorts.size() == 1 ? availPorts[0].second : QString();
            m.name = simplifyInputLabel(pn, pd, sourceDesc);
            m.volume = vol;
            m.muted = muted;
            m.isDefault = isDefSrc;
            c->out->push_back(std::move(m));
        }
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);

    {
        QMutexLocker locker(&m_stateMutex);
        m_defaultSourceName = defSrc;
        m_defaultSourcePort = ctx.defPort;
        m_micChannels = std::move(ctx.channels);
    }

    std::sort(list.begin(), list.end(), [](const MicrophoneInfo& a, const MicrophoneInfo& b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

void AudioService::setMicVolume(const QString& deviceId, float volume) {
    const auto [sourceName, _port] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sourceName.isEmpty()) return;
    uint32_t ch = 1;
    {
        QMutexLocker locker(&m_stateMutex);
        auto it = m_micChannels.find(sourceName);
        if (it != m_micChannels.end()) ch = it->second;
    }
    const pa_cvolume cv = scalarToVolume(volume, static_cast<uint8_t>(ch));
    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = sourceName.toUtf8();
    pa_operation* op = pa_context_set_source_volume_by_name(m_context, b.constData(), &cv, nullptr, nullptr);
    if (op) pa_operation_unref(op);
    pa_threaded_mainloop_unlock(m_mainloop);
}

void AudioService::setMicMute(const QString& deviceId, bool muted) {
    const auto [sourceName, _port] = splitEndpointId(deviceId);
    if (!m_connected.load() || !m_context || !m_mainloop || sourceName.isEmpty()) return;
    pa_threaded_mainloop_lock(m_mainloop);
    const QByteArray b = sourceName.toUtf8();
    pa_operation* op = pa_context_set_source_mute_by_name(m_context, b.constData(), muted ? 1 : 0, nullptr, nullptr);
    if (op) pa_operation_unref(op);
    pa_threaded_mainloop_unlock(m_mainloop);
}

bool AudioService::areAllMicsMuted() {
    const auto mics = refreshMicrophones();
    if (mics.empty()) return false;
    for (const auto& m : mics) {
        if (!m.muted) return false;
    }
    return true;
}

bool AudioService::toggleAllMicsMute() {
    const auto mics = refreshMicrophones();
    if (mics.empty()) return false;
    bool allMuted = true;
    for (const auto& m : mics) {
        if (!m.muted) {
            allMuted = false;
            break;
        }
    }
    const bool newState = !allMuted;
    for (const auto& m : mics) {
        setMicMute(m.deviceId, newState);
    }
    return newState;
}

float AudioService::getMasterPeak() {
    if (!m_mainloop || !m_peaksEnabled.load()) return 0.0f;
    float raw = 0.0f;
    pa_threaded_mainloop_lock(m_mainloop);
    if (m_masterPeak) {
        raw = m_masterPeak->peak.exchange(0.0f, std::memory_order_relaxed);
    }
    pa_threaded_mainloop_unlock(m_mainloop);
    m_smoothedMasterPeak = raw >= m_smoothedMasterPeak ? raw : (m_smoothedMasterPeak * 0.72f);
    if (m_smoothedMasterPeak < 0.004f) m_smoothedMasterPeak = 0.0f;
    return m_smoothedMasterPeak;
}

std::map<QString, float, CaseInsensitiveLess> AudioService::getAppPeaks() {
    std::map<QString, float, CaseInsensitiveLess> rawPeaks;
    if (m_mainloop && m_peaksEnabled.load()) {
        pa_threaded_mainloop_lock(m_mainloop);
        for (auto* mon : m_appPeakMonitors) {
            const float p = mon->peak.exchange(0.0f, std::memory_order_relaxed);
            auto it = rawPeaks.find(mon->key);
            if (it == rawPeaks.end() || p > it->second) {
                rawPeaks[mon->key] = p;
            }
        }
        pa_threaded_mainloop_unlock(m_mainloop);
    }

    std::map<QString, float, CaseInsensitiveLess> out;
    for (auto it = m_smoothedAppPeaks.begin(); it != m_smoothedAppPeaks.end();) {
        const auto rIt = rawPeaks.find(it->first);
        if (rIt == rawPeaks.end() && it->second < 0.004f) {
            it = m_smoothedAppPeaks.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& [k, raw] : rawPeaks) {
        float prev = m_smoothedAppPeaks[k];
        float next = raw >= prev ? raw : prev * 0.72f;
        if (next < 0.004f) next = 0.0f;
        m_smoothedAppPeaks[k] = next;
        out[k] = next;
    }
    for (auto& [k, prev] : m_smoothedAppPeaks) {
        if (out.find(k) == out.end()) {
            prev *= 0.72f;
            if (prev < 0.004f) prev = 0.0f;
            out[k] = prev;
        }
    }
    return out;
}

std::map<QString, float, CaseInsensitiveLess> AudioService::getMicPeaks() {
    std::map<QString, float, CaseInsensitiveLess> rawPeaks;
    if (m_mainloop && m_peaksEnabled.load()) {
        pa_threaded_mainloop_lock(m_mainloop);
        for (auto* mon : m_micPeakMonitors) {
            rawPeaks[mon->key] = mon->peak.exchange(0.0f, std::memory_order_relaxed);
        }
        pa_threaded_mainloop_unlock(m_mainloop);
    }
    std::map<QString, float, CaseInsensitiveLess> out;
    for (const auto& [k, raw] : rawPeaks) {
        float prev = m_smoothedMicPeaks[k];
        float next = raw >= prev ? raw : prev * 0.75f;
        if (next < 0.004f) next = 0.0f;
        m_smoothedMicPeaks[k] = next;
        out[k] = next;
    }
    return out;
}

std::vector<CaptureStreamInfo> AudioService::getActiveCaptureStreams() {
    std::vector<CaptureStreamInfo> list;
    if (!m_connected.load() || !m_context || !m_mainloop) return list;

    struct Ctx {
        pa_threaded_mainloop* ml;
        uint32_t ownPid;
        std::vector<CaptureStreamInfo>* out;
    } ctx{ m_mainloop, static_cast<uint32_t>(getpid()), &list };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_source_output_info_list(m_context, [](pa_context*, const pa_source_output_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (!i) return;
        if (isOurOwnStream(i->proplist, c->ownPid)) return;
        // Skip internal peak/loopback role streams
        const QString role = propString(i->proplist, PA_PROP_MEDIA_ROLE);
        if (role == QStringLiteral("test")) return;
        // Skip monitor-of-sink streams (e.g., screencast / spectrum analyzers)
        const QString appName = propString(i->proplist, PA_PROP_APPLICATION_NAME);
        if (appName.contains(QStringLiteral("cava"), Qt::CaseInsensitive) ||
            appName.contains(QStringLiteral("spectrum"), Qt::CaseInsensitive) ||
            appName.contains(QStringLiteral("easyeffects"), Qt::CaseInsensitive)) {
            return;
        }

        CaptureStreamInfo info;
        info.index = i->index;
        info.pid = propUInt(i->proplist, PA_PROP_APPLICATION_PROCESS_ID);
        info.binary = propString(i->proplist, PA_PROP_APPLICATION_PROCESS_BINARY);
        info.appName = appName;
        info.corked = (i->corked != 0);
        c->out->push_back(std::move(info));
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return list;
}

std::vector<PlaybackStreamInfo> AudioService::getActivePlaybackStreams() {
    std::vector<PlaybackStreamInfo> list;
    if (!m_connected.load() || !m_context || !m_mainloop) return list;

    struct Ctx {
        pa_threaded_mainloop* ml;
        uint32_t ownPid;
        std::vector<PlaybackStreamInfo>* out;
    } ctx{ m_mainloop, static_cast<uint32_t>(getpid()), &list };

    pa_threaded_mainloop_lock(m_mainloop);
    pa_operation* op = pa_context_get_sink_input_info_list(m_context, [](pa_context*, const pa_sink_input_info* i, int eol, void* u) {
        auto* c = static_cast<Ctx*>(u);
        if (eol != 0) {
            pa_threaded_mainloop_signal(c->ml, 0);
            return;
        }
        if (!i) return;
        if (isOurOwnStream(i->proplist, c->ownPid)) return;

        PlaybackStreamInfo info;
        info.index = i->index;
        info.pid = propUInt(i->proplist, PA_PROP_APPLICATION_PROCESS_ID);
        info.binary = propString(i->proplist, PA_PROP_APPLICATION_PROCESS_BINARY);
        info.appName = propString(i->proplist, PA_PROP_APPLICATION_NAME);
        info.mediaName = propString(i->proplist, PA_PROP_MEDIA_NAME);
        info.corked = (i->corked != 0);
        c->out->push_back(std::move(info));
    }, &ctx);
    waitForOperationLocked(op);
    pa_threaded_mainloop_unlock(m_mainloop);
    return list;
}

bool AudioService::startMicTest() {
    if (!m_connected.load() || !m_context || !m_mainloop) return false;
    if (m_micTestStream) return true;

    pa_sample_spec ss;
    ss.format = PA_SAMPLE_FLOAT32LE;
    ss.rate = 16000;
    ss.channels = 1;

    pa_threaded_mainloop_lock(m_mainloop);
    pa_proplist* pl = pa_proplist_new();
    pa_proplist_sets(pl, PA_PROP_APPLICATION_NAME, "Mixers Mic Test");
    pa_proplist_sets(pl, PA_PROP_MEDIA_ROLE, "test");
    m_micTestStream = pa_stream_new_with_proplist(m_context, "Mixers Mic Test", &ss, nullptr, pl);
    pa_proplist_free(pl);

    bool ok = false;
    if (m_micTestStream) {
        pa_stream_set_read_callback(m_micTestStream, [](pa_stream* s, size_t, void*) {
            const void* data = nullptr;
            size_t nbytes = 0;
            while (pa_stream_peek(s, &data, &nbytes) == 0 && nbytes > 0) {
                pa_stream_drop(s);
            }
        }, nullptr);
        ok = (pa_stream_connect_record(m_micTestStream, nullptr, nullptr, PA_STREAM_ADJUST_LATENCY) == 0);
        if (!ok) {
            pa_stream_set_read_callback(m_micTestStream, nullptr, nullptr);
            pa_stream_set_state_callback(m_micTestStream, nullptr, nullptr);
            pa_stream_unref(m_micTestStream);
            m_micTestStream = nullptr;
        }
    }
    pa_threaded_mainloop_unlock(m_mainloop);
    return ok;
}

void AudioService::stopMicTest() {
    if (!m_mainloop) return;
    pa_threaded_mainloop_lock(m_mainloop);
    if (m_micTestStream) {
        pa_stream_set_read_callback(m_micTestStream, nullptr, nullptr);
        pa_stream_set_state_callback(m_micTestStream, nullptr, nullptr);
        if (pa_stream_get_state(m_micTestStream) == PA_STREAM_READY) {
            pa_stream_disconnect(m_micTestStream);
        }
        pa_stream_unref(m_micTestStream);
        m_micTestStream = nullptr;
    }
    pa_threaded_mainloop_unlock(m_mainloop);
}

std::pair<QString, QColor> AudioService::classifyMicQuality(float peak, bool muted) {
    if (muted) return { QStringLiteral("Mutado"), QColor(148, 163, 184) };
    if (peak < 0.02f) return { QStringLiteral("Silêncio"), QColor(255, 255, 255) };
    if (peak < 0.14f) return { QStringLiteral("Baixo"), QColor(251, 191, 36) };
    if (peak <= 0.78f) return { QStringLiteral("Ideal"), QColor(52, 211, 153) };
    return { QStringLiteral("Alto!"), QColor(248, 113, 113) };
}

} // namespace Mixers
