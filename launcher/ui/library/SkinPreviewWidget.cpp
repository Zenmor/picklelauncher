// SPDX-License-Identifier: GPL-3.0-only

// pickle-perf: see the header. The scene is the one of launcher/ui/dialogs/skins/draw/Scene.cpp: the same boxes, camera, projection,
// nearest sampling, alpha cut (below 0.1), depth test (less) and blending (source alpha). The cube and texture coordinate tables
// come from BoxGeometry.cpp (Prism Launcher, Trial97).

#include "SkinPreviewWidget.h"

#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtMath>
#include <algorithm>
#include <array>
#include <cmath>

#include "minecraft/skins/SkinModel.h"

namespace {

// the unit cube: one quad per face, in the order front (+z), right (+x), back (-z), left (-x), bottom (-y), top (+y); each quad is a
// triangle strip (0, 1, 2, 3)
const QVector3D kCube[24] = {
    { -0.5f, -0.5f, 0.5f },  { 0.5f, -0.5f, 0.5f },   { -0.5f, 0.5f, 0.5f },  { 0.5f, 0.5f, 0.5f },    // front
    { 0.5f, -0.5f, 0.5f },   { 0.5f, -0.5f, -0.5f },  { 0.5f, 0.5f, 0.5f },   { 0.5f, 0.5f, -0.5f },   // right
    { 0.5f, -0.5f, -0.5f },  { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, -0.5f },  { -0.5f, 0.5f, -0.5f },  // back
    { -0.5f, -0.5f, -0.5f }, { -0.5f, -0.5f, 0.5f },  { -0.5f, 0.5f, -0.5f }, { -0.5f, 0.5f, 0.5f },   // left
    { -0.5f, -0.5f, -0.5f }, { 0.5f, -0.5f, -0.5f },  { -0.5f, -0.5f, 0.5f }, { 0.5f, -0.5f, 0.5f },   // bottom
    { -0.5f, 0.5f, 0.5f },   { 0.5f, 0.5f, 0.5f },    { -0.5f, 0.5f, -0.5f }, { 0.5f, 0.5f, -0.5f },   // top
};

struct Box {
    std::array<QVector3D, 24> position;  // placed and sized, before the model matrix
    std::array<QVector2D, 24> uv;
    QMatrix4x4 model;
};

Box makeBox(const QVector3D& size, const QVector3D& at, QPoint uv, const QVector3D& dim, QSize texture = { 64, 64 })
{
    Box box;
    QMatrix4x4 place;
    place.translate(at);
    place.scale(size);
    for (int i = 0; i < 24; ++i)
        box.position[i] = place.map(kCube[i]);

    const float tw = static_cast<float>(texture.width());
    const float th = static_cast<float>(texture.height());
    const float u = static_cast<float>(uv.x());
    const float v = static_cast<float>(uv.y());
    const float w = dim.x();
    const float h = dim.y();
    const float d = dim.z();
    using Quad = std::array<QVector2D, 4>;
    auto face = [tw, th](float x1, float y1, float x2, float y2) -> Quad {
        return { QVector2D(x1 / tw, 1.0f - y2 / th), QVector2D(x2 / tw, 1.0f - y2 / th), QVector2D(x2 / tw, 1.0f - y1 / th),
                 QVector2D(x1 / tw, 1.0f - y1 / th) };
    };
    const Quad top = face(u + d, v, u + w + d, v + d);
    const Quad bottom = face(u + w + d, v, u + w * 2 + d, v + d);
    const Quad left = face(u, v + d, u + d, v + d + h);
    const Quad front = face(u + d, v + d, u + w + d, v + d + h);
    const Quad right = face(u + w + d, v + d, u + w + d * 2, v + h + d);
    const Quad back = face(u + w + d * 2, v + d, u + w * 2 + d * 2, v + h + d);

    static constexpr int order[4] = { 0, 1, 3, 2 };
    static constexpr int orderBottom[4] = { 3, 2, 0, 1 };
    const std::array<const Quad*, 6> faces = { &front, &right, &back, &left, &bottom, &top };
    for (int f = 0; f < 6; ++f)
        for (int i = 0; i < 4; ++i)
            box.uv[static_cast<size_t>(f * 4 + i)] =
                (*faces[static_cast<size_t>(f)])[static_cast<size_t>((f == 4 ? orderBottom : order)[i])];
    return box;
}

// a vertex after the vertex shader (clip space; z is flipped back to the usual range like vshader_skin_model.glsl does)
struct ClipVertex {
    float x, y, z, w;
    float u, v;
};

// a vertex on the screen: 24.8 fixed point pixels (y down), so the edge tests are exact and shared edges never leave a gap or paint twice
struct ScreenVertex {
    qint64 x, y;
    float ndcZ;
    float invW;
    float uOverW, vOverW;
};

struct Target {
    QImage* frame;
    float* depth;
    int width;
    int height;
    const QImage* texture;
};

ClipVertex lerp(const ClipVertex& a, const ClipVertex& b, float t)
{
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
             a.w + (b.w - a.w) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t };
}

ScreenVertex project(const ClipVertex& v, int width, int height)
{
    const float invW = 1.0f / v.w;
    const float sx = (v.x * invW * 0.5f + 0.5f) * static_cast<float>(width);
    const float sy = (0.5f - v.y * invW * 0.5f) * static_cast<float>(height);
    return {
        qRound64(static_cast<double>(sx) * 256.0), qRound64(static_cast<double>(sy) * 256.0), v.z * invW, invW, v.u * invW, v.v * invW
    };
}

qint64 edge(const ScreenVertex& a, const ScreenVertex& b, qint64 px, qint64 py)
{
    return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
}

// top and left edges own the pixels centered exactly on them (the triangle is clockwise on the screen here)
bool topLeft(const ScreenVertex& a, const ScreenVertex& b)
{
    const qint64 dx = b.x - a.x;
    const qint64 dy = b.y - a.y;
    return dy < 0 || (dy == 0 && dx > 0);
}

void rasterize(const Target& t, ScreenVertex a, ScreenVertex b, ScreenVertex c)
{
    qint64 area = edge(a, b, c.x, c.y);
    if (area == 0)
        return;
    if (area < 0) {  // both faces are drawn (no culling)
        std::swap(b, c);
        area = -area;
    }
    const float invArea = 1.0f / static_cast<float>(area);
    const bool tl0 = topLeft(b, c);
    const bool tl1 = topLeft(c, a);
    const bool tl2 = topLeft(a, b);

    const int minX = std::max(0, static_cast<int>(std::min({ a.x, b.x, c.x }) >> 8));
    const int maxX = std::min(t.width - 1, static_cast<int>((std::max({ a.x, b.x, c.x }) + 255) >> 8));
    const int minY = std::max(0, static_cast<int>(std::min({ a.y, b.y, c.y }) >> 8));
    const int maxY = std::min(t.height - 1, static_cast<int>((std::max({ a.y, b.y, c.y }) + 255) >> 8));

    const int texW = t.texture->width();
    const int texH = t.texture->height();

    for (int y = minY; y <= maxY; ++y) {
        const qint64 py = (static_cast<qint64>(y) << 8) + 128;
        auto* line = reinterpret_cast<QRgb*>(t.frame->scanLine(y));
        float* depthLine = t.depth + static_cast<size_t>(y) * static_cast<size_t>(t.width);
        for (int x = minX; x <= maxX; ++x) {
            const qint64 px = (static_cast<qint64>(x) << 8) + 128;
            const qint64 e0 = edge(b, c, px, py);
            const qint64 e1 = edge(c, a, px, py);
            const qint64 e2 = edge(a, b, px, py);
            if (!(e0 > 0 || (e0 == 0 && tl0)) || !(e1 > 0 || (e1 == 0 && tl1)) || !(e2 > 0 || (e2 == 0 && tl2)))
                continue;

            const float l0 = static_cast<float>(e0) * invArea;
            const float l1 = static_cast<float>(e1) * invArea;
            const float l2 = static_cast<float>(e2) * invArea;

            const float depth = (l0 * a.ndcZ + l1 * b.ndcZ + l2 * c.ndcZ) * 0.5f + 0.5f;
            if (!(depth < depthLine[x]))
                continue;

            const float invW = l0 * a.invW + l1 * b.invW + l2 * c.invW;
            const float u = (l0 * a.uOverW + l1 * b.uOverW + l2 * c.uOverW) / invW;
            const float v = (l0 * a.vOverW + l1 * b.vOverW + l2 * c.vOverW) / invW;

            // nearest sampling; the GL texture was the image flipped upside down, so v counts from the bottom row
            // a pixel centre exactly on a texel boundary (the model's middle column in the front view) takes the left texel, as the GPU does
            const int tx = std::clamp(static_cast<int>(std::floor(u * static_cast<float>(texW) - 1e-5f)), 0, texW - 1);
            const int ty = texH - 1 - std::clamp(static_cast<int>(std::floor(v * static_cast<float>(texH))), 0, texH - 1);
            const QRgb texel = reinterpret_cast<const QRgb*>(t.texture->constScanLine(ty))[tx];
            const int alpha = qAlpha(texel);
            if (static_cast<float>(alpha) / 255.0f < 0.1f)  // the fragment shader discards these
                continue;

            depthLine[x] = depth;
            if (alpha == 255) {
                line[x] = texel;
                continue;
            }
            const float sa = static_cast<float>(alpha) / 255.0f;
            const QRgb dst = line[x];
            auto mix = [sa](int src, int dstC) {
                return static_cast<int>(static_cast<float>(src) * sa + static_cast<float>(dstC) * (1.0f - sa) + 0.5f);
            };
            line[x] = qRgb(mix(qRed(texel), qRed(dst)), mix(qGreen(texel), qGreen(dst)), mix(qBlue(texel), qBlue(dst)));
        }
    }
}

// the part of the triangle in front of the near plane (z + w >= 0), as the GL pipeline clips it, then drawn
void drawTriangle(const Target& t, const ClipVertex& a, const ClipVertex& b, const ClipVertex& c)
{
    const ClipVertex in[3] = { a, b, c };
    ClipVertex out[4];
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        const ClipVertex& p = in[i];
        const ClipVertex& q = in[(i + 1) % 3];
        const float dp = p.z + p.w;
        const float dq = q.z + q.w;
        if (dp >= 0.0f)
            out[n++] = p;
        if ((dp >= 0.0f) != (dq >= 0.0f))
            out[n++] = lerp(p, q, dp / (dp - dq));
    }
    if (n < 3)
        return;
    const ScreenVertex first = project(out[0], t.width, t.height);
    for (int i = 1; i + 1 < n; ++i)
        rasterize(t, first, project(out[i], t.width, t.height), project(out[i + 1], t.width, t.height));
}

void drawBox(const Target& t, const Box& box, const QMatrix4x4& viewProjection)
{
    const QMatrix4x4 m = viewProjection * box.model;
    ClipVertex cv[24];
    for (size_t i = 0; i < 24; ++i) {
        const QVector4D c = m * QVector4D(box.position[i], 1.0f);
        cv[i] = { c.x(), c.y(), c.w() - c.z(), c.w(), box.uv[i].x(), box.uv[i].y() };
    }
    for (int f = 0; f < 6; ++f) {
        const ClipVertex* q = cv + f * 4;
        drawTriangle(t, q[0], q[1], q[2]);
        drawTriangle(t, q[2], q[1], q[3]);
    }
}

}  // namespace

struct SkinPreviewWidget::Model {
    std::vector<Box> body, bodyOverlay, normalArms, normalArmsOverlay, slimArms, slimArmsOverlay, elytra;
    Box cape;

    Model()
    {
        body = { makeBox({ 8, 8, 8 }, { 0, 4, 0 }, { 0, 0 }, { 8, 8, 8 }),                 // head
                 makeBox({ 8, 12, 4 }, { 0, -6, 0 }, { 16, 16 }, { 8, 12, 4 }),            // body
                 makeBox({ 4, 12, 4 }, { -1.9f, -18, -0.1f }, { 0, 16 }, { 4, 12, 4 }),    // right leg
                 makeBox({ 4, 12, 4 }, { 1.9f, -18, -0.1f }, { 16, 48 }, { 4, 12, 4 }) };  // left leg
        bodyOverlay = { makeBox({ 9, 9, 9 }, { 0, 4, 0 }, { 32, 0 }, { 8, 8, 8 }),
                        makeBox({ 8.5f, 12.5f, 4.5f }, { 0, -6, 0 }, { 16, 32 }, { 8, 12, 4 }),
                        makeBox({ 4.5f, 12.5f, 4.5f }, { -1.9f, -18, -0.1f }, { 0, 32 }, { 4, 12, 4 }),
                        makeBox({ 4.5f, 12.5f, 4.5f }, { 1.9f, -18, -0.1f }, { 0, 48 }, { 4, 12, 4 }) };
        normalArms = { makeBox({ 4, 12, 4 }, { -6, -6, 0 }, { 40, 16 }, { 4, 12, 4 }),
                       makeBox({ 4, 12, 4 }, { 6, -6, 0 }, { 32, 48 }, { 4, 12, 4 }) };
        normalArmsOverlay = { makeBox({ 4.5f, 12.5f, 4.5f }, { -6, -6, 0 }, { 40, 32 }, { 4, 12, 4 }),
                              makeBox({ 4.5f, 12.5f, 4.5f }, { 6, -6, 0 }, { 48, 48 }, { 4, 12, 4 }) };
        slimArms = { makeBox({ 3, 12, 4 }, { -5.5f, -6, 0 }, { 40, 16 }, { 3, 12, 4 }),
                     makeBox({ 3, 12, 4 }, { 5.5f, -6, 0 }, { 32, 48 }, { 3, 12, 4 }) };
        slimArmsOverlay = { makeBox({ 3.5f, 12.5f, 4.5f }, { -5.5f, -6, 0 }, { 40, 32 }, { 3, 12, 4 }),
                            makeBox({ 3.5f, 12.5f, 4.5f }, { 5.5f, -6, 0 }, { 48, 48 }, { 3, 12, 4 }) };

        const QSize capeTexture(64, 32);
        cape = makeBox({ 10, 16, 1 }, { 0, -8, 2.5f }, { 0, 0 }, { 10, 16, 1 }, capeTexture);
        cape.model.rotate(10.8f, QVector3D(1, 0, 0));
        cape.model.rotate(180, QVector3D(0, 1, 0));

        Box leftWing = makeBox({ 12, 22, 4 }, { 0, -13, -2 }, { 22, 0 }, { 10, 20, 2 }, capeTexture);
        leftWing.model.rotate(15, QVector3D(1, 0, 0));
        leftWing.model.rotate(15, QVector3D(0, 0, 1));
        leftWing.model.rotate(1, QVector3D(1, 0, 0));
        Box rightWing = makeBox({ 12, 22, 4 }, { 0, -13, -2 }, { 22, 0 }, { 10, 20, 2 }, capeTexture);
        rightWing.model.scale(QVector3D(-1, 1, 1));
        rightWing.model.rotate(15, QVector3D(1, 0, 0));
        rightWing.model.rotate(15, QVector3D(0, 0, 1));
        rightWing.model.rotate(1, QVector3D(1, 0, 0));
        elytra = { leftWing, rightWing };
    }
};

SkinPreviewWidget::SkinPreviewWidget(const QColor& background, QWidget* parent)
    : QWidget(parent), m_model(new Model), m_background(background)
{
    setAttribute(Qt::WA_OpaquePaintEvent);  // every pixel is painted
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

SkinPreviewWidget::~SkinPreviewWidget()
{
    delete m_model;
}

void SkinPreviewWidget::updateScene(SkinModel* skin)
{
    if (!skin)
        return;
    m_slim = skin->getModel() == SkinModel::SLIM;
    m_skin = skin->getTexture().convertToFormat(QImage::Format_ARGB32);
    update();
}

void SkinPreviewWidget::updateCape(const QImage& cape)
{
    m_capeVisible = !cape.isNull();
    m_cape = cape.convertToFormat(QImage::Format_ARGB32);
    update();
}

void SkinPreviewWidget::setElytraVisible(bool visible)
{
    m_elytraVisible = visible;
    update();
}

void SkinPreviewWidget::render(const QSize& pixels)
{
    if (m_frame.size() != pixels) {
        m_frame = QImage(pixels, QImage::Format_RGB32);
        m_depth.assign(static_cast<size_t>(pixels.width()) * static_cast<size_t>(pixels.height()), 1.0f);
    } else {
        std::fill(m_depth.begin(), m_depth.end(), 1.0f);
    }
    m_frame.fill(m_background.rgb());
    if (m_skin.isNull())
        return;

    // the camera of SkinOpenGLWindow::paintGL and the reverse z projection of its resizeGL
    const float aspect = static_cast<float>(width()) / static_cast<float>(height() ? height() : 1);
    const float zNear = 15.0f;
    const float radians = qDegreesToRadians(45.0f / 2.0f);
    const float cotan = std::cos(radians) / std::sin(radians);
    QMatrix4x4 projection;
    projection.setToIdentity();
    projection(0, 0) = cotan / aspect;
    projection(1, 1) = cotan;
    projection(2, 2) = 0.0f;
    projection(3, 2) = -1.0f;
    projection(2, 3) = zNear;
    projection(3, 3) = 0.0f;

    const float yawRad = qDegreesToRadians(m_yaw);
    const float pitchRad = qDegreesToRadians(m_pitch);
    QMatrix4x4 view;
    view.lookAt(
        QVector3D(m_distance * qCos(pitchRad) * qCos(yawRad), m_distance * qSin(pitchRad) - 8, m_distance * qCos(pitchRad) * qSin(yawRad)),
        QVector3D(0, -8, 0), QVector3D(0, 1, 0));
    const QMatrix4x4 viewProjection = projection * view;

    Target target{ &m_frame, m_depth.data(), pixels.width(), pixels.height(), &m_skin };
    const Model& model = *m_model;
    for (const auto* boxes : { &model.body, m_slim ? &model.slimArms : &model.normalArms, &model.bodyOverlay,
                               m_slim ? &model.slimArmsOverlay : &model.normalArmsOverlay })
        for (const Box& box : *boxes)
            drawBox(target, box, viewProjection);

    if (m_capeVisible) {
        target.texture = &m_cape;
        if (m_elytraVisible) {
            for (const Box& box : model.elytra)
                drawBox(target, box, viewProjection);
        } else {
            drawBox(target, model.cape, viewProjection);
        }
    }
}

void SkinPreviewWidget::paintEvent(QPaintEvent*)
{
    const qreal dpr = devicePixelRatioF();
    const QSize pixels(qRound(width() * dpr), qRound(height() * dpr));
    if (pixels.isEmpty())
        return;
    render(pixels);
    m_frame.setDevicePixelRatio(dpr);
    QPainter painter(this);
    painter.drawImage(0, 0, m_frame);
}

void SkinPreviewWidget::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_frame = QImage();  // the buffers are only needed while it is shown
    std::vector<float>().swap(m_depth);
}

void SkinPreviewWidget::mousePressEvent(QMouseEvent* event)
{
    m_mousePosition = event->pos();
    m_isMousePressed = true;
}

void SkinPreviewWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        m_isMousePressed = false;
        return;
    }
    if (!m_isMousePressed)
        return;
    const int dx = static_cast<int>(event->position().x()) - m_mousePosition.x();
    const int dy = static_cast<int>(event->position().y()) - m_mousePosition.y();
    m_yaw += static_cast<float>(dx) * 0.5f;
    m_pitch += static_cast<float>(dy) * 0.5f;
    if (m_yaw > 360.0f)
        m_yaw -= 360.0f;
    else if (m_yaw < 0.0f)
        m_yaw += 360.0f;
    m_mousePosition = event->pos();
    update();
}

void SkinPreviewWidget::mouseReleaseEvent(QMouseEvent*)
{
    m_isMousePressed = false;
}

void SkinPreviewWidget::wheelEvent(QWheelEvent* event)
{
    m_distance -= static_cast<float>(event->angleDelta().y()) * 0.01f;
    m_distance = qMax(16.0f, m_distance);
    update();
}
