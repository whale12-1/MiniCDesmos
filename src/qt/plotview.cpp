#include "plotview.h"

#include "highlighter.h"
#include "prank.h"

#include <QElapsedTimer>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QWheelEvent>

#include <cmath>

PlotView::PlotView(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
}

void PlotView::setScene(Scene *scene, ViewState *vs, bool *viewValid)
{
    scene_ = scene;
    vs_ = vs;
    viewValid_ = viewValid;
    update();
}

void PlotView::setSelected(int index)
{
    selected_ = index;
    update();
}

void PlotView::setDark(bool dark)
{
    dark_ = dark;
    update();
}

void PlotView::resetView()
{
    if (!vs_ || width() <= 0 || height() <= 0) return;
    vs_default(vs_, width(), height());
    if (viewValid_) *viewValid_ = true;
    computeNow();
}

void PlotView::computeNow()
{
    if (!scene_ || !vs_ || width() <= 0 || height() <= 0) return;
    if (viewValid_ && !*viewValid_) {
        vs_default(vs_, width(), height());
        *viewValid_ = true;
    }
    View v = vs_view(vs_, width(), height());
    scene_->pi_ticks = pi_ ? 1 : 0;
    scene_->show_extrema = extrema_ ? 1 : 0;
    QElapsedTimer t;
    t.start();
    scene_compute(scene_, &v, 96.0);
    ms_ = t.nsecsElapsed() / 1e6;
    update();
    emit viewChanged();
}

void PlotView::setBatchView(const View &v)
{
    if (!scene_) return;
    scene_->pi_ticks = pi_ ? 1 : 0;
    scene_->show_extrema = extrema_ ? 1 : 0;
    scene_compute(scene_, &v, 96.0);
}

QImage PlotView::renderImage()
{
    QImage img(qMax(1, width()), qMax(1, height()), QImage::Format_RGB32);
    QPainter p(&img);
    paintScene(p);
    return img;
}

void PlotView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    paintScene(p);
}

void PlotView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (scene_ && vs_ && viewValid_ && *viewValid_) computeNow();
}

void PlotView::wheelEvent(QWheelEvent *event)
{
    if (!vs_ || !scene_) return;
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0) return;
    /* Пранк меняет направление и «непредсказуемость» шага. */
    double f = std::pow(1.25, steps * prank::wheelDirection());
    if (prank::chaos()) f = std::pow(f, 0.4 + 1.2 * QRandomGenerator::global()->generateDouble());
    double fx = f, fy = f;
    if (event->modifiers() & Qt::ControlModifier) fy = 1.0;      /* только X */
    else if (event->modifiers() & Qt::ShiftModifier) fx = 1.0;   /* только Y */
    vs_zoom_at(vs_, width(), height(), event->position().x(), event->position().y(), fx, fy);
    computeNow();
    event->accept();
}

void PlotView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        last_ = event->pos();
        dragSign_ = (prank::chaos() && QRandomGenerator::global()->bounded(2)) ? -1.0 : 1.0;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void PlotView::mouseMoveEvent(QMouseEvent *event)
{
    if (dragging_ && vs_) {
        const QPoint d = event->pos() - last_;
        last_ = event->pos();
        vs_pan(vs_, dragSign_ * d.x(), dragSign_ * d.y());
        computeNow();
        return;
    }
    hover_ = event->position();
    hasHover_ = false;
    hoverGraph_ = -1;
    if (scene_) {
        const View &v = scene_->view;
        double best = 15.0;
        for (int g = 0; g < scene_->ng; g++) {
            const Graph &gr = scene_->g[g];
            if (!gr.style.visible) continue;
            for (int i = 0; i < gr.curve.n; i++) {
                const double dx = gr.curve.pts[i].x - hover_.x();
                const double dy = gr.curve.pts[i].y - hover_.y();
                const double d2 = dx * dx + dy * dy;
                if (d2 < best * best) {
                    best = std::sqrt(d2);
                    hasHover_ = true;
                    hoverGraph_ = g;
                }
            }
        }
        (void)v;
    }
    update();
}

void PlotView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        dragging_ = false;
        unsetCursor();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void PlotView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        resetView();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PlotView::leaveEvent(QEvent *event)
{
    hasHover_ = false;
    hoverGraph_ = -1;
    update();
    QWidget::leaveEvent(event);
}

/* ===================== отрисовка ===================== */

void PlotView::paintScene(QPainter &p)
{
    p.fillRect(rect(), dark_ ? QColor(0x14, 0x16, 0x1a) : QColor(0xff, 0xff, 0xff));
    if (!scene_) return;
    drawGrid(p);
    drawCurves(p);
    drawMarkers(p);
    if (hasHover_) drawHover(p);
}

void PlotView::drawGrid(QPainter &p)
{
    const View &v = scene_->view;
    if (!(v.xmax > v.xmin) || !(v.ymax > v.ymin) || v.w <= 0 || v.h <= 0) return;

    const QColor cMinor = dark_ ? QColor(0x22, 0x26, 0x2d) : QColor(0xf0, 0xf2, 0xf5);
    const QColor cMajor = dark_ ? QColor(0x2e, 0x34, 0x3d) : QColor(0xdd, 0xe2, 0xe9);
    const QColor cAxis = dark_ ? QColor(0xa7, 0xb0, 0xbe) : QColor(0x33, 0x41, 0x55);
    const QColor cLabel = dark_ ? QColor(0x8d, 0x97, 0xa6) : QColor(0x5b, 0x65, 0x76);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);

    /* вспомогательные линии (шаг Ticks.minor) */
    p.setPen(QPen(cMinor, 1));
    for (int a = 0; a < 2; a++) {
        const Ticks &t = a == 0 ? scene_->tx : scene_->ty;
        const bool vertical = a == 0;
        const double step = t.minor > 0 ? t.minor : t.step / 5.0;
        if (!(step > 0)) continue;
        const double lo = vertical ? v.xmin : v.ymin;
        const double hi = vertical ? v.xmax : v.ymax;
        const double pxPerUnit = vertical ? view_kx(&v) : view_ky(&v);
        if (step * pxPerUnit < 4.0) continue;
        const long long k0 = (long long)std::ceil(lo / step);
        const long long k1 = (long long)std::floor(hi / step);
        if (k1 - k0 > 4000) continue;
        for (long long k = k0; k <= k1; k++) {
            const double val = (double)k * step;
            if (vertical) {
                const int x = (int)std::lround(view_sx(&v, val));
                p.drawLine(x, 0, x, height() - 1);
            } else {
                const int y = (int)std::lround(view_sy(&v, val));
                p.drawLine(0, y, width() - 1, y);
            }
        }
    }

    /* основные линии (шаг Ticks.step) */
    p.setPen(QPen(cMajor, 1));
    for (long long k = scene_->tx.k0; k < scene_->tx.k0 + (long long)scene_->tx.count; k++) {
        const int x = (int)std::lround(view_sx(&v, (double)k * scene_->tx.step));
        if (x >= 0 && x < width()) p.drawLine(x, 0, x, height() - 1);
    }
    for (long long k = scene_->ty.k0; k < scene_->ty.k0 + (long long)scene_->ty.count; k++) {
        const int y = (int)std::lround(view_sy(&v, (double)k * scene_->ty.step));
        if (y >= 0 && y < height()) p.drawLine(0, y, width() - 1, y);
    }

    /* оси координат */
    const int ax = (int)std::lround(view_sx(&v, 0.0));
    const int ay = (int)std::lround(view_sy(&v, 0.0));
    p.setPen(QPen(cAxis, 1));
    if (ay >= 0 && ay < height()) p.drawLine(0, ay, width() - 1, ay);
    if (ax >= 0 && ax < width()) p.drawLine(ax, 0, ax, height() - 1);

    /* подписи делений */
    QFont f = font();
    f.setPointSizeF(8.0);
    p.setFont(f);
    p.setPen(cLabel);
    const QFontMetrics fm(f);
    const int labelY = qBound(14, ay + 14, height() - 3);
    int lastX = -1000;
    for (long long k = scene_->tx.k0; k < scene_->tx.k0 + (long long)scene_->tx.count; k++) {
        const double val = (double)k * scene_->tx.step;
        const int x = (int)std::lround(view_sx(&v, val));
        if (x < -20 || x > width() + 20 || x - lastX < 44) continue;
        char buf[64];
        if (scene_->tx.pnum > 0) fmt_tick_pi(k, &scene_->tx, buf, sizeof buf);
        else fmt_tick(val, &scene_->tx, v.xmin, v.xmax, buf, sizeof buf);
        const QString s = QString::fromUtf8(buf);
        p.drawText(x - fm.horizontalAdvance(s) / 2, labelY, s);
        lastX = x;
    }
    const int labelX = ax - 6;
    int lastY = 100000;
    for (long long k = scene_->ty.k0; k < scene_->ty.k0 + (long long)scene_->ty.count; k++) {
        const double val = (double)k * scene_->ty.step;
        const int y = (int)std::lround(view_sy(&v, val));
        if (y < 12 || y > height() - 2 || lastY - y < 16) continue;
        char buf[64];
        fmt_tick(val, &scene_->ty, v.ymin, v.ymax, buf, sizeof buf);
        const QString s = QString::fromUtf8(buf);
        int tx = labelX - fm.horizontalAdvance(s);
        if (tx < 2) tx = ax + 6; /* ось у левого края — подписи справа */
        p.drawText(tx, y + 4, s);
        lastY = y;
    }
    p.restore();
}

void PlotView::drawCurves(QPainter &p)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int g = 0; g < scene_->ng; g++) {
        const Graph &gr = scene_->g[g];
        if (!gr.style.visible) continue;
        const QColor c((int)((gr.style.color >> 16) & 0xFF), (int)((gr.style.color >> 8) & 0xFF),
                       (int)(gr.style.color & 0xFF));
        QPen pen(c, qMax(1.0, (double)gr.style.width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (g == selected_) pen.setWidthF(pen.widthF() + 1.0);
        p.setPen(pen);
        for (int s = 0; s < gr.curve.ns; s++) {
            const int len = ps_len(&gr.curve, s);
            if (len < 2) continue;
            QPolygonF poly;
            poly.reserve(len);
            for (int i = 0; i < len; i++) {
                const Pt &pt = gr.curve.pts[gr.curve.start[s] + i];
                poly << QPointF(pt.x, pt.y);
            }
            p.drawPolyline(poly);
        }
    }
    p.restore();
}

void PlotView::drawMarkers(QPainter &p)
{
    const View &v = scene_->view;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int g = 0; g < scene_->ng; g++) {
        const Graph &gr = scene_->g[g];
        if (!gr.style.visible) continue;
        /* пересечения с осями — кружки */
        p.setPen(QPen(QColor(0x64, 0x74, 0x8b), 1.4));
        p.setBrush(dark_ ? QColor(0x14, 0x16, 0x1a) : QColor(0xff, 0xff, 0xff));
        for (int i = 0; i < gr.nis; i++) {
            if (gr.is[i].kind == RK_SEGMENT) continue;
            const QPointF q(view_sx(&v, gr.is[i].x), view_sy(&v, gr.is[i].y));
            if (q.x() < -4 || q.y() < -4 || q.x() > width() + 4 || q.y() > height() + 4) continue;
            p.drawEllipse(q, 3.2, 3.2);
        }
        /* экстремумы — залитые точки */
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xdc, 0x26, 0x26));
        for (int i = 0; i < gr.nex; i++) {
            const QPointF q(view_sx(&v, gr.ex[i].x), view_sy(&v, gr.ex[i].y));
            if (q.x() < -4 || q.y() < -4 || q.x() > width() + 4 || q.y() > height() + 4) continue;
            p.drawEllipse(q, 3.0, 3.0);
        }
    }
    /* пересечения графиков друг с другом — двухцветные точки */
    p.setPen(QPen(QColor(0x94, 0x3d, 0x00), 1.6));
    p.setBrush(QColor(0xff, 0xff, 0xff));
    for (int i = 0; i < scene_->ncr; i++) {
        const QPointF q(view_sx(&v, scene_->cr[i].x), view_sy(&v, scene_->cr[i].y));
        if (q.x() < -4 || q.y() < -4 || q.x() > width() + 4 || q.y() > height() + 4) continue;
        p.drawEllipse(q, 3.4, 3.4);
    }
    p.restore();
}

void PlotView::drawHover(QPainter &p)
{
    const View &v = scene_->view;
    const double wx = view_wx(&v, hover_.x());
    const double wy = view_wy(&v, hover_.y());
    char bx[64], by[64];
    fmt_shortest(wx, bx, sizeof bx);
    fmt_shortest(wy, by, sizeof by);
    const QString text = QStringLiteral("x = %1    y = %2")
                             .arg(QString::fromUtf8(bx), QString::fromUtf8(by));

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(dark_ ? QColor(0x8d, 0x97, 0xa6) : QColor(0x64, 0x74, 0x8b), 1, Qt::DashLine));
    p.drawLine(QPointF(hover_.x(), 0), QPointF(hover_.x(), height()));
    p.drawLine(QPointF(0, hover_.y()), QPointF(width(), hover_.y()));

    QFont f = font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int tw = fm.horizontalAdvance(text) + 14;
    const int th = fm.height() + 8;
    int tx = (int)hover_.x() + 14;
    int ty = (int)hover_.y() - th - 12;
    if (tx + tw > width() - 4) tx = (int)hover_.x() - tw - 14;
    if (ty < 4) ty = (int)hover_.y() + 14;
    const QRectF box(tx, ty, tw, th);
    p.setPen(QPen(dark_ ? QColor(0x3a, 0x41, 0x4c) : QColor(0xd8, 0xde, 0xe7), 1));
    p.setBrush(dark_ ? QColor(0x1d, 0x21, 0x28) : QColor(0xff, 0xff, 0xff));
    p.drawRoundedRect(box, 5, 5);
    p.setPen(dark_ ? QColor(0xd7, 0xdc, 0xe3) : QColor(0x33, 0x41, 0x55));
    p.drawText(box.adjusted(7, 4, -7, -4), Qt::AlignLeft | Qt::AlignVCenter, text);
    p.restore();
}
