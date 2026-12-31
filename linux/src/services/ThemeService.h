#pragma once

#include <QColor>
#include <QDBusVariant>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QVariant>

namespace Mixers {

struct FluentThemePalette {
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor accentBorder;
    QColor accentText;
    QColor accentOnFill;
    QColor headerBand;
    QColor listBand;
    QColor cardBg;
    QColor cardSubBg;
    QColor panelBorder;
    QColor cardBorder;
    QColor trackUnfilled;
    QColor trackMuted;
    QColor thumbMuted;
};

class ThemeService : public QObject {
    Q_OBJECT
public:
    explicit ThemeService(QObject* parent = nullptr);

    void startWatching();

    static QColor getSystemAccentColor();
    static bool parseNoctaliaAccentFile(const QString& filePath, QColor& outColor);
    static FluentThemePalette buildPalette(const QColor& systemAccent, bool transparentGlass = true);
    static QString colorToRgbaCss(const QColor& c);

signals:
    void accentColorChanged(const QColor& color);

private slots:
    void onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value);
    void onNoctaliaFileChanged(const QString& path);

private:
    bool m_watching = false;
    QFileSystemWatcher* m_fileWatcher = nullptr;
    QColor m_lastNotifiedColor;
};

} // namespace Mixers
