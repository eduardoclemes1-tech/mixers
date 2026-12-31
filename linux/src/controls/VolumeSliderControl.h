#pragma once

#include <QColor>
#include <QWidget>

namespace Mixers {

class VolumeSliderControl : public QWidget {
    Q_OBJECT
public:
    explicit VolumeSliderControl(QWidget* parent = nullptr);

    int value() const { return m_value; }
    void setValue(int value);

    bool isMuted() const { return m_muted; }
    void setMuted(bool muted);

    void applyColors(const QColor& accent,
                     const QColor& accentHover,
                     const QColor& trackUnfilled,
                     const QColor& trackMuted,
                     const QColor& thumbMuted);

    void setPeak(float peak, const QColor& color = QColor());

signals:
    void valueChanged(int value);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void updateFromX(double x);

    int m_value = 100;
    bool m_muted = false;
    float m_peak = 0.0f;
    bool m_hovered = false;
    bool m_dragging = false;

    QColor m_accent{ 0, 120, 212 };
    QColor m_accentHover{ 41, 146, 224 };
    QColor m_trackUnfilled{ 148, 148, 160, 120 };
    QColor m_trackMuted{ 118, 118, 130, 85 };
    QColor m_thumbMuted{ 118, 118, 130 };
    QColor m_peakColor{ 255, 255, 255 };
};

} // namespace Mixers
