using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using Mixers.Services;

namespace Mixers.Controls;

public enum OsdTone
{
    Accent,
    Success,
    Audio,
    Warning
}

/// <summary>
/// Sistema de notificações flutuantes (OSD) Windows 11 Fluent grafite:
/// - 100% click-through e sem roubar foco (WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW pré-aplicado antes do 1º Show).
/// - Suporta empilhamento de até 3 avisos simultâneos e atualização instantânea para eventos repetitivos (ex: scroll de volume).
/// - Visível normalmente em jogos Janela Sem Borda; suprime apenas em Tela Cheia Exclusiva Direct3D (FSE) quando solicitado.
/// </summary>
public sealed class OsdWindow : Window
{
    private const int GwlExStyle = -20;
    private const int WsExTransparent = 0x00000020;
    private const int WsExToolWindow = 0x00000080;
    private const int WsExNoActivate = 0x08000000;
    private const int QunsRunningD3DFullScreen = 3;
    private const int MaxVisibleToasts = 3;

    [DllImport("user32.dll")]
    private static extern int GetWindowLong(IntPtr hwnd, int index);

    [DllImport("user32.dll")]
    private static extern int SetWindowLong(IntPtr hwnd, int index, int newStyle);

    [DllImport("shell32.dll")]
    private static extern int SHQueryUserNotificationState(out int pquns);

    private static readonly SolidColorBrush CardBorderBrush = CreateFrozenBrush(Color.FromArgb(64, 255, 255, 255));
    private static readonly SolidColorBrush SubtitleBrush = CreateFrozenBrush(Color.FromRgb(184, 184, 196));
    private static readonly SolidColorBrush ToneSuccessBrush = CreateFrozenBrush(Color.FromRgb(16, 185, 129));
    private static readonly SolidColorBrush ToneAudioBrush = CreateFrozenBrush(Color.FromRgb(56, 189, 248));
    private static readonly SolidColorBrush ToneWarningBrush = CreateFrozenBrush(Color.FromRgb(251, 191, 36));
    private static readonly FontFamily SegoeUiFont = new("Segoe UI");
    private static readonly FontFamily Mdl2Font = new("Segoe MDL2 Assets");

    private sealed class ToastEntry
    {
        public string GroupKey { get; init; } = "";
        public required Border Card { get; init; }
        public required TextBlock IconText { get; init; }
        public required TextBlock TitleText { get; init; }
        public required StackPanel TextStack { get; init; }
        public TextBlock? SubtitleText { get; set; }
        public required DispatcherTimer Timer { get; init; }
        public bool IsClosing { get; set; }
    }

    private readonly StackPanel _toastStack;
    private readonly List<ToastEntry> _activeToasts = new();

    private SolidColorBrush _bgBrush;
    private SolidColorBrush _accentBrush;

    public bool NotificationsEnabled { get; set; } = true;

    public OsdWindow()
    {
        WindowStyle = WindowStyle.None;
        AllowsTransparency = true;
        Background = Brushes.Transparent;
        Topmost = true;
        ShowInTaskbar = false;
        ShowActivated = false;
        Focusable = false;
        IsHitTestVisible = false;
        SizeToContent = SizeToContent.WidthAndHeight;
        ResizeMode = ResizeMode.NoResize;

        _bgBrush = CreateFrozenBrush(Color.FromArgb(242, 22, 22, 26));
        _accentBrush = CreateFrozenBrush(Color.FromRgb(0, 120, 212));

        _toastStack = new StackPanel
        {
            Orientation = Orientation.Vertical,
            HorizontalAlignment = HorizontalAlignment.Right
        };

        Content = _toastStack;

        SourceInitialized += (_, _) => ApplyNoActivateExStyle();

        // Pré-cria o handle e aplica WS_EX_NOACTIVATE antes do 1º Show() para jamais roubar foco de jogos
        try
        {
            _ = new WindowInteropHelper(this).EnsureHandle();
            ApplyNoActivateExStyle();
        }
        catch { }
    }

    private static TextBlock CreateSubtitleTextBlock(string subtitle) => new()
    {
        Text = subtitle,
        FontFamily = SegoeUiFont,
        FontSize = 10.2,
        Foreground = SubtitleBrush,
        MaxWidth = 285,
        TextTrimming = TextTrimming.CharacterEllipsis,
        Margin = new Thickness(0, 1.5, 0, 0)
    };

    private static SolidColorBrush CreateFrozenBrush(Color c)
    {
        var b = new SolidColorBrush(c);
        b.Freeze();
        return b;
    }

    private void ApplyNoActivateExStyle()
    {
        IntPtr hwnd = new WindowInteropHelper(this).Handle;
        if (hwnd == IntPtr.Zero) return;
        int ex = GetWindowLong(hwnd, GwlExStyle);
        SetWindowLong(hwnd, GwlExStyle, ex | WsExTransparent | WsExToolWindow | WsExNoActivate);
    }

    public static bool IsExclusiveDirect3DFullscreen()
    {
        try
        {
            return SHQueryUserNotificationState(out int state) == 0 &&
                   state == QunsRunningD3DFullScreen;
        }
        catch
        {
            return false;
        }
    }

    public void ApplyTheme(FluentThemePalette theme)
    {
        _bgBrush = CreateFrozenBrush(Color.FromArgb(242, theme.HeaderBand.R, theme.HeaderBand.G, theme.HeaderBand.B));
        _accentBrush = CreateFrozenBrush(theme.Accent);
    }

    public void ShowMessage(string mdl2Glyph, string text, string groupKey = "", bool suppressInExclusiveFullscreen = false)
    {
        OsdTone tone = mdl2Glyph switch
        {
            "\uF781" or "\uE74F" or "\uE7BA" => OsdTone.Warning,
            "\uE7F6" => OsdTone.Audio,
            "\uE720" or "\uE73E" => OsdTone.Success,
            _ => OsdTone.Accent
        };
        ShowNotification(mdl2Glyph, text, subtitle: null, tone: tone, groupKey: groupKey, suppressInExclusiveFullscreen: suppressInExclusiveFullscreen);
    }

    public void ShowNotification(
        string mdl2Glyph,
        string title,
        string? subtitle = null,
        OsdTone tone = OsdTone.Accent,
        string groupKey = "",
        bool suppressInExclusiveFullscreen = false)
    {
        if (!NotificationsEnabled || string.IsNullOrWhiteSpace(title))
            return;

        if (suppressInExclusiveFullscreen && IsExclusiveDirect3DFullscreen())
            return;

        // Para eventos contínuos (como scroll de volume na bandeja), atualiza o card existente sem criar pilha
        if (!string.IsNullOrEmpty(groupKey))
        {
            var existing = _activeToasts.Find(t => !t.IsClosing && t.GroupKey == groupKey);
            if (existing != null)
            {
                existing.IconText.Text = mdl2Glyph;
                existing.TitleText.Text = title;
                if (!string.IsNullOrWhiteSpace(subtitle))
                {
                    if (existing.SubtitleText == null)
                    {
                        existing.SubtitleText = CreateSubtitleTextBlock(subtitle);
                        existing.TextStack.Children.Add(existing.SubtitleText);
                    }
                    else
                    {
                        existing.SubtitleText.Text = subtitle;
                        existing.SubtitleText.Visibility = Visibility.Visible;
                    }
                }
                else if (existing.SubtitleText != null)
                {
                    existing.SubtitleText.Visibility = Visibility.Collapsed;
                }
                existing.Timer.Stop();
                existing.Timer.Start();
                RepositionBottomRight();
                return;
            }
        }

        SolidColorBrush stripeBrush = tone switch
        {
            OsdTone.Success => ToneSuccessBrush,
            OsdTone.Audio => ToneAudioBrush,
            OsdTone.Warning => ToneWarningBrush,
            _ => _accentBrush
        };

        var iconText = new TextBlock
        {
            Text = mdl2Glyph,
            FontFamily = Mdl2Font,
            FontSize = 15,
            Foreground = stripeBrush,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, 10, 0)
        };

        var textStack = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        var titleText = new TextBlock
        {
            Text = title,
            FontFamily = SegoeUiFont,
            FontSize = 12.2,
            FontWeight = FontWeights.SemiBold,
            Foreground = Brushes.White,
            MaxWidth = 285,
            TextTrimming = TextTrimming.CharacterEllipsis
        };
        textStack.Children.Add(titleText);

        TextBlock? subText = null;
        if (!string.IsNullOrWhiteSpace(subtitle))
        {
            subText = CreateSubtitleTextBlock(subtitle);
            textStack.Children.Add(subText);
        }

        var innerGrid = new Grid();
        innerGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        innerGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        innerGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var leftStripe = new Border
        {
            Width = 3,
            CornerRadius = new CornerRadius(2),
            Background = stripeBrush,
            Margin = new Thickness(7, 2, 10, 2)
        };
        Grid.SetColumn(leftStripe, 0);
        Grid.SetColumn(iconText, 1);
        Grid.SetColumn(textStack, 2);
        innerGrid.Children.Add(leftStripe);
        innerGrid.Children.Add(iconText);
        innerGrid.Children.Add(textStack);

        var card = new Border
        {
            Background = _bgBrush,
            BorderBrush = CardBorderBrush,
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(0, 8, 13, 8),
            Margin = new Thickness(0, 6, 0, 0),
            HorizontalAlignment = HorizontalAlignment.Right,
            Opacity = 0,
            Child = innerGrid
        };

        while (_activeToasts.Count >= MaxVisibleToasts)
        {
            RemoveToastImmediately(_activeToasts[0]);
        }

        int durationMs = string.IsNullOrWhiteSpace(subtitle) ? 1650 : 2400;
        var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(durationMs) };
        var entry = new ToastEntry
        {
            GroupKey = groupKey,
            Card = card,
            IconText = iconText,
            TitleText = titleText,
            TextStack = textStack,
            SubtitleText = subText,
            Timer = timer
        };
        timer.Tick += (_, _) => DismissToast(entry);

        _activeToasts.Add(entry);
        _toastStack.Children.Add(card);

        ApplyNoActivateExStyle();
        if (!IsVisible) Show();
        RepositionBottomRight();

        var fadeIn = new DoubleAnimation(0, 0.97, TimeSpan.FromMilliseconds(130));
        card.BeginAnimation(OpacityProperty, fadeIn);
        timer.Start();
    }

    private void DismissToast(ToastEntry entry)
    {
        if (entry.IsClosing) return;
        entry.IsClosing = true;
        entry.Timer.Stop();

        var fadeOut = new DoubleAnimation(entry.Card.Opacity, 0, TimeSpan.FromMilliseconds(160));
        fadeOut.Completed += (_, _) => RemoveToastImmediately(entry);
        entry.Card.BeginAnimation(OpacityProperty, fadeOut);
    }

    private void RemoveToastImmediately(ToastEntry entry)
    {
        entry.Timer.Stop();
        _activeToasts.Remove(entry);
        _toastStack.Children.Remove(entry.Card);

        if (_activeToasts.Count == 0)
        {
            Hide();
        }
        else
        {
            RepositionBottomRight();
        }
    }

    private void RepositionBottomRight()
    {
        UpdateLayout();
        Rect workArea = SystemParameters.WorkArea;
        double w = ActualWidth > 0 ? ActualWidth : DesiredSize.Width;
        double h = ActualHeight > 0 ? ActualHeight : DesiredSize.Height;
        Left = workArea.Right - w - 14;
        Top = workArea.Bottom - h - 14;
    }
}
