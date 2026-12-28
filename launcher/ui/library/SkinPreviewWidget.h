// SPDX-License-Identifier: GPL-3.0-only

// pickle-perf: the skin preview drawn on the CPU. The OpenGL preview loaded the graphics driver into the launcher (about 35 MB of
// private memory that is never given back); this draws the same scene into a QImage instead.

#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QWidget>
#include <vector>

class SkinModel;

class SkinPreviewWidget : public QWidget {
   public:
    SkinPreviewWidget(const QColor& background, QWidget* parent = nullptr);
    ~SkinPreviewWidget() override;

    // same calls as the OpenGL window had
    void updateScene(SkinModel* skin);
    void updateCape(const QImage& cape);
    void setElytraVisible(bool visible);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

   private:
    struct Model;
    void render(const QSize& pixels);

    Model* m_model = nullptr;  // the boxes, built once

    QColor m_background;
    QImage m_skin;  // ARGB32, as the skin file reads (not flipped)
    QImage m_cape;
    bool m_slim = false;
    bool m_capeVisible = false;
    bool m_elytraVisible = false;

    QImage m_frame;  // the last frame, device pixels
    std::vector<float> m_depth;

    QPoint m_mousePosition;
    bool m_isMousePressed = false;
    float m_distance = 64;
    float m_yaw = 90;   // horizontal rotation angle
    float m_pitch = 0;  // vertical rotation angle
};
