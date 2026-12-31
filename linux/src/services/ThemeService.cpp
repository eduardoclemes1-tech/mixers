#include "services/ThemeService.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace Mixers {

namespace {

QColor mixColors(const QColor& a, const QColor& b, double ratio) {
    auto ch = [ratio](int ca, int cb) {
        return std::clamp(static_cast<int>(std::lround(ca * (1.0 - ratio) + cb * ratio)), 0, 255);
    };
    return QColor(ch(a.red(), b.red()), ch(a.green(), b.green()), ch(a.blue(), b.blue()));
}

bool parsePortalAccentVariant(const QVariant& v, QColor& outColor) {
    if (v.canConvert<QDBusArgument>()) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::StructureType) {
            double r = 0.0, g = 0.0, b = 0.0;
            arg.beginStructure();
            arg >> r >> g >> b;
            arg.endStructure();
            if (r >= 0.0 && r <= 1.0 && g >= 0.0 && g <= 1.0 && b >= 0.0 && b <= 1.0) {
                outColor = QColor::fromRgbF(r, g, b);
                return true;
            }
        }
    }
    return false;
}

bool readKdeAccentColor(QColor& outColor) {
    const QString path = QDir::homePath() + QStringLiteral("/.config/kdeglobals");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    bool inGeneral = false;
    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inGeneral = (line.compare(QStringLiteral("[General]"), Qt::CaseInsensitive) == 0);
            continue;
        }
        if (inGeneral && line.startsWith(QStringLiteral("AccentColor="), Qt::CaseInsensitive)) {
            const QStringList parts = line.mid(12).split(QLatin1Char(','));
            if (parts.size() >= 3) {
                bool okR = false, okG = false, okB = false;
                const int r = parts[0].trimmed().toInt(&okR);
                const int g = parts[1].trimmed().toInt(&okG);
                const int b = parts[2].trimmed().toInt(&okB);
                if (okR && okG && okB) {
                    outColor = QColor(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
                    return true;
                }
            }
        }
    }
    return false;
}

QString noctaliaConfigPath() {
    return QDir::homePath() + QStringLiteral("/.config/umbriel/noctalia.toml");
}

bool parseHexColorString(const QString& raw, QColor& outColor) {
    QString s = raw.trimmed();
    if (!s.startsWith(QLatin1Char('#'))) return false;
    s = s.mid(1);
    if (s.size() != 6 && s.size() != 8) return false;
    bool okR = false, okG = false, okB = false, okA = true;
    const int r = s.mid(0, 2).toInt(&okR, 16);
    const int g = s.mid(2, 2).toInt(&okG, 16);
    const int b = s.mid(4, 2).toInt(&okB, 16);
    if (s.size() == 8) {
        s.mid(6, 2).toInt(&okA, 16);
    }
    if (!okR || !okG || !okB || !okA) return false;
    outColor = QColor(r, g, b);
    return true;
}

} // namespace

ThemeService::ThemeService(QObject* parent) : QObject(parent) {}

bool ThemeService::parseNoctaliaAccentFile(const QString& filePath, QColor& outColor) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    bool inColors = false;
    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine();
        // Strip inline comments outside quotes
        bool inQuotes = false;
        QChar quoteChar;
        for (int i = 0; i < line.size(); ++i) {
            const QChar ch = line[i];
            if (inQuotes) {
                if (ch == quoteChar) inQuotes = false;
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                inQuotes = true;
                quoteChar = ch;
            } else if (ch == QLatin1Char('#')) {
                line = line.left(i);
                break;
            }
        }
        line = line.trimmed();
        if (line.isEmpty()) continue;

        if (line.startsWith(QLatin1Char('['))) {
            inColors = (line.compare(QStringLiteral("[colors]"), Qt::CaseInsensitive) == 0);
            continue;
        }
        if (!inColors) continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = line.left(eq).trimmed();
        if (key.compare(QStringLiteral("accent_primary"), Qt::CaseInsensitive) != 0) continue;

        QString val = line.mid(eq + 1).trimmed();
        if ((val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"')) && val.size() >= 2) ||
            (val.startsWith(QLatin1Char('\'')) && val.endsWith(QLatin1Char('\'')) && val.size() >= 2)) {
            val = val.mid(1, val.size() - 2).trimmed();
        }
        return parseHexColorString(val, outColor);
    }
    return false;
}

void ThemeService::startWatching() {
    if (m_watching) return;
    m_watching = true;

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.connect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.Settings"),
            QStringLiteral("SettingChanged"),
            this,
            SLOT(onPortalSettingChanged(QString,QString,QDBusVariant)));
    }

    const QString path = noctaliaConfigPath();
    const QString dirPath = QFileInfo(path).absolutePath();
    if (!m_fileWatcher) {
        m_fileWatcher = new QFileSystemWatcher(this);
        connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, this, &ThemeService::onNoctaliaFileChanged);
        connect(m_fileWatcher, &QFileSystemWatcher::directoryChanged, this, &ThemeService::onNoctaliaFileChanged);
    }
    if (QFileInfo::exists(dirPath)) {
        m_fileWatcher->addPath(dirPath);
    }
    if (QFileInfo::exists(path)) {
        m_fileWatcher->addPath(path);
        QColor c;
        if (parseNoctaliaAccentFile(path, c)) {
            m_lastNotifiedColor = c;
        }
    }
}

void ThemeService::onNoctaliaFileChanged(const QString&) {
    const QString path = noctaliaConfigPath();
    if (m_fileWatcher && QFileInfo::exists(path) && !m_fileWatcher->files().contains(path)) {
        // Re-add after atomic write/replace
        m_fileWatcher->addPath(path);
    }
    QColor c;
    if (parseNoctaliaAccentFile(path, c) && c != m_lastNotifiedColor) {
        m_lastNotifiedColor = c;
        emit accentColorChanged(c);
    }
}

void ThemeService::onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value) {
    if (ns == QStringLiteral("org.freedesktop.appearance") && key == QStringLiteral("accent-color")) {
        QColor c;
        if (parsePortalAccentVariant(value.variant(), c)) {
            m_lastNotifiedColor = c;
            emit accentColorChanged(c);
        }
    }
}

QColor ThemeService::getSystemAccentColor() {
    // 1. XDG Desktop Portal Settings
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        QDBusInterface iface(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.Settings"),
            bus);
        if (iface.isValid()) {
            QDBusMessage reply = iface.call(
                QStringLiteral("Read"),
                QStringLiteral("org.freedesktop.appearance"),
                QStringLiteral("accent-color"));
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                QVariant outer = reply.arguments().first();
                if (outer.canConvert<QDBusVariant>()) outer = outer.value<QDBusVariant>().variant();
                if (outer.canConvert<QDBusVariant>()) outer = outer.value<QDBusVariant>().variant();
                QColor c;
                if (parsePortalAccentVariant(outer, c)) {
                    return c;
                }
            }
        }
    }

    // 2. Noctalia / Umbriel accent_primary
    QColor noctaliaColor;
    if (parseNoctaliaAccentFile(noctaliaConfigPath(), noctaliaColor)) {
        return noctaliaColor;
    }

    // 3. Fallback KDE kdeglobals
    QColor kdeColor;
    if (readKdeAccentColor(kdeColor)) {
        return kdeColor;
    }

    // 4. Fallback padrão Windows 11 Fluent Blue
    return QColor(0, 120, 212);
}

FluentThemePalette ThemeService::buildPalette(const QColor& systemAccent, bool transparentGlass) {
    const double rawLum = 0.299 * systemAccent.red() + 0.587 * systemAccent.green() + 0.114 * systemAccent.blue();
    const QColor accent = rawLum < 92.0 ? mixColors(systemAccent, Qt::white, 0.26) : systemAccent.toRgb();
    const QColor accentHover = mixColors(accent, Qt::white, 0.16);
    const QColor accentText = mixColors(accent, Qt::white, 0.42);

    const double accentLum = 0.299 * accent.red() + 0.587 * accent.green() + 0.114 * accent.blue();
    const QColor accentOnFill = accentLum > 162.0 ? QColor(16, 16, 20) : QColor(255, 255, 255);

    const QColor headerBase = mixColors(QColor(22, 22, 26), accent, 0.04);
    const QColor listBase = mixColors(QColor(17, 17, 20), accent, 0.02);
    const QColor cardBase(28, 28, 33);
    const QColor subCardBase(20, 20, 24);
    const QColor borderBase = mixColors(QColor(54, 54, 62), accent, 0.14);

    const int headerAlpha = transparentGlass ? 222 : 252;
    const int listAlpha = transparentGlass ? 228 : 253;
    const int cardAlpha = transparentGlass ? 190 : 242;
    const int subCardAlpha = transparentGlass ? 165 : 228;
    const int borderAlpha = transparentGlass ? 190 : 242;

    FluentThemePalette p;
    p.accent = accent;
    p.accentHover = accentHover;
    p.accentSoft = QColor(accent.red(), accent.green(), accent.blue(), 42);
    p.accentBorder = QColor(accent.red(), accent.green(), accent.blue(), 135);
    p.accentText = accentText;
    p.accentOnFill = accentOnFill;
    p.headerBand = QColor(headerBase.red(), headerBase.green(), headerBase.blue(), headerAlpha);
    p.listBand = QColor(listBase.red(), listBase.green(), listBase.blue(), listAlpha);
    p.cardBg = QColor(cardBase.red(), cardBase.green(), cardBase.blue(), cardAlpha);
    p.cardSubBg = QColor(subCardBase.red(), subCardBase.green(), subCardBase.blue(), subCardAlpha);
    p.panelBorder = QColor(borderBase.red(), borderBase.green(), borderBase.blue(), borderAlpha);
    p.cardBorder = QColor(255, 255, 255, transparentGlass ? 32 : 42);
    p.trackUnfilled = QColor(148, 148, 160, 120);
    p.trackMuted = QColor(118, 118, 130, 85);
    p.thumbMuted = QColor(118, 118, 130);
    return p;
}

QString ThemeService::colorToRgbaCss(const QColor& c) {
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(c.red())
        .arg(c.green())
        .arg(c.blue())
        .arg(c.alpha());
}

} // namespace Mixers
