using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;
using Microsoft.Win32;

namespace Mixers.Services;

public sealed class InstallStatus
{
    public bool IsInstalled { get; init; }
    public bool IsInnoSetup { get; init; }
    public bool IsRunningFromInstallDir { get; init; }
    public string InstallDir { get; init; } = "";
    public string InstalledExePath { get; init; } = "";
    public string? InnoUninstallerPath { get; init; }
    public bool HasStartMenuShortcut { get; init; }
    public bool HasDesktopShortcut { get; init; }
}

/// <summary>
/// Gerencia instalação per-user no Windows (%LOCALAPPDATA%\Programs\Mixers), atalhos nativos (.lnk via COM IShellLinkW),
/// registro oficial no Painel de Controle / Aplicativos Instalados (HKCU\...\Uninstall) e desinstalação 100% limpa.
/// Compatível tanto com o instalador oficial Mixers-Setup.exe (Inno Setup) quanto com o Mixers.exe portátil.
/// </summary>
public static class InstallationService
{
    internal const string UninstallRootPath = @"Software\Microsoft\Windows\CurrentVersion\Uninstall";
    internal const string NativeUninstallKeyName = "MixersAudioApp";
    internal const string InnoUninstallKeyName = "MixersAudioApp_is1";
    private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string AppRegName = "MixersAudioApp";

    public static string DefaultInstallDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Mixers");

    public static string DefaultInstalledExePath => Path.Combine(DefaultInstallDir, "Mixers.exe");

    public static string StartMenuShortcutPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Mixers.lnk");

    public static string DesktopShortcutPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Mixers.lnk");

    public static string UserDataDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Mixers");

    public static string GetCurrentExecutablePath() =>
        Process.GetCurrentProcess().MainModule?.FileName ?? Environment.ProcessPath ?? "";

    public static bool IsPathInsideDir(string filePath, string dirPath)
    {
        if (string.IsNullOrWhiteSpace(filePath) || string.IsNullOrWhiteSpace(dirPath))
            return false;
        try
        {
            string fullFile = Path.GetFullPath(filePath);
            string fullDir = Path.GetFullPath(dirPath).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
                             + Path.DirectorySeparatorChar;
            return fullFile.StartsWith(fullDir, StringComparison.OrdinalIgnoreCase);
        }
        catch
        {
            return false;
        }
    }

    public static InstallStatus GetInstallStatus()
    {
        string installDir = DefaultInstallDir;
        string installedExe = DefaultInstalledExePath;
        bool isInno = false;
        bool hasReg = false;
        string? innoUnins = null;

        try
        {
            using var innoKey = Registry.CurrentUser.OpenSubKey($@"{UninstallRootPath}\{InnoUninstallKeyName}", false);
            if (innoKey != null)
            {
                isInno = true;
                hasReg = true;
                string? loc = innoKey.GetValue("InstallLocation") as string;
                if (!string.IsNullOrWhiteSpace(loc))
                {
                    installDir = loc.TrimEnd('\\', '/');
                    installedExe = Path.Combine(installDir, "Mixers.exe");
                }
                string? rawUnins = innoKey.GetValue("UninstallString") as string;
                if (!string.IsNullOrWhiteSpace(rawUnins))
                {
                    string cleaned = rawUnins.Trim().Trim('"');
                    if (File.Exists(cleaned)) innoUnins = cleaned;
                }
                if (string.IsNullOrEmpty(innoUnins))
                {
                    string candidate = Path.Combine(installDir, "unins000.exe");
                    if (File.Exists(candidate)) innoUnins = candidate;
                }
            }
            else
            {
                using var nativeKey = Registry.CurrentUser.OpenSubKey($@"{UninstallRootPath}\{NativeUninstallKeyName}", false);
                if (nativeKey != null)
                {
                    hasReg = true;
                    string? loc = nativeKey.GetValue("InstallLocation") as string;
                    if (!string.IsNullOrWhiteSpace(loc))
                    {
                        installDir = loc.TrimEnd('\\', '/');
                        installedExe = Path.Combine(installDir, "Mixers.exe");
                    }
                }
            }
        }
        catch
        {
        }

        string currentExe = GetCurrentExecutablePath();
        bool runningInstalled = IsPathInsideDir(currentExe, installDir);

        return new InstallStatus
        {
            IsInstalled = hasReg && File.Exists(installedExe),
            IsInnoSetup = isInno,
            IsRunningFromInstallDir = runningInstalled,
            InstallDir = installDir,
            InstalledExePath = installedExe,
            InnoUninstallerPath = innoUnins,
            HasStartMenuShortcut = File.Exists(StartMenuShortcutPath),
            HasDesktopShortcut = File.Exists(DesktopShortcutPath)
        };
    }

    internal static Dictionary<string, object> BuildUninstallEntryValues(
        string installedExePath,
        string version,
        long exeSizeBytes,
        DateTime installDateLocal)
    {
        string installDir = Path.GetDirectoryName(installedExePath) ?? DefaultInstallDir;
        int estimatedKb = (int)Math.Max(1024, (exeSizeBytes + 1023) / 1024);

        return new Dictionary<string, object>
        {
            ["DisplayName"] = "Mixers",
            ["DisplayVersion"] = version,
            ["Publisher"] = "Eduardo Clemes",
            ["DisplayIcon"] = $"{installedExePath},0",
            ["InstallLocation"] = installDir,
            ["InstallDate"] = installDateLocal.ToString("yyyyMMdd"),
            ["EstimatedSize"] = estimatedKb,
            ["URLInfoAbout"] = "https://github.com/eduardoclemes1-tech/mixers",
            ["HelpLink"] = "https://github.com/eduardoclemes1-tech/mixers/releases",
            ["NoModify"] = 1,
            ["NoRepair"] = 1,
            ["UninstallString"] = $"\"{installedExePath}\" --uninstall",
            ["QuietUninstallString"] = $"\"{installedExePath}\" --uninstall --quiet"
        };
    }

    public static void SyncInstalledVersionIfPresent()
    {
        try
        {
            string currentExe = GetCurrentExecutablePath();
            long sizeBytes = File.Exists(currentExe) ? new FileInfo(currentExe).Length : 0;
            int estimatedKb = sizeBytes > 0 ? (int)Math.Max(1024, (sizeBytes + 1023) / 1024) : 0;

            foreach (string keyName in new[] { InnoUninstallKeyName, NativeUninstallKeyName })
            {
                using var key = Registry.CurrentUser.OpenSubKey($@"{UninstallRootPath}\{keyName}", writable: true);
                if (key == null) continue;
                key.SetValue("DisplayVersion", App.AppVersion, RegistryValueKind.String);
                if (estimatedKb > 0)
                {
                    key.SetValue("EstimatedSize", estimatedKb, RegistryValueKind.DWord);
                }
            }
        }
        catch
        {
        }
    }

    public static (bool Ok, string Message, bool ShouldRelaunchInstalled, string InstalledExePath) InstallFromCurrentExecutable(
        bool createDesktopShortcut)
    {
        try
        {
            string currentExe = GetCurrentExecutablePath();
            if (string.IsNullOrWhiteSpace(currentExe) || !File.Exists(currentExe))
                return (false, "Não foi possível localizar o executável atual do Mixers.", false, "");

            string targetDir = DefaultInstallDir;
            string targetExe = DefaultInstalledExePath;
            Directory.CreateDirectory(targetDir);

            bool sameFile = string.Equals(
                Path.GetFullPath(currentExe),
                Path.GetFullPath(targetExe),
                StringComparison.OrdinalIgnoreCase);

            if (!sameFile)
            {
                File.Copy(currentExe, targetExe, overwrite: true);
            }

            CreateShortcuts(startMenu: true, desktop: createDesktopShortcut, exePathOverride: targetExe);

            using var existingInno = Registry.CurrentUser.OpenSubKey($@"{UninstallRootPath}\{InnoUninstallKeyName}", false);
            if (existingInno != null)
            {
                SyncInstalledVersionIfPresent();
            }
            else
            {
                long sizeBytes = new FileInfo(targetExe).Length;
                var values = BuildUninstallEntryValues(targetExe, App.AppVersion, sizeBytes, DateTime.Now);
                using var key = Registry.CurrentUser.CreateSubKey($@"{UninstallRootPath}\{NativeUninstallKeyName}");
                if (key != null)
                {
                    foreach (var kv in values)
                    {
                        if (kv.Value is int intVal)
                            key.SetValue(kv.Key, intVal, RegistryValueKind.DWord);
                        else
                            key.SetValue(kv.Key, kv.Value.ToString() ?? "", RegistryValueKind.String);
                    }
                }
            }

            if (WindowsThemeService.IsAutostartEnabled())
            {
                using var runKey = Registry.CurrentUser.OpenSubKey(RunKeyPath, writable: true);
                runKey?.SetValue(AppRegName, $"\"{targetExe}\" --minimized");
            }

            return (true, "Mixers instalado no Menu Iniciar e Painel de Controle!", !sameFile, targetExe);
        }
        catch (Exception ex)
        {
            App.LogError("InstallationService.InstallFromCurrentExecutable", ex);
            return (false, $"Falha ao instalar no Windows: {ex.Message}", false, "");
        }
    }

    public static (bool Ok, string Message) CreateShortcuts(bool startMenu, bool desktop, string? exePathOverride = null)
    {
        try
        {
            string exePath = !string.IsNullOrWhiteSpace(exePathOverride)
                ? exePathOverride
                : (File.Exists(DefaultInstalledExePath) ? DefaultInstalledExePath : GetCurrentExecutablePath());

            if (string.IsNullOrWhiteSpace(exePath) || !File.Exists(exePath))
                return (false, "Executável do Mixers não encontrado.");

            if (startMenu)
            {
                CreateShortcut(
                    StartMenuShortcutPath,
                    exePath,
                    "Mixers — Gerenciador de Volume por Aplicativo para Windows");
            }

            if (desktop)
            {
                CreateShortcut(
                    DesktopShortcutPath,
                    exePath,
                    "Mixers — Gerenciador de Volume por Aplicativo para Windows");
            }

            return (true, desktop && startMenu
                ? "Atalhos criados no Menu Iniciar e na Área de Trabalho!"
                : (desktop ? "Atalho criado na Área de Trabalho!" : "Atalho criado no Menu Iniciar!"));
        }
        catch (Exception ex)
        {
            App.LogError("InstallationService.CreateShortcuts", ex);
            return (false, $"Não foi possível criar atalho: {ex.Message}");
        }
    }

    public static bool LaunchInnoUninstaller(string uninstallerPath)
    {
        try
        {
            if (string.IsNullOrWhiteSpace(uninstallerPath) || !File.Exists(uninstallerPath))
                return false;
            Process.Start(new ProcessStartInfo(uninstallerPath) { UseShellExecute = true });
            return true;
        }
        catch (Exception ex)
        {
            App.LogError("InstallationService.LaunchInnoUninstaller", ex);
            return false;
        }
    }

    public static (bool Ok, string Message) UninstallClean(bool removeUserData)
    {
        try
        {
            int myPid = Environment.ProcessId;
            foreach (var proc in Process.GetProcessesByName("Mixers"))
            {
                try
                {
                    if (proc.Id != myPid)
                    {
                        proc.CloseMainWindow();
                        if (!proc.WaitForExit(2000))
                        {
                            proc.Kill(entireProcessTree: false);
                            proc.WaitForExit(1500);
                        }
                    }
                }
                catch { }
                finally { proc.Dispose(); }
            }

            try { WindowsThemeService.SetAutostart(false); } catch { }

            TryDeleteFile(StartMenuShortcutPath);
            TryDeleteFile(DesktopShortcutPath);

            try { Registry.CurrentUser.DeleteSubKeyTree($@"{UninstallRootPath}\{NativeUninstallKeyName}", throwOnMissingSubKey: false); } catch { }

            if (removeUserData)
            {
                try
                {
                    if (Directory.Exists(UserDataDir))
                        Directory.Delete(UserDataDir, recursive: true);
                }
                catch { }
            }

            string installDir = DefaultInstallDir;
            if (Directory.Exists(installDir))
            {
                ScheduleDirectorySelfDelete(installDir);
            }

            return (true, "Mixers desinstalado com sucesso!");
        }
        catch (Exception ex)
        {
            App.LogError("InstallationService.UninstallClean", ex);
            return (false, $"Erro ao desinstalar: {ex.Message}");
        }
    }

    private static void ScheduleDirectorySelfDelete(string targetDir)
    {
        string batPath = Path.Combine(Path.GetTempPath(), $"mixers_uninstall_{Guid.NewGuid():N}.bat");
        string bat =
            "@echo off\r\n" +
            "chcp 65001 > nul\r\n" +
            "setlocal EnableDelayedExpansion\r\n" +
            "ping 127.0.0.1 -n 3 > nul\r\n" +
            "set RETRIES=0\r\n" +
            ":retry\r\n" +
            $"rmdir /S /Q \"{targetDir}\" > nul 2>&1\r\n" +
            $"if exist \"{targetDir}\" (\r\n" +
            "  set /a RETRIES+=1\r\n" +
            "  if !RETRIES! LSS 15 (\r\n" +
            "    ping 127.0.0.1 -n 2 > nul\r\n" +
            "    goto retry\r\n" +
            "  )\r\n" +
            ")\r\n" +
            "del \"%~f0\"\r\n";

        File.WriteAllText(batPath, bat, new UTF8Encoding(false));
        Process.Start(new ProcessStartInfo("cmd.exe", $"/c \"{batPath}\"")
        {
            CreateNoWindow = true,
            UseShellExecute = false
        });
    }

    private static void TryDeleteFile(string path)
    {
        try
        {
            if (File.Exists(path)) File.Delete(path);
        }
        catch { }
    }

    [ComImport]
    [Guid("00021401-0000-0000-C000-000000000046")]
    private class ShellLinkCoClass { }

    [ComImport]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    [Guid("000214F9-0000-0000-C000-000000000046")]
    private interface IShellLinkW
    {
        void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszFile, int cchMaxPath, IntPtr pfd, uint fFlags);
        void GetIDList(out IntPtr ppidl);
        void SetIDList(IntPtr pidl);
        void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszName, int cchMaxName);
        void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string pszName);
        void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszDir, int cchMaxPath);
        void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string pszDir);
        void GetArguments([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszArgs, int cchMaxPath);
        void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string pszArgs);
        void GetHotkey(out short pwHotkey);
        void SetHotkey(short wHotkey);
        void GetShowCmd(out int piShowCmd);
        void SetShowCmd(int iShowCmd);
        void GetIconLocation([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszIconPath, int cchIconPath, out int piIcon);
        void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string pszIconPath, int iIcon);
        void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string pszPathRel, uint dwReserved);
        void Resolve(IntPtr hwnd, uint fFlags);
        void SetPath([MarshalAs(UnmanagedType.LPWStr)] string pszFile);
    }

    public static void CreateShortcut(string shortcutPath, string targetPath, string description, string? arguments = null)
    {
        string? dir = Path.GetDirectoryName(shortcutPath);
        if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);

        var link = (IShellLinkW)new ShellLinkCoClass();
        try
        {
            link.SetPath(targetPath);
            string? workDir = Path.GetDirectoryName(targetPath);
            if (!string.IsNullOrEmpty(workDir)) link.SetWorkingDirectory(workDir);
            link.SetDescription(description);
            if (!string.IsNullOrEmpty(arguments)) link.SetArguments(arguments);
            link.SetIconLocation(targetPath, 0);

            var file = (IPersistFile)link;
            file.Save(shortcutPath, true);
        }
        finally
        {
            try { Marshal.ReleaseComObject(link); } catch { }
        }
    }
}
