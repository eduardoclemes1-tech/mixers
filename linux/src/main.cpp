#include "AppLog.h"
#include "services/AudioService.h"
#include "services/InstallationService.h"
#include "services/OpenAppsService.h"
#include "services/ThemeService.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QTextStream>
#include <QThread>

namespace {

constexpr const char* kIpcServerName = "mixers_single_instance_v1";

void printHelp() {
    QTextStream out(stdout);
    out << "Mixers " << Mixers::AppVersion << " (Linux — PipeWire / PulseAudio)\n"
        << "Uso: mixers [opções]\n"
        << "  --minimized       Inicia minimizado na bandeja do sistema\n"
        << "  --toggle          Abre/oculta o painel (via IPC na instância ativa)\n"
        << "  --toggle-mic      Muta/desmuta todos os microfones\n"
        << "  --cycle-output    Alterna saída Fone <-> Caixa (ou próxima saída)\n"
        << "  --probe           Executa diagnóstico de áudio PipeWire/PulseAudio e sai\n"
        << "  --install-assets  Gera ícone e arquivo .desktop para ~/.local/bin/mixers\n"
        << "  --uninstall       Desinstala o Mixers (adicione --quiet para modo silencioso)\n"
        << "  --version         Exibe a versão\n"
        << "  --help            Exibe esta ajuda\n";
}

int runProbe() {
    QTextStream out(stdout);
    Mixers::AudioService audio;
    if (!audio.connectToServer(2000)) {
        out << "ERROR: Could not connect to PulseAudio / PipeWire server.\n";
        return 1;
    }
    out << "CONNECTED: " << audio.serverInfoSummary() << "\n";
    const auto sinks = audio.listOutputDevices();
    out << "SINKS (" << sinks.size() << "):\n";
    for (const auto& s : sinks) {
        out << "  - " << (s.isDefault ? "[DEFAULT] " : "") << s.name << " (" << s.deviceId << ")\n";
    }
    const auto mics = audio.refreshMicrophones();
    out << "MICROPHONES (" << mics.size() << "):\n";
    for (const auto& m : mics) {
        out << "  - " << (m.isDefault ? "[DEFAULT] " : "") << m.name << " vol=" << qRound(m.volume * 100) << "%"
            << (m.muted ? " [MUTED]" : "") << " (" << m.deviceId << ")\n";
    }
    const auto snap = Mixers::OpenAppsService::captureProcessSnapshot();
    const auto sessions = audio.refreshAppSessions(&snap);
    out << "APP SESSIONS (" << sessions.size() << "):\n";
    for (const auto& a : sessions) {
        out << "  - " << a.displayName << " [" << a.appId << "] vol=" << qRound(a.volume * 100) << "%"
            << (a.muted ? " [MUTED]" : "") << (a.isActive ? " [ACTIVE]" : " [IDLE]") << "\n";
    }
    const auto captures = audio.getActiveCaptureStreams();
    out << "CAPTURE STREAMS (" << captures.size() << "):\n";
    for (const auto& c : captures) {
        out << "  - app=" << c.appName << " bin=" << c.binary << " pid=" << c.pid
            << (c.corked ? " [CORKED]" : " [ACTIVE]") << "\n";
    }
    const auto accent = Mixers::ThemeService::getSystemAccentColor();
    out << "SYSTEM ACCENT: " << accent.name() << "\n";
    return 0;
}

bool sendIpcCommand(const QByteArray& cmd) {
    QLocalSocket sock;
    sock.connectToServer(QLatin1String(kIpcServerName));
    if (!sock.waitForConnected(250)) return false;
    sock.write(cmd);
    sock.flush();
    sock.waitForBytesWritten(250);
    sock.disconnectFromServer();
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i) rawArgs.append(QString::fromLocal8Bit(argv[i]));

    if (rawArgs.contains(QStringLiteral("--help")) || rawArgs.contains(QStringLiteral("-h"))) {
        printHelp();
        return 0;
    }
    if (rawArgs.contains(QStringLiteral("--version")) || rawArgs.contains(QStringLiteral("-v"))) {
        QTextStream(stdout) << "Mixers " << Mixers::AppVersion << " (Linux)\n";
        return 0;
    }
    if (rawArgs.contains(QStringLiteral("--probe"))) {
        QCoreApplication coreApp(argc, argv);
        coreApp.setApplicationName(QStringLiteral("Mixers"));
        return runProbe();
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Mixers"));
    app.setDesktopFileName(QStringLiteral("mixers"));
    app.setApplicationVersion(QLatin1String(Mixers::AppVersion));
    app.setQuitOnLastWindowClosed(false);

    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--install-assets"))) {
        const auto [ok, msg] = Mixers::InstallationService::createShortcuts(true, false, Mixers::InstallationService::installedBinPath());
        QTextStream(stdout) << msg << "\n";
        return ok ? 0 : 1;
    }
    if (args.contains(QStringLiteral("--uninstall"))) {
        const bool quiet = args.contains(QStringLiteral("--quiet")) || args.contains(QStringLiteral("-s"));
        if (quiet) {
            Mixers::InstallationService::uninstallClean(false);
            return 0;
        }
        const auto confirm = QMessageBox::question(
            nullptr,
            QStringLiteral("Desinstalar Mixers"),
            QStringLiteral("Deseja desinstalar o Mixers do Linux?\n\nIsso removerá o programa, atalhos do menu/área de trabalho e inicialização automática."));
        if (confirm != QMessageBox::Yes) return 0;

        const auto remData = QMessageBox::question(
            nullptr,
            QStringLiteral("Desinstalar Mixers — Dados"),
            QStringLiteral("Deseja apagar também seus volumes salvos, atalhos e logs?"));
        const auto [ok, msg] = Mixers::InstallationService::uninstallClean(remData == QMessageBox::Yes);
        QMessageBox::information(nullptr, QStringLiteral("Mixers"), msg);
        return ok ? 0 : 1;
    }

    // Check IPC command flags for already-running instance
    QByteArray ipcCmd = "SHOW";
    if (args.contains(QStringLiteral("--toggle"))) ipcCmd = "TOGGLE";
    else if (args.contains(QStringLiteral("--toggle-mic"))) ipcCmd = "TOGGLE_MIC";
    else if (args.contains(QStringLiteral("--cycle-output"))) ipcCmd = "CYCLE_OUTPUT";

    const bool isHandoff = args.contains(QStringLiteral("--install-handoff"));
    if (!isHandoff) {
        if (sendIpcCommand(ipcCmd)) {
            return 0;
        }
    }

    // Single instance local server
    QLocalServer server;
    const int attempts = isHandoff ? 25 : 1;
    bool listening = false;
    for (int i = 0; i < attempts; ++i) {
        if (server.listen(QLatin1String(kIpcServerName))) {
            listening = true;
            break;
        }
        // Clean up stale socket file if no live process answers
        if (!sendIpcCommand("PING")) {
            QLocalServer::removeServer(QLatin1String(kIpcServerName));
            if (server.listen(QLatin1String(kIpcServerName))) {
                listening = true;
                break;
            }
        }
        if (i + 1 < attempts) QThread::msleep(150);
    }
    if (!listening) {
        sendIpcCommand(ipcCmd);
        return 0;
    }

    const bool startMinimized = args.contains(QStringLiteral("--minimized"));
    Mixers::MainWindow window(startMinimized);

    QObject::connect(&server, &QLocalServer::newConnection, &window, [&server, &window]() {
        while (auto* sock = server.nextPendingConnection()) {
            QObject::connect(sock, &QLocalSocket::readyRead, &window, [sock, &window]() {
                const QByteArray data = sock->readAll().trimmed();
                if (data == "SHOW") window.showFlyout();
                else if (data == "TOGGLE") window.toggleFlyout();
                else if (data == "TOGGLE_MIC") window.toggleGlobalMicMute();
                else if (data == "CYCLE_OUTPUT") window.cycleOutputDevice();
                sock->disconnectFromServer();
            });
            QObject::connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
        }
    });

    if (!startMinimized) {
        window.showFlyout();
    }

    return app.exec();
}
