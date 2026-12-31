#include "services/HotkeyService.h"
#include "AppLog.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeySequence>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantMap>
#include <cstdio>

#include <X11/Xlib.h>
#include <X11/keysym.h>

namespace Mixers {

namespace {

int parseSingleKeyName(const QString& raw, QString& outLabel) {
    const QString low = raw.toLower();
    if (raw.startsWith(QStringLiteral("VK_0x"), Qt::CaseInsensitive)) {
        bool ok = false;
        const uint vk = raw.mid(5).toUInt(&ok, 16);
        if (ok && vk > 0) {
            outLabel = QStringLiteral("VK_0x%1").arg(QString::number(vk, 16).rightJustified(2, QLatin1Char('0')).toUpper());
            return static_cast<int>(vk);
        }
        return 0;
    }

    if (raw.size() == 1 && raw[0].isLetterOrNumber()) {
        const QChar up = raw[0].toUpper();
        outLabel = QString(up);
        return up.unicode();
    }

    // Function keys F1..F24
    static const QRegularExpression fRe(QStringLiteral("^f([1-9]|1[0-9]|2[0-4])$"), QRegularExpression::CaseInsensitiveOption);
    const auto m = fRe.match(raw);
    if (m.hasMatch()) {
        const int num = m.captured(1).toInt();
        outLabel = QStringLiteral("F%1").arg(num);
        return Qt::Key_F1 + (num - 1);
    }

    static const QHash<QString, std::pair<int, QString>> specials = {
        { QStringLiteral("space"), { Qt::Key_Space, QStringLiteral("Space") } },
        { QStringLiteral("tab"), { Qt::Key_Tab, QStringLiteral("Tab") } },
        { QStringLiteral("enter"), { Qt::Key_Return, QStringLiteral("Enter") } },
        { QStringLiteral("return"), { Qt::Key_Return, QStringLiteral("Return") } },
        { QStringLiteral("backspace"), { Qt::Key_Backspace, QStringLiteral("Backspace") } },
        { QStringLiteral("delete"), { Qt::Key_Delete, QStringLiteral("Delete") } },
        { QStringLiteral("insert"), { Qt::Key_Insert, QStringLiteral("Insert") } },
        { QStringLiteral("home"), { Qt::Key_Home, QStringLiteral("Home") } },
        { QStringLiteral("end"), { Qt::Key_End, QStringLiteral("End") } },
        { QStringLiteral("pageup"), { Qt::Key_PageUp, QStringLiteral("PageUp") } },
        { QStringLiteral("pagedown"), { Qt::Key_PageDown, QStringLiteral("PageDown") } },
        { QStringLiteral("pause"), { Qt::Key_Pause, QStringLiteral("Pause") } },
        { QStringLiteral("scrolllock"), { Qt::Key_ScrollLock, QStringLiteral("ScrollLock") } },
        { QStringLiteral("up"), { Qt::Key_Up, QStringLiteral("Up") } },
        { QStringLiteral("down"), { Qt::Key_Down, QStringLiteral("Down") } },
        { QStringLiteral("left"), { Qt::Key_Left, QStringLiteral("Left") } },
        { QStringLiteral("right"), { Qt::Key_Right, QStringLiteral("Right") } },
        { QStringLiteral("numpad0"), { Qt::Key_0, QStringLiteral("NumPad0") } },
        { QStringLiteral("mediaplaypause"), { Qt::Key_MediaTogglePlayPause, QStringLiteral("MediaPlayPause") } },
        { QStringLiteral("medianexttrack"), { Qt::Key_MediaNext, QStringLiteral("MediaNextTrack") } },
        { QStringLiteral("mediaprevioustrack"), { Qt::Key_MediaPrevious, QStringLiteral("MediaPreviousTrack") } },
        { QStringLiteral("volumemute"), { Qt::Key_VolumeMute, QStringLiteral("VolumeMute") } }
    };
    if (specials.contains(low)) {
        const auto& p = specials.value(low);
        outLabel = p.second;
        return p.first;
    }

    const QKeySequence ks = QKeySequence::fromString(raw, QKeySequence::PortableText);
    if (!ks.isEmpty()) {
        const int key = ks[0].key();
        if (key != 0) {
            outLabel = raw;
            return key;
        }
    }
    return 0;
}

unsigned long qtKeyToKeysym(int qtKey) {
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return XK_a + (qtKey - Qt::Key_A);
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        return XK_0 + (qtKey - Qt::Key_0);
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) {
        return XK_F1 + (qtKey - Qt::Key_F1);
    }
    switch (qtKey) {
    case Qt::Key_Space: return XK_space;
    case Qt::Key_Tab: return XK_Tab;
    case Qt::Key_Return: return XK_Return;
    case Qt::Key_Backspace: return XK_BackSpace;
    case Qt::Key_Delete: return XK_Delete;
    case Qt::Key_Insert: return XK_Insert;
    case Qt::Key_Home: return XK_Home;
    case Qt::Key_End: return XK_End;
    case Qt::Key_PageUp: return XK_Page_Up;
    case Qt::Key_PageDown: return XK_Page_Down;
    case Qt::Key_Pause: return XK_Pause;
    case Qt::Key_ScrollLock: return XK_Scroll_Lock;
    case Qt::Key_Up: return XK_Up;
    case Qt::Key_Down: return XK_Down;
    case Qt::Key_Left: return XK_Left;
    case Qt::Key_Right: return XK_Right;
    default: return 0;
    }
}

unsigned int qtModsToX11(Qt::KeyboardModifiers mods) {
    unsigned int m = 0;
    if (mods & Qt::ControlModifier) m |= ControlMask;
    if (mods & Qt::AltModifier) m |= Mod1Mask;
    if (mods & Qt::ShiftModifier) m |= ShiftMask;
    if (mods & Qt::MetaModifier) m |= Mod4Mask;
    return m;
}

} // namespace

HotkeyService::HotkeyService(QObject* parent) : QObject(parent) {}

HotkeyService::~HotkeyService() {
    unregisterAll();
    teardownX11();
    if (m_filterInstalled && QCoreApplication::instance()) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }
}

void HotkeyService::attach() {
    const QString platform = QGuiApplication::platformName().toLower();
    m_isWayland = platform.contains(QStringLiteral("wayland"));

    if (!m_isWayland) {
        trySetupX11();
    } else {
        trySetupWaylandPortal();
    }
}

void HotkeyService::trySetupX11() {
    if (m_xDisplay) return;
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) return;
    m_xDisplay = dpy;
    if (!m_filterInstalled && QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        m_filterInstalled = true;
    }
}

void HotkeyService::trySetupWaylandPortal() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    // Listen for GlobalShortcuts Portal Activated signal when compositor supports it
    bus.connect(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
        QStringLiteral("Activated"),
        this,
        SLOT(onPortalActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
}

void HotkeyService::onPortalActivated(const QDBusObjectPath&, const QString& shortcutId, qulonglong, const QVariantMap&) {
    int id = 0;
    if (shortcutId == QStringLiteral("open_mixer")) id = OpenHotkeyId;
    else if (shortcutId == QStringLiteral("toggle_mic_mute")) id = MicMuteHotkeyId;
    else if (shortcutId == QStringLiteral("cycle_output")) id = CycleOutputHotkeyId;

    if (id != 0 && m_callbacks.contains(id)) {
        m_callbacks.value(id)();
    }
}

void HotkeyService::teardownX11() {
    if (!m_xDisplay) return;
    auto* dpy = static_cast<Display*>(m_xDisplay);
    for (const auto& b : m_x11Bindings) {
        const Window root = DefaultRootWindow(dpy);
        XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods, root);
        XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | Mod2Mask, root);
        XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | LockMask, root);
        XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | Mod2Mask | LockMask, root);
    }
    m_x11Bindings.clear();
    XCloseDisplay(dpy);
    m_xDisplay = nullptr;
}

bool HotkeyService::grabX11Key(int id, Qt::KeyboardModifiers mods, int qtKey) {
    if (!m_xDisplay) return false;
    auto* dpy = static_cast<Display*>(m_xDisplay);
    const unsigned long ks = qtKeyToKeysym(qtKey);
    if (ks == 0) return false;
    const KeyCode kc = XKeysymToKeycode(dpy, ks);
    if (kc == 0) return false;

    const unsigned int xmods = qtModsToX11(mods);
    const Window root = DefaultRootWindow(dpy);

    // Grab with NumLock/CapsLock combinations so shortcuts work regardless of lock state
    XGrabKey(dpy, kc, xmods, root, True, GrabModeAsync, GrabModeAsync);
    XGrabKey(dpy, kc, xmods | Mod2Mask, root, True, GrabModeAsync, GrabModeAsync);
    XGrabKey(dpy, kc, xmods | LockMask, root, True, GrabModeAsync, GrabModeAsync);
    XGrabKey(dpy, kc, xmods | Mod2Mask | LockMask, root, True, GrabModeAsync, GrabModeAsync);
    XSync(dpy, False);

    m_x11Bindings.insert(id, X11Binding{ id, ks, kc, xmods });
    return true;
}

void HotkeyService::ungrabX11Key(int id) {
    if (!m_xDisplay || !m_x11Bindings.contains(id)) return;
    auto* dpy = static_cast<Display*>(m_xDisplay);
    const auto b = m_x11Bindings.take(id);
    const Window root = DefaultRootWindow(dpy);
    XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods, root);
    XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | Mod2Mask, root);
    XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | LockMask, root);
    XUngrabKey(dpy, static_cast<int>(b.keycode), b.mods | Mod2Mask | LockMask, root);
    XFlush(dpy);
}

bool HotkeyService::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* /*result*/) {
    if (!m_xDisplay || eventType != "xcb_generic_event_t" || !message) return false;

    // Minimal XCB key press check without adding xcb header dependency
    struct GenericEv {
        uint8_t response_type;
        uint8_t detail; // keycode
        uint16_t sequence;
        uint32_t time;
        uint32_t root;
        uint32_t event;
        uint32_t child;
        int16_t root_x, root_y, event_x, event_y;
        uint16_t state;
    };
    const auto* ev = static_cast<const GenericEv*>(message);
    if ((ev->response_type & ~0x80) != 2) return false; // XCB_KEY_PRESS == 2

    const unsigned int cleanState = ev->state & (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);
    for (const auto& b : m_x11Bindings) {
        if (b.keycode == ev->detail && b.mods == cleanState) {
            if (m_callbacks.contains(b.id)) {
                m_callbacks.value(b.id)();
                return true;
            }
        }
    }
    return false;
}

QString HotkeyService::getHotkeyLabel(int id) const {
    return m_registeredLabels.value(id);
}

QString HotkeyService::toUmbrielChord(const QString& normalized) {
    QStringList parts = normalized.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    for (QString& p : parts) {
        p = p.trimmed();
        if (p.compare(QStringLiteral("Win"), Qt::CaseInsensitive) == 0 ||
            p.compare(QStringLiteral("Super"), Qt::CaseInsensitive) == 0 ||
            p.compare(QStringLiteral("Meta"), Qt::CaseInsensitive) == 0) {
            p = QStringLiteral("Mod");
        } else if (p.compare(QStringLiteral("Space"), Qt::CaseInsensitive) == 0) {
            p = QStringLiteral("space");
        }
    }
    return parts.join(QLatin1Char('+'));
}

QString HotkeyService::updateUmbrielKeybind(const QString& content, const QString& cliFlag, const QString& hotkeyLabel, const QString& exePath) {
    QStringList lines = content.split(QLatin1Char('\n'));
    const QRegularExpression matchRe(
        QStringLiteral(R"(mixers\s+%1(?:\s|\"|$))").arg(QRegularExpression::escape(cliFlag)));

    int keybindsHeaderIdx = -1;
    int keybindsEndIdx = lines.size();
    int removedIdx = -1;
    bool inKeybinds = false;

    QStringList outLines;
    outLines.reserve(lines.size() + 1);

    for (int i = 0; i < lines.size(); ++i) {
        const QString& line = lines[i];
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            if (inKeybinds) {
                keybindsEndIdx = outLines.size();
                inKeybinds = false;
            }
            if (trimmed.compare(QStringLiteral("[keybinds]"), Qt::CaseInsensitive) == 0) {
                inKeybinds = true;
                keybindsHeaderIdx = outLines.size();
            }
            outLines.append(line);
            continue;
        }
        if (inKeybinds && matchRe.match(line).hasMatch()) {
            if (removedIdx < 0) removedIdx = outLines.size();
            continue;
        }
        outLines.append(line);
    }

    if (inKeybinds) {
        keybindsEndIdx = outLines.size();
    }

    const QString cleanHotkey = hotkeyLabel.trimmed();
    if (!cleanHotkey.isEmpty() && keybindsHeaderIdx >= 0) {
        const QString chord = toUmbrielChord(cleanHotkey);
        const QString newLine = QStringLiteral("\"%1\" = { action = \"spawn %2 %3\", repeat = false }")
                                    .arg(chord, exePath, cliFlag);
        const int insertAt = (removedIdx >= 0 && removedIdx <= keybindsEndIdx)
            ? removedIdx
            : qMin(keybindsHeaderIdx + 1, outLines.size());
        outLines.insert(insertAt, newLine);
    }

    return outLines.join(QLatin1Char('\n'));
}

bool HotkeyService::syncUmbrielKeybind(int id, const QString& normalizedLabel, QString& outError) const {
    const QString cfgPath = QDir::homePath() + QStringLiteral("/.config/umbriel/config.toml");
    if (!QFileInfo::exists(cfgPath)) return true;
    const QString umbrielBin = QStandardPaths::findExecutable(QStringLiteral("umbriel"));
    if (umbrielBin.isEmpty()) return true;

    const QString cliFlag = id == OpenHotkeyId ? QStringLiteral("--toggle")
                          : id == MicMuteHotkeyId ? QStringLiteral("--toggle-mic")
                          : QStringLiteral("--cycle-output");
    QString exePath = QDir::homePath() + QStringLiteral("/.local/bin/mixers");
    if (!QFileInfo::exists(exePath)) {
        exePath = QCoreApplication::applicationFilePath();
    }

    QFile file(cfgPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        outError = QStringLiteral("Não foi possível ler config.toml do Umbriel.");
        return false;
    }
    const QString original = QString::fromUtf8(file.readAll());
    file.close();

    const QString updated = updateUmbrielKeybind(original, cliFlag, normalizedLabel, exePath);
    if (updated == original) {
        return true;
    }

    const QString tmpPath = QDir::homePath() + QStringLiteral("/.config/umbriel/.config.toml.mixers.tmp");
    QFile tmpFile(tmpPath);
    if (!tmpFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        outError = QStringLiteral("Não foi possível gravar configuração temporária do Umbriel.");
        return false;
    }
    tmpFile.write(updated.toUtf8());
    tmpFile.close();

    QProcess validate;
    validate.start(umbrielBin, { QStringLiteral("config"), QStringLiteral("validate"), QStringLiteral("-c"), tmpPath });
    if (!validate.waitForFinished(3000) || validate.exitCode() != 0) {
        const QString errOut = QString::fromUtf8(validate.readAllStandardError() + validate.readAllStandardOutput()).trimmed();
        QFile::remove(tmpPath);
        outError = errOut.isEmpty()
            ? QStringLiteral("Atalho inválido ou em conflito no Umbriel.")
            : QStringLiteral("Umbriel recusou o atalho: %1").arg(errOut.left(140));
        AppLog::logError(QStringLiteral("HotkeyService"), outError);
        return false;
    }

    if (std::rename(tmpPath.toLocal8Bit().constData(), cfgPath.toLocal8Bit().constData()) != 0) {
        QFile::remove(tmpPath);
        outError = QStringLiteral("Falha ao atualizar config.toml do Umbriel.");
        return false;
    }

    QProcess replace;
    replace.start(umbrielBin, { QStringLiteral("config-replace"), cfgPath });
    replace.waitForFinished(3000);
    AppLog::logInfo(QStringLiteral("HotkeyService"),
                    QStringLiteral("Atalho Umbriel sincronizado (%1 -> %2)").arg(cliFlag, normalizedLabel.isEmpty() ? QStringLiteral("desativado") : normalizedLabel));
    return true;
}

std::pair<bool, QString> HotkeyService::registerHotkey(int id, const QString& hotkeyStr, std::function<void()> callback) {
    unregisterHotkey(id, false);
    m_callbacks.insert(id, std::move(callback));

    const QString clean = hotkeyStr.trimmed();
    if (clean.isEmpty()) {
        if (m_isWayland) {
            QString err;
            syncUmbrielKeybind(id, QString(), err);
        }
        return { true, QStringLiteral("Atalho desativado.") };
    }

    Qt::KeyboardModifiers mods = Qt::NoModifier;
    int qtKey = 0;
    QString normalized;
    if (!tryParseHotkey(clean, mods, qtKey, normalized)) {
        return { false, QStringLiteral("Atalho inválido.") };
    }

    if (m_isWayland) {
        QString err;
        if (!syncUmbrielKeybind(id, normalized, err)) {
            return { false, err };
        }
        m_registeredLabels.insert(id, normalized);
        const bool hasUmbriel = QFileInfo::exists(QDir::homePath() + QStringLiteral("/.config/umbriel/config.toml"));
        if (hasUmbriel) {
            return { true, QStringLiteral("Atalho ativo no Umbriel: %1").arg(normalized) };
        }
        QString cliHint = id == OpenHotkeyId ? QStringLiteral("--toggle")
                        : id == MicMuteHotkeyId ? QStringLiteral("--toggle-mic")
                        : QStringLiteral("--cycle-output");
        return { true, QStringLiteral("Salvo: %1 (no Wayland, use 'mixers %2' no compositor)").arg(normalized, cliHint) };
    }

    if (!m_xDisplay) {
        m_registeredLabels.insert(id, normalized);
        return { true, QStringLiteral("Atalho salvo: %1").arg(normalized) };
    }

    if (!grabX11Key(id, mods, qtKey)) {
        return { false, QStringLiteral("Tecla não suportada ou já em uso.") };
    }

    m_registeredLabels.insert(id, normalized);
    return { true, QStringLiteral("Atalho ativo: %1").arg(normalized) };
}

void HotkeyService::unregisterHotkey(int id, bool syncCompositor) {
    ungrabX11Key(id);
    m_registeredLabels.remove(id);
    if (syncCompositor && m_isWayland) {
        QString err;
        syncUmbrielKeybind(id, QString(), err);
    }
}

void HotkeyService::unregisterAll() {
    for (int id : m_x11Bindings.keys()) {
        ungrabX11Key(id);
    }
    m_registeredLabels.clear();
}

bool HotkeyService::tryParseHotkey(const QString& input, Qt::KeyboardModifiers& outMods, int& outKey, QString& outNormalized) {
    outMods = Qt::NoModifier;
    outKey = 0;
    outNormalized.clear();

    const QStringList parts = input.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return false;

    QStringList modLabels;
    QString keyLabel;

    for (const QString& rawPart : parts) {
        const QString raw = rawPart.trimmed();
        if (raw.isEmpty()) continue;
        const QString low = raw.toLower();

        if (low == QStringLiteral("ctrl") || low == QStringLiteral("control")) {
            outMods |= Qt::ControlModifier;
            if (!modLabels.contains(QStringLiteral("Ctrl"))) modLabels.append(QStringLiteral("Ctrl"));
        } else if (low == QStringLiteral("alt")) {
            outMods |= Qt::AltModifier;
            if (!modLabels.contains(QStringLiteral("Alt"))) modLabels.append(QStringLiteral("Alt"));
        } else if (low == QStringLiteral("shift")) {
            outMods |= Qt::ShiftModifier;
            if (!modLabels.contains(QStringLiteral("Shift"))) modLabels.append(QStringLiteral("Shift"));
        } else if (low == QStringLiteral("win") || low == QStringLiteral("super") || low == QStringLiteral("meta")) {
            outMods |= Qt::MetaModifier;
            if (!modLabels.contains(QStringLiteral("Win"))) modLabels.append(QStringLiteral("Win"));
        } else {
            const int parsed = parseSingleKeyName(raw, keyLabel);
            if (parsed == 0) return false;
            outKey = parsed;
        }
    }

    if (outKey == 0) return false;
    modLabels.append(keyLabel);
    outNormalized = modLabels.join(QLatin1Char('+'));
    return true;
}

} // namespace Mixers
