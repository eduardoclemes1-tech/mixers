using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Media;
using Microsoft.Win32;

namespace Mixers.Services;

public class FluentThemePalette
{
    public Color Accent { get; init; }
    public Color AccentHover { get; init; }
    public Color AccentSoft { get; init; }
    public Color AccentBorder { get; init; }
    public Color AccentText { get; init; }
    public Color AccentOnFill { get; init; }
    public Color HeaderBand { get; init; }
    public Color ListBand { get; init; }
    public Color CardBg { get; init; }
    public Color CardSubBg { get; init; }
    public Color PanelBorder { get; init; }
    public Color CardBorder { get; init; }
    public Color TrackUnfilled { get; init; }
    public Color TrackMuted { get; init; }
    public Color ThumbMuted { get; init; }
}

public static class WindowsThemeService
{
    private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string DwmKeyPath = @"Software\Microsoft\Windows\DWM";
    private const string AppRegName = "MixersAudioApp";

    [StructLayout(LayoutKind.Sequential)]
    private struct AccentPolicy
    {
        public int AccentState;
        public int AccentFlags;
        public uint GradientColor;
        public int AnimationId;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct WindowCompositionAttributeData
    {
        public int Attribute;
        public IntPtr Data;
        public int SizeOfData;
    }

    [DllImport("user32.dll")]
    private static extern int SetWindowCompositionAttribute(IntPtr hwnd, ref WindowCompositionAttributeData data);

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

    [DllImport("user32.dll")]
    private static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

    public static Color GetWindowsAccentColor()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(DwmKeyPath);
            if (key != null)
            {
                // HKCU\Software\Microsoft\Windows\DWM\AccentColor usa formato ABGR
                object? valObj = key.GetValue("AccentColor");
                if (valObj is int intVal)
                {
                    uint u = unchecked((uint)intVal);
                    byte r = (byte)(u & 0xFF);
                    byte g = (byte)((u >> 8) & 0xFF);
                    byte b = (byte)((u >> 16) & 0xFF);
                    return Color.FromRgb(r, g, b);
                }

                // Fallback: ColorizationColor usa formato ARGB
                object? colObj = key.GetValue("ColorizationColor");
                if (colObj is int colVal)
                {
                    uint u = unchecked((uint)colVal);
                    byte r = (byte)((u >> 16) & 0xFF);
                    byte g = (byte)((u >> 8) & 0xFF);
                    byte b = (byte)(u & 0xFF);
                    return Color.FromRgb(r, g, b);
                }
            }
        }
        catch
        {
        }
        // Fallback padrão Windows 11 Fluent Blue
        return Color.FromRgb(0, 120, 212);
    }

    private static Color Mix(Color a, Color b, double ratio)
    {
        byte r = (byte)Math.Clamp(Math.Round(a.R * (1 - ratio) + b.R * ratio), 0, 255);
        byte g = (byte)Math.Clamp(Math.Round(a.G * (1 - ratio) + b.G * ratio), 0, 255);
        byte bl = (byte)Math.Clamp(Math.Round(a.B * (1 - ratio) + b.B * ratio), 0, 255);
        return Color.FromRgb(r, g, bl);
    }

    public static FluentThemePalette BuildPalette(Color systemAccent, bool transparentGlass = true)
    {
        double rawLum = 0.299 * systemAccent.R + 0.587 * systemAccent.G + 0.114 * systemAccent.B;
        Color accent = rawLum < 92 ? Mix(systemAccent, Colors.White, 0.26) : systemAccent;
        Color accentHover = Mix(accent, Colors.White, 0.16);
        Color accentText = Mix(accent, Colors.White, 0.42);

        double accentLum = 0.299 * accent.R + 0.587 * accent.G + 0.114 * accent.B;
        Color accentOnFill = accentLum > 162 ? Color.FromRgb(16, 16, 20) : Colors.White;

        // Mesma paleta Windows 11 Fluent Grafite do Zefir (toque sutil da cor do SO sem poluir)
        Color headerBase = Mix(Color.FromRgb(22, 22, 26), accent, 0.04);
        Color listBase = Mix(Color.FromRgb(17, 17, 20), accent, 0.02);
        Color cardBase = Color.FromRgb(28, 28, 33);
        Color subCardBase = Color.FromRgb(20, 20, 24);
        Color borderBase = Mix(Color.FromRgb(54, 54, 62), accent, 0.14);

        byte headerAlpha = transparentGlass ? (byte)222 : (byte)252;
        byte listAlpha = transparentGlass ? (byte)228 : (byte)253;
        byte cardAlpha = transparentGlass ? (byte)190 : (byte)242;
        byte subCardAlpha = transparentGlass ? (byte)165 : (byte)228;
        byte borderAlpha = transparentGlass ? (byte)190 : (byte)242;

        return new FluentThemePalette
        {
            Accent = accent,
            AccentHover = accentHover,
            AccentSoft = Color.FromArgb(42, accent.R, accent.G, accent.B),
            AccentBorder = Color.FromArgb(135, accent.R, accent.G, accent.B),
            AccentText = accentText,
            AccentOnFill = accentOnFill,
            HeaderBand = Color.FromArgb(headerAlpha, headerBase.R, headerBase.G, headerBase.B),
            ListBand = Color.FromArgb(listAlpha, listBase.R, listBase.G, listBase.B),
            CardBg = Color.FromArgb(cardAlpha, cardBase.R, cardBase.G, cardBase.B),
            CardSubBg = Color.FromArgb(subCardAlpha, subCardBase.R, subCardBase.G, subCardBase.B),
            PanelBorder = Color.FromArgb(borderAlpha, borderBase.R, borderBase.G, borderBase.B),
            CardBorder = Color.FromArgb(transparentGlass ? (byte)32 : (byte)42, 255, 255, 255),
            TrackUnfilled = Color.FromArgb(120, 148, 148, 160),
            TrackMuted = Color.FromArgb(85, 118, 118, 130),
            ThumbMuted = Color.FromRgb(118, 118, 130),
        };
    }

    public static void SetAcrylicBlur(Window window, bool enabled)
    {
        try
        {
            var helper = new WindowInteropHelper(window);
            IntPtr hwnd = helper.Handle;
            if (hwnd == IntPtr.Zero) return;

            int dark = 1;
            DwmSetWindowAttribute(hwnd, 20, ref dark, sizeof(int));

            int squareCorners = 1; // DWMWCP_DONOTROUND (cantos limpos)
            DwmSetWindowAttribute(hwnd, 33, ref squareCorners, sizeof(int));

            // Usa ACCENT_ENABLE_BLURBEHIND (3) em vez de ACCENT_ENABLE_ACRYLICBLURBEHIND (4):
            // no Windows 10/11 (especialmente 144Hz–240Hz e janelas WPF AllowsTransparency),
            // o estado 4 causa bug de stall no DWM e travamento do cursor do mouse.
            var accent = new AccentPolicy
            {
                AccentState = enabled ? 3 : 0,
                AccentFlags = 0,
                GradientColor = 0u
            };
            int size = Marshal.SizeOf(accent);
            IntPtr ptr = Marshal.AllocHGlobal(size);
            try
            {
                Marshal.StructureToPtr(accent, ptr, false);
                var data = new WindowCompositionAttributeData
                {
                    Attribute = 19, // WCA_ACCENT_POLICY
                    SizeOfData = size,
                    Data = ptr
                };
                SetWindowCompositionAttribute(hwnd, ref data);
            }
            finally
            {
                Marshal.FreeHGlobal(ptr);
            }
        }
        catch
        {
        }
    }

    public static bool IsOurProcessForeground()
    {
        try
        {
            IntPtr fg = GetForegroundWindow();
            if (fg == IntPtr.Zero) return false;
            GetWindowThreadProcessId(fg, out uint pid);
            return pid == (uint)Environment.ProcessId;
        }
        catch
        {
            return true;
        }
    }

    public static bool IsAutostartEnabled()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath, false);
            return key?.GetValue(AppRegName) != null;
        }
        catch
        {
            return false;
        }
    }

    public static bool SetAutostart(bool enabled)
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath, true);
            if (key == null) return false;
            if (enabled)
            {
                string exePath = Process.GetCurrentProcess().MainModule?.FileName ?? Environment.ProcessPath ?? "";
                if (string.IsNullOrEmpty(exePath)) return false;
                key.SetValue(AppRegName, $"\"{exePath}\" --minimized");
            }
            else
            {
                key.DeleteValue(AppRegName, false);
            }
            return true;
        }
        catch
        {
            return false;
        }
    }
}
