#pragma once

#include <QColor>
#include <QString>
#include <utility>

namespace Mixers {

struct InstallStatus {
    bool isInstalled = false;
    bool hasDesktopShortcut = false;
    QString installDir;
    QString installedExePath;
};

struct InstallResult {
    bool ok = false;
    QString message;
    bool shouldRelaunch = false;
    QString installedExe;
};

class InstallationService {
public:
    static QString installedBinPath();
    static QString desktopEntryPath();
    static QString desktopShortcutPath();
    static QString iconFilePath();
    static QString autostartFilePath();

    static InstallStatus getInstallStatus();
    static InstallResult installFromCurrentExecutable(bool createDesktopShortcut = true);
    static std::pair<bool, QString> createShortcuts(bool appMenu, bool desktop, const QString& exePathOverride = {});
    static std::pair<bool, QString> uninstallClean(bool removeUserData = false);

    static bool isAutostartEnabled();
    static bool setAutostart(bool enabled);

    static QString buildDesktopEntryContent(const QString& execPath, bool minimized = false);
    static bool writeIconAsset(const QColor& accent);
};

} // namespace Mixers
