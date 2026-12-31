#include "controls/Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace Mixers {

QPixmap Icons::renderGlyph(GlyphId id, int size, const QColor& color) {
    const int dpr = 2;
    QPixmap pm(size * dpr, size * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double s = static_cast<double>(size);
    const double lw = qMax(1.3, s * 0.105);
    QPen pen(color, lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (id) {
    case GlyphId::MixerSliders: {
        const double xs[3] = { s * 0.25, s * 0.50, s * 0.75 };
        const double ks[3] = { s * 0.36, s * 0.64, s * 0.44 };
        for (int i = 0; i < 3; ++i) {
            p.drawLine(QPointF(xs[i], s * 0.16), QPointF(xs[i], s * 0.84));
            p.setBrush(color);
            p.drawEllipse(QPointF(xs[i], ks[i]), s * 0.10, s * 0.10);
            p.setBrush(Qt::NoBrush);
        }
        break;
    }
    case GlyphId::ChevronDown: {
        QPainterPath path;
        path.moveTo(s * 0.22, s * 0.38);
        path.lineTo(s * 0.50, s * 0.66);
        path.lineTo(s * 0.78, s * 0.38);
        p.drawPath(path);
        break;
    }
    case GlyphId::ChevronUp: {
        QPainterPath path;
        path.moveTo(s * 0.22, s * 0.64);
        path.lineTo(s * 0.50, s * 0.36);
        path.lineTo(s * 0.78, s * 0.64);
        p.drawPath(path);
        break;
    }
    case GlyphId::BackArrow: {
        p.drawLine(QPointF(s * 0.78, s * 0.50), QPointF(s * 0.24, s * 0.50));
        QPainterPath path;
        path.moveTo(s * 0.48, s * 0.26);
        path.lineTo(s * 0.22, s * 0.50);
        path.lineTo(s * 0.48, s * 0.74);
        p.drawPath(path);
        break;
    }
    case GlyphId::SettingsGear: {
        p.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.24, s * 0.24);
        p.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.08, s * 0.08);
        for (int i = 0; i < 8; ++i) {
            p.save();
            p.translate(s * 0.5, s * 0.5);
            p.rotate(i * 45.0);
            p.drawLine(QPointF(0, -s * 0.28), QPointF(0, -s * 0.40));
            p.restore();
        }
        break;
    }
    case GlyphId::Speaker: {
        QPainterPath body;
        body.moveTo(s * 0.16, s * 0.38);
        body.lineTo(s * 0.32, s * 0.38);
        body.lineTo(s * 0.52, s * 0.20);
        body.lineTo(s * 0.52, s * 0.80);
        body.lineTo(s * 0.32, s * 0.62);
        body.lineTo(s * 0.16, s * 0.62);
        body.closeSubpath();
        p.setBrush(color);
        p.drawPath(body);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(s * 0.38, s * 0.32, s * 0.32, s * 0.36), -55 * 16, 110 * 16);
        p.drawArc(QRectF(s * 0.36, s * 0.18, s * 0.50, s * 0.64), -55 * 16, 110 * 16);
        break;
    }
    case GlyphId::SpeakerMuted: {
        QPainterPath body;
        body.moveTo(s * 0.16, s * 0.38);
        body.lineTo(s * 0.32, s * 0.38);
        body.lineTo(s * 0.52, s * 0.20);
        body.lineTo(s * 0.52, s * 0.80);
        body.lineTo(s * 0.32, s * 0.62);
        body.lineTo(s * 0.16, s * 0.62);
        body.closeSubpath();
        p.setBrush(color);
        p.drawPath(body);
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(s * 0.64, s * 0.38), QPointF(s * 0.86, s * 0.62));
        p.drawLine(QPointF(s * 0.86, s * 0.38), QPointF(s * 0.64, s * 0.62));
        break;
    }
    case GlyphId::Mic:
    case GlyphId::MicMuted: {
        p.drawRoundedRect(QRectF(s * 0.36, s * 0.14, s * 0.28, s * 0.44), s * 0.14, s * 0.14);
        p.drawArc(QRectF(s * 0.24, s * 0.26, s * 0.52, s * 0.46), 180 * 16, 180 * 16);
        p.drawLine(QPointF(s * 0.50, s * 0.72), QPointF(s * 0.50, s * 0.88));
        p.drawLine(QPointF(s * 0.34, s * 0.88), QPointF(s * 0.66, s * 0.88));
        if (id == GlyphId::MicMuted) {
            p.drawLine(QPointF(s * 0.18, s * 0.18), QPointF(s * 0.82, s * 0.82));
        }
        break;
    }
    case GlyphId::Headset: {
        p.drawArc(QRectF(s * 0.18, s * 0.18, s * 0.64, s * 0.64), 0, 180 * 16);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(s * 0.14, s * 0.48, s * 0.16, s * 0.30), s * 0.06, s * 0.06);
        p.drawRoundedRect(QRectF(s * 0.70, s * 0.48, s * 0.16, s * 0.30), s * 0.06, s * 0.06);
        break;
    }
    case GlyphId::Play: {
        QPainterPath tri;
        tri.moveTo(s * 0.30, s * 0.18);
        tri.lineTo(s * 0.80, s * 0.50);
        tri.lineTo(s * 0.30, s * 0.82);
        tri.closeSubpath();
        p.setBrush(color);
        p.drawPath(tri);
        break;
    }
    case GlyphId::Pause: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(s * 0.26, s * 0.20, s * 0.17, s * 0.60), s * 0.04, s * 0.04);
        p.drawRoundedRect(QRectF(s * 0.57, s * 0.20, s * 0.17, s * 0.60), s * 0.04, s * 0.04);
        break;
    }
    case GlyphId::PrevTrack: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(s * 0.18, s * 0.22, s * 0.11, s * 0.56), s * 0.03, s * 0.03);
        QPainterPath tri;
        tri.moveTo(s * 0.80, s * 0.22);
        tri.lineTo(s * 0.34, s * 0.50);
        tri.lineTo(s * 0.80, s * 0.78);
        tri.closeSubpath();
        p.drawPath(tri);
        break;
    }
    case GlyphId::NextTrack: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(s * 0.71, s * 0.22, s * 0.11, s * 0.56), s * 0.03, s * 0.03);
        QPainterPath tri;
        tri.moveTo(s * 0.20, s * 0.22);
        tri.lineTo(s * 0.66, s * 0.50);
        tri.lineTo(s * 0.20, s * 0.78);
        tri.closeSubpath();
        p.drawPath(tri);
        break;
    }
    case GlyphId::Refresh: {
        p.drawArc(QRectF(s * 0.18, s * 0.18, s * 0.64, s * 0.64), 40 * 16, 285 * 16);
        QPainterPath arrow;
        arrow.moveTo(s * 0.72, s * 0.14);
        arrow.lineTo(s * 0.78, s * 0.34);
        arrow.lineTo(s * 0.58, s * 0.32);
        p.drawPath(arrow);
        break;
    }
    case GlyphId::Warning: {
        QPainterPath tri;
        tri.moveTo(s * 0.50, s * 0.16);
        tri.lineTo(s * 0.86, s * 0.82);
        tri.lineTo(s * 0.14, s * 0.82);
        tri.closeSubpath();
        p.drawPath(tri);
        p.drawLine(QPointF(s * 0.50, s * 0.38), QPointF(s * 0.50, s * 0.60));
        p.setBrush(color);
        p.drawEllipse(QPointF(s * 0.50, s * 0.71), s * 0.035, s * 0.035);
        break;
    }
    case GlyphId::CloseX: {
        p.drawLine(QPointF(s * 0.26, s * 0.26), QPointF(s * 0.74, s * 0.74));
        p.drawLine(QPointF(s * 0.74, s * 0.26), QPointF(s * 0.26, s * 0.74));
        break;
    }
    case GlyphId::InstallBox: {
        p.drawLine(QPointF(s * 0.50, s * 0.16), QPointF(s * 0.50, s * 0.64));
        QPainterPath arrow;
        arrow.moveTo(s * 0.30, s * 0.46);
        arrow.lineTo(s * 0.50, s * 0.66);
        arrow.lineTo(s * 0.70, s * 0.46);
        p.drawPath(arrow);
        p.drawLine(QPointF(s * 0.20, s * 0.80), QPointF(s * 0.80, s * 0.80));
        break;
    }
    case GlyphId::Keyboard: {
        p.drawRoundedRect(QRectF(s * 0.12, s * 0.28, s * 0.76, s * 0.46), s * 0.08, s * 0.08);
        p.drawLine(QPointF(s * 0.28, s * 0.60), QPointF(s * 0.72, s * 0.60));
        p.drawLine(QPointF(s * 0.26, s * 0.42), QPointF(s * 0.34, s * 0.42));
        p.drawLine(QPointF(s * 0.46, s * 0.42), QPointF(s * 0.54, s * 0.42));
        p.drawLine(QPointF(s * 0.66, s * 0.42), QPointF(s * 0.74, s * 0.42));
        break;
    }
    case GlyphId::Check: {
        QPainterPath path;
        path.moveTo(s * 0.20, s * 0.52);
        path.lineTo(s * 0.42, s * 0.74);
        path.lineTo(s * 0.80, s * 0.28);
        p.drawPath(path);
        break;
    }
    }
    return pm;
}

QIcon Icons::glyphIcon(GlyphId id, int size, const QColor& color) {
    return QIcon(renderGlyph(id, size, color));
}

QPixmap Icons::renderMixersIcon(bool masterMuted, bool micMuted, const QColor& accent, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double scale = size / 32.0;
    const QColor borderCol = masterMuted
        ? QColor(220, 68, 80, 235)
        : QColor(accent.red(), accent.green(), accent.blue(), 235);

    p.setBrush(QColor(22, 22, 26, 245));
    p.setPen(QPen(borderCol, 1.8 * scale));
    p.drawEllipse(QRectF(2.0 * scale, 2.0 * scale, size - 4.0 * scale, size - 4.0 * scale));

    QPen trackPen(QColor(145, 145, 160, 140), 2.0 * scale, Qt::SolidLine, Qt::RoundCap);
    QPen activePen(
        masterMuted ? QColor(130, 130, 142, 180) : QColor(accent.red(), accent.green(), accent.blue(), 255),
        2.0 * scale, Qt::SolidLine, Qt::RoundCap);
    QBrush knobBrush(masterMuted ? QColor(180, 175, 190) : QColor(255, 255, 255));

    const double xs[3] = { 10.0 * scale, 16.0 * scale, 22.0 * scale };
    const double ys[3] = { 13.0 * scale, 19.0 * scale, 15.0 * scale };
    const double r = 2.2 * scale;
    for (int i = 0; i < 3; ++i) {
        p.setPen(trackPen);
        p.drawLine(QPointF(xs[i], 8.0 * scale), QPointF(xs[i], 24.0 * scale));
        p.setPen(activePen);
        p.drawLine(QPointF(xs[i], ys[i]), QPointF(xs[i], 24.0 * scale));
        p.setPen(Qt::NoPen);
        p.setBrush(knobBrush);
        p.drawEllipse(QPointF(xs[i], ys[i]), r, r);
    }

    if (masterMuted) {
        p.setPen(QPen(QColor(248, 81, 73, 245), 2.4 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(7.0 * scale, 7.0 * scale), QPointF(25.0 * scale, 25.0 * scale));
    }

    if (micMuted) {
        p.setBrush(QColor(239, 68, 68, 255));
        p.setPen(QPen(QColor(18, 16, 26, 255), 1.5 * scale));
        p.drawEllipse(QRectF(20.0 * scale, 20.0 * scale, 10.0 * scale, 10.0 * scale));
    }

    return pm;
}

} // namespace Mixers
