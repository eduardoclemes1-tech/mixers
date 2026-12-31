#include "services/InstallationService.h"
#include "AppLog.h"
#include "controls/Icons.h"
#include "services/ThemeService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace Mixers {

QString InstallationService::installedBinPath() {
    return QDir::homePath() + QStringLiteral("/.local/bin/mixers");
}

QString InstallationService::desktopEntryPath() {
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (dataDir.isEmpty()) dataDir = QDir::homePath() + QStringLiteral("/.local/share/applications");
    return dataDir + QStringLiteral("/mixers.desktop");
}

QString InstallationService::desktopShortcutPath() {
    QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (desk.isEmpty()) desk = QDir::homePath() + QStringLiteral("/Desktop");
    return desk + QStringLiteral("/mixers.desktop");
}

QString InstallationService::iconFilePath() {
    return QDir::homePath() + QStringLiteral("/.local/share/icons/hicolor/256x256/apps/mixers.png");
}

QString InstallationService::autostartFilePath() {
    QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfg.isEmpty()) cfg = QDir::homePath() + QStringLiteral("/.config");
    return cfg + QStringLiteral("/autostart/mixers.desktop");
}

QString InstallationService::buildDesktopEntryContent(const QString& execPath, bool minimized) {
    const QString args = minimized ? QStringLiteral(" --minimized") : QString();
    return QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Mixers\n"
        "Comment=Gerenciador de volume por aplicativo para Linux\n"
        "Exec=\"%1\"%2\n"
        "Icon=mixers\n"
        "Terminal=false\n"
        "Categories=AudioVideo;Audio;Mixer;\n"
        "StartupNotify=false\n")
        .arg(execPath, args);
}

bool InstallationService::writeIconAsset(const QColor& accent) {
    const QString path = iconFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    const QPixmap pm = Icons::renderMixersIcon(false, false, accent, 256);
    return pm.save(path, "PNG");
}

InstallStatus InstallationService::getInstallStatus() {
    InstallStatus st;
    st.installDir = QFileInfo(installedBinPath()).absolutePath();
    st.installedExePath = installedBinPath();
    st.isInstalled = QFileInfo::exists(st.installedExePath) && QFileInfo::exists(desktopEntryPath());
    st.hasDesktopShortcut = QFileInfo::exists(desktopShortcutPath());
    return st;
}

InstallResult InstallationService::installFromCurrentExecutable(bool createDesktopShortcut) {
    const QString curExe = QCoreApplication::applicationFilePath();
    const QString dstExe = installedBinPath();
    if (curExe.isEmpty() || !QFileInfo::exists(curExe)) {
        return { false, QStringLiteral("Executável atual não encontrado."), false, {} };
    }

    QDir().mkpath(QFileInfo(dstExe).absolutePath());
    const bool sameFile = (QFileInfo(curExe).canonicalFilePath() == QFileInfo(dstExe).canonicalFilePath());
    if (!sameFile) {
        if (QFileInfo::exists(dstExe)) QFile::remove(dstExe);
        if (!QFile::copy(curExe, dstExe)) {
            return { false, QStringLiteral("Falha ao copiar binário para ~/.local/bin/mixers."), false, {} };
        }
        QFile::setPermissions(dstExe, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                      QFileDevice::ReadGroup | QFileDevice::ExeGroup |
                                      QFileDevice::ReadOther | QFileDevice::ExeOther);
    }

    writeIconAsset(ThemeService::getSystemAccentColor());
    auto [ok, msg] = createShortcuts(true, createDesktopShortcut, dstExe);
    if (!ok) return { false, msg, false, dstExe };

    return { true, QStringLiteral("Mixers instalado em ~/.local/bin/mixers."), !sameFile, dstExe };
}

std::pair<bool, QString> InstallationService::createShortcuts(bool appMenu, bool desktop, const QString& exePathOverride) {
    const QString exe = !exePathOverride.isEmpty() ? exePathOverride : QCoreApplication::applicationFilePath();
    if (exe.isEmpty()) return { false, QStringLiteral("Caminho do executável inválido.") };

    writeIconAsset(ThemeService::getSystemAccentColor());
    const QString content = buildDesktopEntryContent(exe, false);

    if (appMenu) {
        const QString path = desktopEntryPath();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            return { false, QStringLiteral("Falha ao criar entrada no menu de aplicativos.") };
        }
        f.write(content.toUtf8());
        f.close();
    }

    if (desktop) {
        const QString path = desktopShortcutPath();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            return { false, QStringLiteral("Falha ao criar atalho na Área de Trabalho.") };
        }
        f.write(content.toUtf8());
        f.close();
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                    QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }

    return { true, QStringLiteral("Atalhos criados com sucesso!") };
}

std::pair<bool, QString> InstallationService::uninstallClean(bool removeUserData) {
    QFile::remove(desktopEntryPath());
    QFile::remove(desktopShortcutPath());
    QFile::remove(autostartFilePath());
    QFile::remove(iconFilePath());
    QFile::remove(installedBinPath());

    if (removeUserData) {
        QDir(AppLog::configDir()).removeRecursively();
    }
    return { true, QStringLiteral("Mixers desinstalado com sucesso.") };
}

bool InstallationService::isAutostartEnabled() {
    return QFileInfo::exists(autostartFilePath());
}

bool InstallationService::setAutostart(bool enabled) {
    const QString path = autostartFilePath();
    if (!enabled) {
        if (QFileInfo::exists(path)) return QFile::remove(path);
        return true;
    }

    const QString exe = QFileInfo::exists(installedBinPath())
        ? installedBinPath()
        : QCoreApplication::applicationFilePath();
    if (exe.isEmpty()) return false;

    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
    f.write(buildDesktopEntryContent(exe, true).toUtf8());
    f.close();
    return true;
}

} // namespace Mixers
