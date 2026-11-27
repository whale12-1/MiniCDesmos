/* mainwindow.h — главное окно Qt-версии Grapher.
 *
 * Интерфейс полностью на Qt Widgets: QPlainTextEdit с подсветкой, списки
 * графиков и ошибок, холст PlotView, меню/панель инструментов, экспорт SVG/PNG.
 * Расчёт и модель — общее ядро (expr/numeric/scene), как у Win32-версии.
 */
#ifndef GRAPHER_QT_MAINWINDOW_H
#define GRAPHER_QT_MAINWINDOW_H

#include <QMainWindow>
#include <QRectF>
#include <QSize>
#include <QString>

#include "scene/scene.h"

class QAction;
class QCloseEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QTimer;
class QToolBar;
class QToolButton;
class ExprHighlighter;
class PlotView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void setEditorText(const QString &text);
    QString editorText() const;
    void loadTextFile(const QString &path);
    bool buildDocument();

    bool exportSvg(const QString &path, int only = -1);
    bool exportPng(const QString &path);

    /* Пакетный режим без показа окна: --input/--view/--size/--svg/--png. */
    bool batchPlot(const QString &text, const QRectF &view, const QSize &size, bool pi);

    Scene *scene() { return &scene_; }
    PlotView *plot() { return plot_; }
    void setNoIni(bool noIni) { noIni_ = noIni; }

public slots:
    void setDarkTheme(bool dark);
    void panic();
    void onChaos();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onTextChanged();
    void onBuild();
    void onGraphChanged(QListWidgetItem *item);
    void onGraphDoubleClicked(QListWidgetItem *item);
    void onErrorActivated(QListWidgetItem *item);
    void onWidthDec();
    void onWidthInc();
    void onOpen();
    void onSaveText();
    void onExportSvg();
    void onExportPng();
    void onViewChanged();

private:
    void createActions();
    void createMenus();
    void createToolbar();
    void createLayout();
    void ensureStyles(int n);
    void updateGraphList();
    void updateErrors();
    void updateWidthLabel();
    void applyTheme();
    void stepWidth(int dir);

    Scene scene_{};
    bool sceneReady_ = false;
    ViewState vs_{};
    bool vsValid_ = false;
    int selected_ = -1;
    GraphStyle styles_[256]{};
    int nStyles_ = 0;

    QPlainTextEdit *editor_ = nullptr;
    PlotView *plot_ = nullptr;
    QListWidget *graphs_ = nullptr;
    QListWidget *errors_ = nullptr;
    QLabel *widthLabel_ = nullptr;
    QLabel *statusCalc_ = nullptr;
    QToolButton *btnBuild_ = nullptr;
    QToolBar *toolbar_ = nullptr;
    ExprHighlighter *highlighter_ = nullptr;
    QTimer *autoTimer_ = nullptr;
    QTimer *chaosTimer_ = nullptr;

    QAction *actBuild_ = nullptr;
    QAction *actOpen_ = nullptr;
    QAction *actSaveText_ = nullptr;
    QAction *actSvg_ = nullptr;
    QAction *actPng_ = nullptr;
    QAction *actQuit_ = nullptr;
    QAction *actReset_ = nullptr;
    QAction *actZoomIn_ = nullptr;
    QAction *actZoomOut_ = nullptr;
    QAction *actDark_ = nullptr;
    QAction *actPi_ = nullptr;
    QAction *actExtrema_ = nullptr;
    QAction *actAbout_ = nullptr;

    bool dark_ = false;
    bool updating_ = false;
    bool noIni_ = false;
    bool prankOn_ = false;
    bool batch_ = false; /* пакетный режим: не пересчитывать вид перед экспортом */
    QString currentFile_;
    QString lastDir_;
};

#endif /* GRAPHER_QT_MAINWINDOW_H */
