using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using Mixers.Services;

namespace Mixers;

public partial class App : System.Windows.Application
{
    public const string AppVersion = "3.2.1";
    private const string MutexName = "Mixers_SingleInstance_Mutex_v1";
    private const string ShowEventName = "Mixers_ShowWindow_Event_v1";
    private static readonly object LogLock = new();
    private const long MaxLogBytes = 512 * 1024;

    private Mutex? _singleInstanceMutex;
    private EventWaitHandle? _showWindowEvent;
    private CancellationTokenSource? _eventCts;

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);

        // Fluxo oficial de desinstalação chamado pelo Painel de Controle / Aplicativos Instalados do Windows
        if (e.Args.Any(a => a.Equals("--uninstall", StringComparison.OrdinalIgnoreCase)))
        {
            bool quiet = e.Args.Any(a => a.Equals("--quiet", StringComparison.OrdinalIgnoreCase) ||
                                         a.Equals("/S", StringComparison.OrdinalIgnoreCase));
            HandleUninstallArgs(quiet);
            Shutdown(0);
            return;
        }

        bool isHandoff = e.Args.Any(a =>
            a.Equals("--install-handoff", StringComparison.OrdinalIgnoreCase));

        bool createdNew = false;
        int attempts = isHandoff ? 25 : 1;
        for (int attempt = 0; attempt < attempts; attempt++)
        {
            _singleInstanceMutex = new Mutex(true, MutexName, out createdNew);
            if (createdNew) break;
            _singleInstanceMutex.Dispose();
            _singleInstanceMutex = null;
            if (attempt + 1 < attempts) Thread.Sleep(150);
        }

        if (!createdNew)
        {
            // Se o Mixers já está rodando na bandeja, sinaliza para abrir o painel imediatamente
            try
            {
                using var evt = EventWaitHandle.OpenExisting(ShowEventName);
                evt.Set();
            }
            catch
            {
            }
            Shutdown();
            return;
        }

        // Mantém versão/tamanho sincronizados no Painel de Controle após Auto-Updates
        _ = Task.Run(InstallationService.SyncInstalledVersionIfPresent);

        DispatcherUnhandledException += (_, args) =>
        {
            LogError("DispatcherUnhandledException", args.Exception);
            args.Handled = true;
        };
        AppDomain.CurrentDomain.UnhandledException += (_, args) =>
        {
            if (args.ExceptionObject is Exception ex)
            {
                LogError("UnhandledException", ex);
            }
        };

        bool startMinimized = e.Args.Any(a =>
            a.Equals("--minimized", StringComparison.OrdinalIgnoreCase));

        try
        {
            var window = new MainWindow(startMinimized);
            MainWindow = window;

            StartShowSignalListener(window);

            if (!startMinimized)
            {
                window.ShowFlyout();
            }
        }
        catch (Exception ex)
        {
            LogError("OnStartup", ex);
            Shutdown(1);
        }
    }

    private static void HandleUninstallArgs(bool quiet)
    {
        try
        {
            if (quiet)
            {
                InstallationService.UninstallClean(removeUserData: false);
                return;
            }

            var confirm = System.Windows.MessageBox.Show(
                "Deseja desinstalar o Mixers do Windows?\n\n" +
                "Isso removerá o programa, os atalhos do Menu Iniciar e da Área de Trabalho, a inicialização automática e a entrada no Painel de Controle.",
                "Desinstalar Mixers",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (confirm != MessageBoxResult.Yes) return;

            var removeDataChoice = System.Windows.MessageBox.Show(
                "Deseja apagar também seus volumes salvos, atalhos e logs do Mixers?",
                "Desinstalar Mixers — Dados do Usuário",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            bool removeData = removeDataChoice == MessageBoxResult.Yes;
            var (ok, msg) = InstallationService.UninstallClean(removeUserData: removeData);

            System.Windows.MessageBox.Show(
                ok ? "O Mixers foi desinstalado com sucesso do Windows." : msg,
                "Mixers",
                MessageBoxButton.OK,
                ok ? MessageBoxImage.Information : MessageBoxImage.Warning);
        }
        catch (Exception ex)
        {
            LogError("App.HandleUninstallArgs", ex);
        }
    }

    private void StartShowSignalListener(MainWindow window)
    {
        try
        {
            _showWindowEvent = new EventWaitHandle(false, EventResetMode.AutoReset, ShowEventName);
            _eventCts = new CancellationTokenSource();
            var token = _eventCts.Token;

            _ = Task.Run(() =>
            {
                var handles = new WaitHandle[] { _showWindowEvent, token.WaitHandle };
                while (!token.IsCancellationRequested)
                {
                    int signaled = WaitHandle.WaitAny(handles);
                    if (signaled == 0)
                    {
                        Dispatcher.BeginInvoke(() => window.ShowFlyout());
                    }
                    else
                    {
                        break;
                    }
                }
            }, token);
        }
        catch
        {
        }
    }

    protected override void OnExit(ExitEventArgs e)
    {
        try
        {
            _eventCts?.Cancel();
            _showWindowEvent?.Dispose();
            _eventCts?.Dispose();
            _singleInstanceMutex?.ReleaseMutex();
            _singleInstanceMutex?.Dispose();
        }
        catch
        {
        }
        base.OnExit(e);
    }

    public static void LogError(string context, Exception ex)
    {
        try
        {
            lock (LogLock)
            {
                string dir = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "Mixers");
                Directory.CreateDirectory(dir);
                string logPath = Path.Combine(dir, "mixers.log");

                if (File.Exists(logPath))
                {
                    var fi = new FileInfo(logPath);
                    if (fi.Length > MaxLogBytes)
                    {
                        string content = File.ReadAllText(logPath);
                        int keepFrom = Math.Max(0, content.Length - (128 * 1024));
                        File.WriteAllText(logPath, content.Substring(keepFrom));
                    }
                }

                string line = $"[{DateTime.Now:yyyy-MM-dd HH:mm:ss}] {context}: {ex}\n";
                File.AppendAllText(logPath, line);
            }
        }
        catch
        {
        }
    }
}
