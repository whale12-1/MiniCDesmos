/* plotview.h — холст графиков на QPainter (без Win32/GDI).
 *
 * Рисует сетку, оси, подписи делений, кривые ломаные, экстремумы и пересечения
 * прямо из модели Scene (scene/scene.h). Масштаб/перемещение меняют ViewState
 * и пересчитывают сцену (scene_compute), как в Win32-версии.
 */
#ifndef GRAPHER_QT_PLOTVIEW_H
#define GRAPHER_QT_PLOTVIEW_H

#include <QImage>
#include <QPointF>
#include <QWidget>

#include "scene/scene.h"

class PlotView : public QWidget {
    Q_OBJECT
public:
    explicit PlotView(QWidget *parent = nullptr);

    void setScene(Scene *scene, ViewState *vs, bool *viewValid);
    void setSelected(int index);
    int selected() const { return selected_; }
    void setDark(bool dark);
    bool dark() const { return dark_; }
    void setPiTicks(bool on) { pi_ = on; }
    void setShowExtrema(bool on) { extrema_ = on; }
    double lastMs() const { return ms_; }

    void resetView();
    void computeNow();
    void setBatchView(const View &v); /* область и размер без показа окна */
    QImage renderImage();

signals:
    void viewChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void paintScene(QPainter &p);
    void drawGrid(QPainter &p);
    void drawCurves(QPainter &p);
    void drawMarkers(QPainter &p);
    void drawHover(QPainter &p);

    Scene *scene_ = nullptr;
    ViewState *vs_ = nullptr;
    bool *viewValid_ = nullptr;
    int selected_ = -1;
    bool dark_ = false;
    bool pi_ = false;
    bool extrema_ = true;
    double ms_ = 0.0;

    bool dragging_ = false;
    QPoint last_;
    QPointF hover_;
    bool hasHover_ = false;
    int hoverGraph_ = -1;
    double dragSign_ = 1.0; /* пранк: перетаскивание «наоборот» */
};

#endif /* GRAPHER_QT_PLOTVIEW_H */
