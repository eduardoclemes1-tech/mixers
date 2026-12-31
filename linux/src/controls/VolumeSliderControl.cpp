#include "controls/VolumeSliderControl.h"

#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace Mixers {

VolumeSliderControl::VolumeSliderControl(QWidget* parent) : QWidget(parent) {
    setFixedHeight(28);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_TranslucentBackground);
}

void VolumeSliderControl::setValue(int value) {
    const int clamped = std::clamp(value, 0, 100);
    if (clamped != m_value) {
        m_value = clamped;
        update();
    }
}

void VolumeSliderControl::setMuted(bool muted) {
    if (muted != m_muted) {
        m_muted = muted;
        update();
    }
}

void VolumeSliderControl::applyColors(const QColor& accent,
                                      const QColor& accentHover,
                                      const QColor& trackUnfilled,
                                      const QColor& trackMuted,
                                      const QColor& thumbMuted) {
    m_accent = accent;
    m_accentHover = accentHover;
    m_trackUnfilled = trackUnfilled;
    m_trackMuted = trackMuted;
    m_thumbMuted = thumbMuted;
    update();
}

void VolumeSliderControl::setPeak(float peak, const QColor& color) {
    const float clamped = std::clamp(peak, 0.0f, 1.0f);
    const bool colorChanged = color.isValid() && color != m_peakColor;
    if (std::fabs(clamped - m_peak) < 0.014f && !colorChanged) return;

    m_peak = clamped;
    if (colorChanged) m_peakColor = color;
    update();
}

void VolumeSliderControl::paintEvent(QPaintEvent* /*event*/) {
    const double w = width();
    const double h = height();
    if (w < 16.0 || h < 8.0) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    constexpr double pad = 5.0;
    const double x0 = pad;
    const double x1 = w - pad;
    const double usable = std::max(1.0, x1 - x0);
    const double cy = h / 2.0;
    const double ratio = m_value / 100.0;
    const double kx = x0 + usable * ratio;

    // 1. Trilha base fina (2px)
    p.setBrush(m_muted ? m_trackMuted : m_trackUnfilled);
    p.drawRoundedRect(QRectF(x0, cy - 1.0, usable, 2.0), 1.0, 1.0);

    // 2. Trilha preenchida (volume)
    if (ratio > 0.0) {
        p.setBrush(m_muted ? m_thumbMuted : m_accent);
        p.drawRoundedRect(QRectF(x0, cy - 1.0, std::max(2.0, kx - x0), 2.0), 1.0, 1.0);
    }

    // 3. Medidor de áudio ao vivo sobreposto na própria trilha
    if (!m_muted && m_peak > 0.01f && ratio > 0.0) {
        const double peakWidth = usable * std::min(ratio, static_cast<double>(m_peak) * ratio);
        if (peakWidth > 2.0) {
            p.setBrush(m_peakColor);
            p.drawRoundedRect(QRectF(x0, cy - 1.2, peakWidth, 2.4), 1.2, 1.2);
        }
    }

    // 4. Pílula vertical slim (4x15px, expande no hover/drag)
    const double pillW = (m_hovered || m_dragging) ? 5.0 : 4.0;
    const double pillH = (m_hovered || m_dragging) ? 18.0 : 15.0;
    const QColor thumbCol = m_muted
        ? m_thumbMuted
        : ((m_hovered || m_dragging) ? m_accentHover : m_accent);

    p.setBrush(thumbCol);
    p.drawRoundedRect(QRectF(kx - pillW / 2.0, cy - pillH / 2.0, pillW, pillH), pillW / 2.0, pillW / 2.0);
}

void VolumeSliderControl::updateFromX(double x) {
    constexpr double pad = 5.0;
    const double usable = std::max(1.0, width() - 2.0 * pad);
    const double ratio = std::clamp((x - pad) / usable, 0.0, 1.0);
    const int newVal = static_cast<int>(std::lround(ratio * 100.0));
    if (newVal != m_value) {
        m_value = newVal;
        update();
        emit valueChanged(newVal);
    }
}

void VolumeSliderControl::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        grabMouse();
        updateFromX(event->position().x());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void VolumeSliderControl::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging) {
        updateFromX(event->position().x());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void VolumeSliderControl::mouseReleaseEvent(QMouseEvent* event) {
    if (m_dragging && event->button() == Qt::LeftButton) {
        m_dragging = false;
        releaseMouse();
        update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void VolumeSliderControl::enterEvent(QEnterEvent* event) {
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void VolumeSliderControl::leaveEvent(QEvent* event) {
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}

void VolumeSliderControl::wheelEvent(QWheelEvent* event) {
    const int dy = event->angleDelta().y();
    if (dy != 0) {
        const int delta = dy > 0 ? 4 : -4;
        const int next = std::clamp(m_value + delta, 0, 100);
        if (next != m_value) {
            m_value = next;
            update();
            emit valueChanged(next);
        }
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

} // namespace Mixers
