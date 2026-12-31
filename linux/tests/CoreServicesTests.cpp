#include "controls/OsdWindow.h"
#include "services/AudioService.h"
#include "services/AutoAudioSwitchService.h"
#include "services/HotkeyService.h"
#include "services/IconService.h"
#include "services/InstallationService.h"
#include "services/OpenAppsService.h"
#include "services/SettingsService.h"
#include "services/ThemeService.h"
#include "services/UpdateService.h"
#include "services/ZefirBridgeService.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Mixers;

class CoreServicesTests : public QObject {
    Q_OBJECT

private slots:
    void settingsService_loadPreservesCaseInsensitiveAndClampsAlpha() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        const QByteArray json = R"({
            "Alpha": 0.1,
            "ShowOsdNotifications": true,
            "SavedAppVolumes": { "Spotify": 1.5, "Discord": 0.6 },
            "SavedAppMutes": { "Chrome": true },
            "PinnedApps": ["Spotify"],
            "HiddenApps": ["MsEdge"]
        })";
        QFile f(temp.filePath(QStringLiteral("settings.json")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(json);
        f.close();

        SettingsService svc(temp.path());
        QCOMPARE(qRound(svc.settings().alpha * 100.0), 65);
        QVERIFY(svc.settings().savedAppVolumes.find(QStringLiteral("SPOTIFY")) != svc.settings().savedAppVolumes.end());
        QCOMPARE(svc.settings().savedAppVolumes.at(QStringLiteral("SPOTIFY")), 1.0f);
        QVERIFY(svc.settings().savedAppMutes.find(QStringLiteral("chrome")) != svc.settings().savedAppMutes.end());
        QVERIFY(svc.settings().savedAppMutes.at(QStringLiteral("chrome")));
        QVERIFY(svc.settings().containsPinned(QStringLiteral("spotify")));
        QVERIFY(svc.settings().containsHidden(QStringLiteral("msedge")));
    }

    void settingsService_validatesAutoAudioFieldsAndRoundTrips() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        const QByteArray json = R"({
            "AutoAudioResponseMode": "INVALID",
            "AutoAudioCallGraceSeconds": 99,
            "AutoAudioRememberProfileVolume": true,
            "GameProfileMasterVolume": 1.4,
            "DesktopProfileMasterVolume": -0.5,
            "WatchedVoiceCallProcesses": ["Discord", "Zoom", " "]
        })";
        QFile f(temp.filePath(QStringLiteral("settings.json")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(json);
        f.close();

        SettingsService svc(temp.path());
        QCOMPARE(svc.settings().autoAudioResponseMode, QStringLiteral("fast"));
        QCOMPARE(svc.settings().autoAudioCallGraceSeconds, 1);
        QVERIFY(svc.settings().autoAudioRememberProfileVolume);
        QCOMPARE(svc.settings().gameProfileMasterVolume, 1.0f);
        QCOMPARE(svc.settings().desktopProfileMasterVolume, -1.0f);
        QCOMPARE(static_cast<int>(svc.settings().watchedVoiceCallProcesses.size()), 2);
        QVERIFY(svc.settings().watchedVoiceCallProcesses.find(QStringLiteral("discord")) != svc.settings().watchedVoiceCallProcesses.end());
        QVERIFY(svc.settings().watchedVoiceCallProcesses.find(QStringLiteral("ZOOM")) != svc.settings().watchedVoiceCallProcesses.end());

        svc.settings().autoAudioResponseMode = QStringLiteral("eco");
        svc.settings().autoAudioCallGraceSeconds = 5;
        svc.saveSettings();

        SettingsService reloaded(temp.path());
        QCOMPARE(reloaded.settings().autoAudioResponseMode, QStringLiteral("eco"));
        QCOMPARE(reloaded.settings().autoAudioCallGraceSeconds, 5);
    }

    void themeService_buildPaletteAdaptsContrastAndGlassAlpha() {
        const auto glass = ThemeService::buildPalette(QColor(0, 120, 212), true);
        const auto opaque = ThemeService::buildPalette(QColor(0, 120, 212), false);

        QCOMPARE(glass.accentOnFill, QColor(255, 255, 255));
        QVERIFY(opaque.headerBand.alpha() > glass.headerBand.alpha());
        QVERIFY(opaque.cardBg.alpha() > glass.cardBg.alpha());

        const auto bright = ThemeService::buildPalette(QColor(250, 220, 60), true);
        QVERIFY(bright.accentOnFill.red() < 40 && bright.accentOnFill.green() < 40);
    }

    void hotkeyService_tryParseHotkeyValidAndInvalid() {
        Qt::KeyboardModifiers mods;
        int key = 0;
        QString norm;

        QVERIFY(HotkeyService::tryParseHotkey(QStringLiteral("Ctrl+Alt+M"), mods, key, norm));
        QCOMPARE(norm, QStringLiteral("Ctrl+Alt+M"));
        QVERIFY(mods & Qt::ControlModifier);
        QVERIFY(mods & Qt::AltModifier);

        QVERIFY(HotkeyService::tryParseHotkey(QStringLiteral("shift+f2"), mods, key, norm));
        QCOMPARE(norm, QStringLiteral("Shift+F2"));

        QVERIFY(HotkeyService::tryParseHotkey(QStringLiteral("VK_0xB3"), mods, key, norm));
        QCOMPARE(norm, QStringLiteral("VK_0xB3"));

        QVERIFY(!HotkeyService::tryParseHotkey(QStringLiteral("Ctrl+Alt"), mods, key, norm));
        QVERIFY(!HotkeyService::tryParseHotkey(QStringLiteral(""), mods, key, norm));
    }

    void openAppsService_normalizeAppIdentityAndHelpers() {
        auto [id1, name1] = OpenAppsService::normalizeAppIdentity(QStringLiteral("WhatsApp.Root.exe"));
        QCOMPARE(id1, QStringLiteral("whatsapp"));
        QCOMPARE(name1, QStringLiteral("WhatsApp"));

        auto [id2, name2] = OpenAppsService::normalizeAppIdentity(QStringLiteral("vesktop"));
        QCOMPARE(id2, QStringLiteral("vesktop"));
        QCOMPARE(name2, QStringLiteral("Vesktop"));

        auto [id3, name3] = OpenAppsService::normalizeAppIdentity(QStringLiteral("ts5client_linux_amd64"));
        QCOMPARE(id3, QStringLiteral("ts5client_linux_amd64"));
        QCOMPARE(name3, QStringLiteral("TeamSpeak 5"));

        auto [id4, name4] = OpenAppsService::normalizeAppIdentity(QStringLiteral("Spotify.exe"));
        QCOMPARE(id4, QStringLiteral("spotify"));
        QCOMPARE(name4, QStringLiteral("Spotify"));

        QVERIFY(OpenAppsService::isHostedAudioHelper(QStringLiteral("msedgewebview2")));
        QVERIFY(OpenAppsService::isHostedAudioHelper(QStringLiteral("steamwebhelper")));
        QVERIFY(OpenAppsService::isHostedAudioHelper(QStringLiteral("wine64-preloader")));
        QVERIFY(!OpenAppsService::isHostedAudioHelper(QStringLiteral("spotify")));
    }

    void openAppsService_extractWindowsExeFromCmdline() {
        const QByteArray wineCmd = QByteArray("wine64-preloader\0C:\\Games\\EldenRing\\eldenring.exe\0-fullscreen\0", 60);
        QCOMPARE(OpenAppsService::extractWindowsExeFromCmdline(wineCmd), QStringLiteral("eldenring"));

        const QByteArray sysCmd = QByteArray("wineboot.exe\0--init\0", 20);
        QVERIFY(OpenAppsService::extractWindowsExeFromCmdline(sysCmd).isEmpty());
    }

    void openAppsService_resolveHostProcessWalksParent() {
        ProcessSnapshot snap;
        snap[100] = ProcessSnapEntry{ 100, 1, QStringLiteral("steam"), QStringLiteral("/usr/bin/steam"), {} };
        snap[200] = ProcessSnapEntry{ 200, 100, QStringLiteral("steamwebhelper"), QStringLiteral("/usr/lib/steam/steamwebhelper"), {} };

        auto [pid, name, path] = OpenAppsService::resolveHostProcess(200, QStringLiteral("steamwebhelper"), {}, snap);
        QCOMPARE(pid, 100u);
        QCOMPARE(name, QStringLiteral("steam"));
    }

    void audioService_classifyMicQualityBands() {
        QCOMPARE(AudioService::classifyMicQuality(0.5f, true).first, QStringLiteral("Mutado"));
        QCOMPARE(AudioService::classifyMicQuality(0.005f, false).first, QStringLiteral("Silêncio"));
        QCOMPARE(AudioService::classifyMicQuality(0.08f, false).first, QStringLiteral("Baixo"));
        QCOMPARE(AudioService::classifyMicQuality(0.45f, false).first, QStringLiteral("Ideal"));
        QCOMPARE(AudioService::classifyMicQuality(0.95f, false).first, QStringLiteral("Alto!"));
    }

    void autoAudioSwitchService_helpersAndAliases() {
        QCOMPARE(AutoAudioSwitchService::normalizeProcessName(QStringLiteral("\"C:\\Games\\cs2.exe\"")), QStringLiteral("cs2"));
        QCOMPARE(AutoAudioSwitchService::normalizeProcessName(QStringLiteral("/usr/bin/r5apex_dx12")), QStringLiteral("r5apex_dx12"));
        QVERIFY(AutoAudioSwitchService::normalizeProcessName(QStringLiteral("   ")).isEmpty());

        QCOMPARE(AutoAudioSwitchService::getResponseIntervalMs(QStringLiteral("fast")), 500);
        QCOMPARE(AutoAudioSwitchService::getResponseIntervalMs(QStringLiteral("balanced")), 1500);
        QCOMPARE(AutoAudioSwitchService::getResponseIntervalMs(QStringLiteral("eco")), 2500);
        QCOMPARE(AutoAudioSwitchService::getResponseIntervalMs(QStringLiteral("unknown")), 500);

        QCOMPARE(AutoAudioSwitchService::getFriendlyVoiceAppName(QStringLiteral("DiscordSystemHelper")), QStringLiteral("Discord"));
        QCOMPARE(AutoAudioSwitchService::getFriendlyVoiceAppName(QStringLiteral("ts3client_linux_amd64")), QStringLiteral("TeamSpeak 3"));
        QCOMPARE(AutoAudioSwitchService::getFriendlyVoiceAppName(QStringLiteral("WhatsApp.Root.exe")), QStringLiteral("WhatsApp"));
        QCOMPARE(AutoAudioSwitchService::getFriendlyGameName(QStringLiteral("FiveM_b3095_GTAProcess")), QStringLiteral("FiveM"));

        CaseInsensitiveSet running = { QStringLiteral("r5apex_dx12"), QStringLiteral("FiveM_b2944_GTAProcess") };
        QVERIFY(AutoAudioSwitchService::isProcessOrAliasRunning(QStringLiteral("r5apex"), running));
        QVERIFY(AutoAudioSwitchService::isProcessOrAliasRunning(QStringLiteral("FiveM_GTAProcess"), running));
        QVERIFY(!AutoAudioSwitchService::isProcessOrAliasRunning(QStringLiteral("cs2"), running));

        QVERIFY(AutoAudioSwitchService::isLikelyBluetoothHandsFree(QStringLiteral("AirPods Hands-Free AG Audio")));
        QVERIFY(AutoAudioSwitchService::isLikelyBluetoothHandsFree(QStringLiteral("bluez_input.12_34.headset-head-unit")));
        QVERIFY(!AutoAudioSwitchService::isLikelyBluetoothHandsFree(QStringLiteral("HyperX Cloud II")));

        std::vector<AudioEndpointOption> active = {
            AudioEndpointOption{ QStringLiteral("sink_a"), QStringLiteral("Headset"), true, false, false }
        };
        const auto combo = AutoAudioSwitchService::buildComboList(active, QStringLiteral("sink_old"), QStringLiteral("Old Speakers"), false, true);
        QCOMPARE(static_cast<int>(combo.size()), 3);
        QCOMPARE(combo[0].displayLabel(), QStringLiteral("Não alterar"));
        QCOMPARE(combo[1].displayLabel(), QStringLiteral("✓ Headset"));
        QCOMPARE(combo[2].displayLabel(), QStringLiteral("Old Speakers (desconectado)"));
    }

    void installationService_buildDesktopEntryContent() {
        const QString entry = InstallationService::buildDesktopEntryContent(QStringLiteral("/home/user/.local/bin/mixers"), false);
        QVERIFY(entry.contains(QStringLiteral("Name=Mixers")));
        QVERIFY(entry.contains(QStringLiteral("Exec=\"/home/user/.local/bin/mixers\"\n")));
        QVERIFY(entry.contains(QStringLiteral("Icon=mixers")));
        QVERIFY(entry.contains(QStringLiteral("Categories=AudioVideo;Audio;Mixer;")));

        const QString autoEntry = InstallationService::buildDesktopEntryContent(QStringLiteral("/home/user/.local/bin/mixers"), true);
        QVERIFY(autoEntry.contains(QStringLiteral("--minimized")));
    }

    void updateService_isNewerComparesSemver() {
        QVERIFY(UpdateService::isNewer(QStringLiteral("v3.3.0"), QStringLiteral("3.2.1")));
        QVERIFY(UpdateService::isNewer(QStringLiteral("3.2.2"), QStringLiteral("3.2.1")));
        QVERIFY(!UpdateService::isNewer(QStringLiteral("3.2.1"), QStringLiteral("3.2.1")));
        QVERIFY(!UpdateService::isNewer(QStringLiteral("3.1.9"), QStringLiteral("3.2.1")));
    }

    void zefirBridgeService_startAndStopSafe() {
        ZefirBridgeService bridge;
        bridge.start();
        bridge.stop();
        QVERIFY(true);
    }

    void audioService_splitEndpointIdHandlesBareAndComposite() {
        auto [s1, p1] = AudioService::splitEndpointId(QStringLiteral("alsa_output.pci-0000_09_00.4.analog-stereo"));
        QCOMPARE(s1, QStringLiteral("alsa_output.pci-0000_09_00.4.analog-stereo"));
        QVERIFY(p1.isEmpty());

        auto [s2, p2] = AudioService::splitEndpointId(QStringLiteral("alsa_output.pci-0000_09_00.4.analog-stereo::analog-output-headphones"));
        QCOMPARE(s2, QStringLiteral("alsa_output.pci-0000_09_00.4.analog-stereo"));
        QCOMPARE(p2, QStringLiteral("analog-output-headphones"));
    }

    void autoAudioSwitchService_deviceHeuristics() {
        QVERIFY(AutoAudioSwitchService::isLikelyHeadsetOutput(
            QStringLiteral("alsa_output.pci::analog-output-headphones"),
            QStringLiteral("Fones de ouvido (Áudio interno)")));
        QVERIFY(AutoAudioSwitchService::isLikelySpeakerOutput(
            QStringLiteral("alsa_output.pci::analog-output-lineout"),
            QStringLiteral("Alto-falantes / Saída de linha (Áudio interno)")));
        QVERIFY(!AutoAudioSwitchService::isLikelyHeadsetOutput(
            QStringLiteral("alsa_output.pci::analog-output-lineout"),
            QStringLiteral("Alto-falantes / Saída de linha (Áudio interno)")));
        QVERIFY(AutoAudioSwitchService::isLikelyWebcamMic(
            QStringLiteral("alsa_input.usb-046d_Logi_Webcam_C920e"),
            QStringLiteral("Logi Webcam C920e Estéreo analógico")));
        QVERIFY(!AutoAudioSwitchService::isLikelyWebcamMic(
            QStringLiteral("alsa_input.pci-0000_09_00.4.analog-stereo"),
            QStringLiteral("Microfone frontal (Áudio interno)")));
    }

    void openAppsService_findRunningSteamOrProtonGameFiltersHelpers() {
        ProcessSnapshot snap;
        snap[10] = ProcessSnapEntry{ 10, 1, QStringLiteral("steamwebhelper"), QStringLiteral("/home/u/.steam/steamwebhelper"), {}, false };
        snap[11] = ProcessSnapEntry{ 11, 1, QStringLiteral("wineboot"), QStringLiteral("/usr/bin/wine"), QStringLiteral("wineboot"), false };
        snap[12] = ProcessSnapEntry{ 12, 1, QStringLiteral("UnityCrashHandler64"), QStringLiteral("/home/u/.local/share/Steam/steamapps/common/SomeGame/UnityCrashHandler64.exe"), QStringLiteral("UnityCrashHandler64"), false };
        QVERIFY(OpenAppsService::findRunningSteamOrProtonGame(snap).isEmpty());

        snap[20] = ProcessSnapEntry{ 20, 1, QStringLiteral("Hades2"), QStringLiteral("/home/u/.local/share/Steam/steamapps/common/Hades II/Ship/Hades2.exe"), QStringLiteral("Hades2"), true };
        QCOMPARE(OpenAppsService::findRunningSteamOrProtonGame(snap), QStringLiteral("Hades2"));

        CaseInsensitiveSet emptyRunning;
        CaseInsensitiveSet emptyWatched;
        QCOMPARE(AutoAudioSwitchService::findRunningWatchedGame(emptyRunning, emptyWatched, {}, &snap), QStringLiteral("Hades2"));
    }

    void settingsService_pinPanelPersists() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        SettingsService svc(temp.path());
        QVERIFY(svc.settings().pinPanel);
        QVERIFY(svc.settings().showInTaskbar);
        svc.settings().pinPanel = false;
        svc.saveSettings();

        SettingsService reloaded(temp.path());
        QVERIFY(!reloaded.settings().pinPanel);
    }

    void osdWindow_glyphToDesktopIconNameMapsExpectedIcons() {
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::Headset), QStringLiteral("audio-headphones"));
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::Speaker), QStringLiteral("audio-speakers"));
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::SpeakerMuted), QStringLiteral("audio-volume-muted"));
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::Mic), QStringLiteral("microphone-sensitivity-high"));
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::MicMuted), QStringLiteral("microphone-sensitivity-muted"));
        QCOMPARE(OsdWindow::glyphToDesktopIconName(GlyphId::Warning), QStringLiteral("dialog-warning"));
    }

    void themeService_parseNoctaliaAccentFileHandlesHexFormatsAndComments() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        QColor out;
        QVERIFY(!ThemeService::parseNoctaliaAccentFile(temp.filePath(QStringLiteral("missing.toml")), out));

        const QString file8 = temp.filePath(QStringLiteral("noctalia8.toml"));
        {
            QFile f(file8);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[other]\naccent_primary = \"#ff0000\"\n\n[colors]\nbackground = \"#1d2026FF\"\naccent_primary = \"#adc6ffFF\" # primary accent\n");
        }
        QVERIFY(ThemeService::parseNoctaliaAccentFile(file8, out));
        QCOMPARE(out, QColor(0xad, 0xc6, 0xff));
        const auto pal = ThemeService::buildPalette(out, true);
        QVERIFY(pal.accentOnFill.red() < 40 && pal.accentOnFill.green() < 40 && pal.accentOnFill.blue() < 40);

        const QString file6 = temp.filePath(QStringLiteral("noctalia6.toml"));
        {
            QFile f(file6);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[colors]\naccent_primary = '#38bdf8'\n");
        }
        QVERIFY(ThemeService::parseNoctaliaAccentFile(file6, out));
        QCOMPARE(out, QColor(0x38, 0xbd, 0xf8));

        const QString fileBad = temp.filePath(QStringLiteral("noctalia_bad.toml"));
        {
            QFile f(fileBad);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[colors]\naccent_primary = \"not-a-color\"\n");
        }
        QVERIFY(!ThemeService::parseNoctaliaAccentFile(fileBad, out));
    }

    void audioService_simplifyLabelsProducesCleanPortugueseNames() {
        QCOMPARE(AudioService::simplifyOutputLabel(
                     QStringLiteral("analog-output-lineout"),
                     QStringLiteral("Saída de linha"),
                     QStringLiteral("Áudio interno Estéreo analógico")),
                 QStringLiteral("Alto-falante"));
        QCOMPARE(AudioService::simplifyOutputLabel(
                     QStringLiteral("analog-output-headphones"),
                     QStringLiteral("Fones de ouvido"),
                     QStringLiteral("Áudio interno Estéreo analógico")),
                 QStringLiteral("Fones de ouvido"));
        QCOMPARE(AudioService::simplifyOutputLabel(
                     QStringLiteral("hdmi-output-0"),
                     QStringLiteral("HDMI / DisplayPort"),
                     QStringLiteral("TU116 High Definition Audio Controller Estéreo digital (HDMI)")),
                 QStringLiteral("Monitor (HDMI)"));
        QCOMPARE(AudioService::simplifyInputLabel(
                     QStringLiteral("analog-input-front-mic"),
                     QStringLiteral("Microfone frontal"),
                     QStringLiteral("Áudio interno Estéreo analógico")),
                 QStringLiteral("Microfone frontal"));
        QCOMPARE(AudioService::simplifyInputLabel(
                     QStringLiteral(""),
                     QStringLiteral(""),
                     QStringLiteral("Logi Webcam C920e Estéreo analógico")),
                 QStringLiteral("Webcam C920e"));
    }

    void openAppsService_stripsDeletedSuffixAndMapsAntigravityAndZapZap() {
        auto [id1, name1] = OpenAppsService::normalizeAppIdentity(QStringLiteral("antigravity-app (deleted)"));
        QCOMPARE(id1, QStringLiteral("antigravity"));
        QCOMPARE(name1, QStringLiteral("Antigravity"));

        auto [id2, name2] = OpenAppsService::normalizeAppIdentity(QStringLiteral("zapzap"));
        QCOMPARE(id2, QStringLiteral("zapzap"));
        QCOMPARE(name2, QStringLiteral("ZapZap"));
    }

    void iconService_resolvesInstalledAppIcons() {
        IconService::clearCache();
        if (QFileInfo::exists(QStringLiteral("/usr/share/icons/hicolor/512x512/apps/antigravity.png"))) {
            const QPixmap pm = IconService::getAppIcon(
                QStringLiteral("antigravity"), QString(), QStringLiteral("antigravity-app"), 24);
            QVERIFY(!pm.isNull());
        }
        if (QFileInfo::exists(QStringLiteral("/usr/share/icons/hicolor/256x256/apps/discord.png"))) {
            const QPixmap pm = IconService::getAppIcon(
                QStringLiteral("discord"), QString(), QString(), 24);
            QVERIFY(!pm.isNull());
        }
        if (QFileInfo::exists(QStringLiteral("/usr/share/icons/hicolor/256x256/apps/firefox.png"))) {
            const QPixmap pm = IconService::getAppIcon(
                QStringLiteral("firefox"), QString(), QString(), 24);
            QVERIFY(!pm.isNull());
        }
        if (QFileInfo::exists(QStringLiteral("/var/lib/flatpak/exports/share/applications/com.rtosta.zapzap.desktop"))) {
            const QPixmap pm = IconService::getAppIcon(
                QStringLiteral("zapzap"), QString(), QStringLiteral("com.rtosta.zapzap"), 24);
            QVERIFY(!pm.isNull());
        }
    }

    void openAppsService_extractsFlatpakCommandFromExec() {
        QCOMPARE(OpenAppsService::extractExecBinary(
                     QStringLiteral("/usr/bin/flatpak run --branch=stable --arch=x86_64 --command=zapzap --file-forwarding com.rtosta.zapzap @@u %u @@")),
                 QStringLiteral("zapzap"));
        QCOMPARE(OpenAppsService::extractExecBinary(
                     QStringLiteral("flatpak run com.spotify.Client %U")),
                 QStringLiteral("client"));
        QCOMPARE(OpenAppsService::extractExecBinary(
                     QStringLiteral("env FOO=bar \"/usr/bin/discord\" --start-minimized")),
                 QStringLiteral("discord"));
    }

    void hotkeyService_updateUmbrielKeybindReplacesOnlyMatchingFlag() {
        const QString sample = QStringLiteral(
            "[general]\n"
            "autostart = [\"mixers --minimized\"]\n\n"
            "[keybinds]\n"
            "\"Ctrl+Alt+M\" = { action = \"spawn /home/u/.local/bin/mixers --toggle\", repeat = false }\n"
            "\"Ctrl+Shift+M\" = { action = \"spawn /home/u/.local/bin/mixers --toggle-mic\", repeat = false }\n"
            "\"Mod+B\" = { action = \"spawn firefox\", repeat = false }\n\n"
            "[appearance]\n"
            "blur = true\n");

        const QString updated = HotkeyService::updateUmbrielKeybind(
            sample, QStringLiteral("--toggle"), QStringLiteral("Win+F12"), QStringLiteral("/home/u/.local/bin/mixers"));
        QVERIFY(updated.contains(QStringLiteral("\"Mod+F12\" = { action = \"spawn /home/u/.local/bin/mixers --toggle\", repeat = false }")));
        QVERIFY(!updated.contains(QStringLiteral("\"Ctrl+Alt+M\"")));
        QVERIFY(updated.contains(QStringLiteral("\"Ctrl+Shift+M\" = { action = \"spawn /home/u/.local/bin/mixers --toggle-mic\", repeat = false }")));
        QVERIFY(updated.contains(QStringLiteral("autostart = [\"mixers --minimized\"]")));

        const QString cleared = HotkeyService::updateUmbrielKeybind(
            updated, QStringLiteral("--toggle"), QString(), QStringLiteral("/home/u/.local/bin/mixers"));
        QVERIFY(!cleared.contains(QStringLiteral("mixers --toggle\"")));
        QVERIFY(cleared.contains(QStringLiteral("mixers --toggle-mic")));
    }
};

QTEST_MAIN(CoreServicesTests)
#include "tests_CoreServicesTests.moc"
