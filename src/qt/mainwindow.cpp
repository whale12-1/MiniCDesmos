#include "mainwindow.h"

#include "highlighter.h"
#include "plotview.h"
#include "prank.h"

#include "output/png.h"
#include "output/svg.h"

#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <QRandomGenerator>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

const char *kDefaultText =
    "# Пример: по одной функции или уравнению в строке\n"
    "y = sin(x)\n"
    "y = x^2/4 - 2\n"
    "f(x) = 3exp(-x^2/4)·cos(3x)\n"
    "x^2 + y^2 = 16\n";

QString normalTitle() { return QStringLiteral("Графики функций — проект М3О-211БВ-25 (Qt)"); }

/* Смещение в байтах UTF-8 -> позиция в QString (UTF-16). */
int byteToChar(const QByteArray &utf8, int bytePos)
{
    if (bytePos <= 0) return 0;
    if (bytePos > utf8.size()) bytePos = utf8.size();
    return QString::fromUtf8(utf8.constData(), bytePos).size();
}

const wchar_t *wpath(const QString &path) { return reinterpret_cast<const wchar_t *>(path.utf16()); }

QString settingsPath() { return QCoreApplication::applicationDirPath() + QStringLiteral("/grapher-qt.ini"); }

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    scene_init(&scene_);
    setWindowTitle(normalTitle());
    resize(1360, 860);

    createLayout();
    createActions();
    createMenus();
    createToolbar();

    statusCalc_ = new QLabel(this);
    statusBar()->addPermanentWidget(statusCalc_);
    statusBar()->showMessage(QStringLiteral("Готово"));

    autoTimer_ = new QTimer(this);
    autoTimer_->setSingleShot(true);
    autoTimer_->setInterval(400);
    connect(autoTimer_, &QTimer::timeout, this, &MainWindow::onBuild);

    chaosTimer_ = new QTimer(this);
    chaosTimer_->setInterval(2400);
    connect(chaosTimer_, &QTimer::timeout, this, &MainWindow::onChaos);

    QSettings s(settingsPath(), QSettings::IniFormat);
    const QByteArray geo = s.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geo.isEmpty()) restoreGeometry(geo);
    dark_ = s.value(QStringLiteral("view/dark"), false).toBool();
    const bool pi = s.value(QStringLiteral("view/pi"), false).toBool();
    const bool extrema = s.value(QStringLiteral("view/extrema"), true).toBool();
    const QString text = s.value(QStringLiteral("editor/text")).toString();
    actDark_->setChecked(dark_);
    actPi_->setChecked(pi);
    actExtrema_->setChecked(extrema);
    plot_->setPiTicks(pi);
    plot_->setShowExtrema(extrema);
    applyTheme();
    setEditorText(text.isEmpty() ? QString::fromUtf8(kDefaultText) : text);

    /* Режим «начальник» не меняет интерфейс: только поведение. */
    prankOn_ = prank::enabled();
    if (prankOn_) chaosTimer_->start();
}

MainWindow::~MainWindow()
{
    chaosTimer_->stop();
    scene_free(&scene_);
}

void MainWindow::createLayout()
{
    auto *split = new QSplitter(Qt::Horizontal, this);
    auto *left = new QWidget(split);
    auto *v = new QVBoxLayout(left);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(6);

    editor_ = new QPlainTextEdit(left);
    editor_->setPlaceholderText(QStringLiteral("y = sin(x)\nx^2 + y^2 = 16\na = 2"));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(10.5);
    editor_->setFont(mono);
    v->addWidget(editor_, 4);

    v->addWidget(new QLabel(QStringLiteral("Графики: флажок — видимость, двойной щелчок — цвет"), left));
    graphs_ = new QListWidget(left);
    graphs_->setUniformItemSizes(true);
    v->addWidget(graphs_, 2);

    auto *widthRow = new QWidget(left);
    auto *wh = new QHBoxLayout(widthRow);
    wh->setContentsMargins(0, 0, 0, 0);
    auto *dec = new QToolButton(widthRow);
    dec->setText(QStringLiteral("−"));
    dec->setToolTip(QStringLiteral("Толщина линии: меньше"));
    auto *inc = new QToolButton(widthRow);
    inc->setText(QStringLiteral("+"));
    inc->setToolTip(QStringLiteral("Толщина линии: больше"));
    widthLabel_ = new QLabel(QStringLiteral("2.0 px"), widthRow);
    widthLabel_->setMinimumWidth(52);
    widthLabel_->setAlignment(Qt::AlignCenter);
    wh->addWidget(dec);
    wh->addWidget(widthLabel_, 1);
    wh->addWidget(inc);
    v->addWidget(widthRow);
    connect(dec, &QToolButton::clicked, this, &MainWindow::onWidthDec);
    connect(inc, &QToolButton::clicked, this, &MainWindow::onWidthInc);

    v->addWidget(new QLabel(QStringLiteral("Ошибки ввода (двойной щелчок — перейти к строке)"), left));
    errors_ = new QListWidget(left);
    v->addWidget(errors_, 2);

    plot_ = new PlotView(split);
    plot_->setScene(&scene_, &vs_, &vsValid_);

    split->addWidget(left);
    split->addWidget(plot_);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({430, 930});
    left->setMinimumWidth(300);
    setCentralWidget(split);

    highlighter_ = new ExprHighlighter(editor_->document());

    connect(editor_, &QPlainTextEdit::textChanged, this, &MainWindow::onTextChanged);
    connect(graphs_, &QListWidget::itemChanged, this, &MainWindow::onGraphChanged);
    connect(graphs_, &QListWidget::itemDoubleClicked, this, &MainWindow::onGraphDoubleClicked);
    connect(graphs_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (updating_) return;
        selected_ = row;
        plot_->setSelected(row);
        updateWidthLabel();
    });
    connect(errors_, &QListWidget::itemDoubleClicked, this, &MainWindow::onErrorActivated);
    connect(plot_, &PlotView::viewChanged, this, &MainWindow::onViewChanged);
}

void MainWindow::createActions()
{
    actBuild_ = new QAction(QStringLiteral("Построить"), this);
    actBuild_->setShortcuts({QKeySequence(Qt::Key_F5), QKeySequence(Qt::CTRL | Qt::Key_Return)});
    actBuild_->setToolTip(QStringLiteral("Пересчитать графики (F5, Ctrl+Enter)"));
    connect(actBuild_, &QAction::triggered, this, &MainWindow::onBuild);

    actOpen_ = new QAction(QStringLiteral("Открыть…"), this);
    actOpen_->setShortcut(QKeySequence::Open);
    connect(actOpen_, &QAction::triggered, this, &MainWindow::onOpen);

    actSaveText_ = new QAction(QStringLiteral("Сохранить текст…"), this);
    actSaveText_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(actSaveText_, &QAction::triggered, this, &MainWindow::onSaveText);

    actSvg_ = new QAction(QStringLiteral("Экспорт SVG…"), this);
    actSvg_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    connect(actSvg_, &QAction::triggered, this, &MainWindow::onExportSvg);

    actPng_ = new QAction(QStringLiteral("Экспорт PNG…"), this);
    actPng_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    connect(actPng_, &QAction::triggered, this, &MainWindow::onExportPng);

    actQuit_ = new QAction(QStringLiteral("Выход"), this);
    actQuit_->setShortcut(QKeySequence::Quit);
    connect(actQuit_, &QAction::triggered, this, &QWidget::close);

    actReset_ = new QAction(QStringLiteral("Сбросить вид"), this);
    actReset_->setShortcuts({QKeySequence(Qt::Key_Home), QKeySequence(Qt::CTRL | Qt::Key_0)});
    connect(actReset_, &QAction::triggered, plot_, &PlotView::resetView);

    actZoomIn_ = new QAction(QStringLiteral("Приблизить"), this);
    actZoomIn_->setShortcuts({QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    connect(actZoomIn_, &QAction::triggered, this, [this]() {
        if (vsValid_) {
            vs_zoom_at(&vs_, plot_->width(), plot_->height(), plot_->width() / 2.0, plot_->height() / 2.0, 1.4,
                       1.4);
            plot_->computeNow();
        }
    });

    actZoomOut_ = new QAction(QStringLiteral("Отдалить"), this);
    actZoomOut_->setShortcut(QKeySequence(Qt::Key_Minus));
    connect(actZoomOut_, &QAction::triggered, this, [this]() {
        if (vsValid_) {
            vs_zoom_at(&vs_, plot_->width(), plot_->height(), plot_->width() / 2.0, plot_->height() / 2.0,
                       1.0 / 1.4, 1.0 / 1.4);
            plot_->computeNow();
        }
    });

    actDark_ = new QAction(QStringLiteral("Тёмная тема"), this);
    actDark_->setCheckable(true);
    connect(actDark_, &QAction::toggled, this, &MainWindow::setDarkTheme);

    actPi_ = new QAction(QStringLiteral("Деления кратны π"), this);
    actPi_->setCheckable(true);
    connect(actPi_, &QAction::toggled, this, [this](bool on) {
        plot_->setPiTicks(on);
        plot_->computeNow();
    });

    actExtrema_ = new QAction(QStringLiteral("Экстремумы и пересечения"), this);
    actExtrema_->setCheckable(true);
    actExtrema_->setChecked(true);
    connect(actExtrema_, &QAction::toggled, this, [this](bool on) {
        plot_->setShowExtrema(on);
        plot_->computeNow();
    });

    actAbout_ = new QAction(QStringLiteral("О программе"), this);
    connect(actAbout_, &QAction::triggered, this, [this]() {
        QMessageBox::about(
            this, QStringLiteral("Grapher (Qt)"),
            QStringLiteral("<b>Построение графиков функций</b><br>"
                           "Ядро: C11 + ассемблер x86-64 (expr/numeric/scene).<br>"
                           "Интерфейс: Qt 6 Widgets (эта сборка), без Win32-контролов.<br><br>"
                           "Строки: <code>y = sin(x)</code>, <code>x = y^2 - 3</code>, "
                           "<code>x^2 + y^2 = 16</code>, <code>f(x) = 2x + 1</code>, <code>a = 2</code>.<br>"
                           "Колесо — масштаб, ЛКМ — перемещение, двойной щелчок — сброс вида."));
    });
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("Файл"));
    file->addAction(actOpen_);
    file->addAction(actSaveText_);
    file->addSeparator();
    file->addAction(actSvg_);
    file->addAction(actPng_);
    file->addSeparator();
    file->addAction(actQuit_);

    QMenu *view = menuBar()->addMenu(QStringLiteral("Вид"));
    view->addAction(actReset_);
    view->addAction(actZoomIn_);
    view->addAction(actZoomOut_);
    view->addSeparator();
    view->addAction(actDark_);
    view->addAction(actPi_);
    view->addAction(actExtrema_);

    QMenu *help = menuBar()->addMenu(QStringLiteral("Справка"));
    help->addAction(actAbout_);
}

void MainWindow::createToolbar()
{
    toolbar_ = addToolBar(QStringLiteral("Главная"));
    toolbar_->setMovable(false);
    toolbar_->addAction(actBuild_);
    toolbar_->addAction(actReset_);
    toolbar_->addAction(actZoomIn_);
    toolbar_->addAction(actZoomOut_);
    toolbar_->addSeparator();
    toolbar_->addAction(actSvg_);
    toolbar_->addAction(actPng_);
    toolbar_->addSeparator();
    toolbar_->addAction(actDark_);
    btnBuild_ = qobject_cast<QToolButton *>(toolbar_->widgetForAction(actBuild_));
}

void MainWindow::setDarkTheme(bool dark)
{
    dark_ = dark;
    applyTheme();
}

void MainWindow::applyTheme()
{
    if (dark_) {
        qApp->setStyleSheet(QStringLiteral(
            "QMainWindow, QWidget { background: #1b1e24; color: #d7dce3; }"
            "QPlainTextEdit, QListWidget { background: #14161a; color: #d7dce3;"
            "  border: 1px solid #2e343d; selection-background-color: #334155; }"
            "QMenuBar, QMenu { background: #1b1e24; color: #d7dce3; }"
            "QMenu::item:selected { background: #2b3442; }"
            "QToolBar { background: #1b1e24; border: 0; }"
            "QToolButton { padding: 4px 8px; }"
            "QStatusBar { background: #1b1e24; color: #8d97a6; }"
            "QToolTip { background: #1d2128; color: #d7dce3; border: 1px solid #3a414c; }"));
    } else {
        qApp->setStyleSheet(QStringLiteral(
            "QPlainTextEdit, QListWidget { background: #ffffff; color: #1f2937;"
            "  border: 1px solid #d8dee7; selection-background-color: #cfe3ff; }"
            "QToolButton { padding: 4px 8px; }"));
    }
    if (plot_) plot_->setDark(dark_);
    if (highlighter_) highlighter_->setDark(dark_);
    if (actDark_ && actDark_->isChecked() != dark_) {
        const QSignalBlocker block(actDark_);
        actDark_->setChecked(dark_);
    }
}

void MainWindow::panic()
{
    prank::setLevel(prank::Off);
    prankOn_ = false;
    chaosTimer_->stop();
    actBuild_->setText(QStringLiteral("Построить"));
    setWindowTitle(normalTitle());
    statusBar()->showMessage(QStringLiteral("Обычное управление восстановлено."), 6000);
}

void MainWindow::onChaos()
{
    if (!prankOn_) return;
    prank::chaosTick(this);
    static const char *labels[] = {"Построить", "ПострОить", "ПОСТРОИТЬ", "Построить?",
                                   "Строить",   "Вычислить", "Погнали",   "Не сейчас"};
    const int n = int(sizeof labels / sizeof labels[0]);
    actBuild_->setText(QString::fromUtf8(labels[QRandomGenerator::global()->bounded(n)]));
    if (prank::chaos()) {
        setWindowTitle(prank::scramble(normalTitle(), 0.06));
        if (graphs_->count() > 0)
            graphs_->setCurrentRow(QRandomGenerator::global()->bounded(graphs_->count()));
    }
}

/* ===================== документ и списки ===================== */

void MainWindow::setEditorText(const QString &text)
{
    updating_ = true;
    editor_->setPlainText(text);
    updating_ = false;
    buildDocument();
}

QString MainWindow::editorText() const { return editor_->toPlainText(); }

void MainWindow::onTextChanged()
{
    if (updating_) return;
    if (autoTimer_) autoTimer_->start();
}

void MainWindow::onBuild() { buildDocument(); }

void MainWindow::ensureStyles(int n)
{
    if (n > 256) n = 256;
    while (nStyles_ < n) {
        GraphStyle st;
        st.color = palette_color(nStyles_);
        st.width = 2.0f;
        st.visible = 1;
        styles_[nStyles_++] = st;
    }
}

bool MainWindow::buildDocument()
{
    const QByteArray utf8 = editor_->toPlainText().toUtf8();
    ExprDoc doc;
    const int nerr = expr_doc_parse(utf8.constData(), &doc);
    scene_set_doc(&scene_, &doc); /* документ переходит в собственность сцены */
    ensureStyles(scene_.ng);
    for (int i = 0; i < scene_.ng && i < 256; i++) scene_.g[i].style = styles_[i];
    if (selected_ >= scene_.ng) selected_ = scene_.ng - 1;
    if (selected_ < 0 && scene_.ng > 0) selected_ = 0;
    sceneReady_ = true;
    plot_->setSelected(selected_);
    plot_->computeNow();

    updateGraphList();
    updateErrors();
    updateWidthLabel();

    /* волнистое подчёркивание ошибок прямо в тексте */
    QList<QTextEdit::ExtraSelection> selections;
    const int charCount = editor_->document()->characterCount();
    for (int i = 0; i < scene_.doc.count; i++) {
        const ExprLine &L = scene_.doc.lines[i];
        if (!L.has_error) continue;
        int a = byteToChar(utf8, L.src_off + L.err.pos);
        int b = byteToChar(utf8, L.src_off + L.err.pos + (L.err.len > 0 ? L.err.len : 1));
        a = qBound(0, a, charCount - 1);
        b = qBound(0, b <= a ? a + 1 : b, charCount - 1);
        QTextCursor c(editor_->document());
        c.setPosition(a);
        c.setPosition(b, QTextCursor::KeepAnchor);
        QTextEdit::ExtraSelection es;
        es.cursor = c;
        es.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        es.format.setUnderlineColor(QColor(0xdc, 0x26, 0x26));
        selections.append(es);
    }
    editor_->setExtraSelections(selections);

    statusCalc_->setText(QStringLiteral("графиков: %1   ошибок: %2   расчёт: %3 мс")
                             .arg(scene_.ng)
                             .arg(nerr)
                             .arg(plot_->lastMs(), 0, 'f', 1));
    if (nerr)
        statusBar()->showMessage(QStringLiteral("Ошибок ввода: %1 — подчёркнуты в тексте").arg(nerr), 6000);
    return nerr == 0;
}

void MainWindow::updateGraphList()
{
    updating_ = true;
    graphs_->clear();
    for (int i = 0; i < scene_.ng; i++) {
        const Graph &g = scene_.g[i];
        const QString label =
            QStringLiteral("%1:  %2").arg(i + 1).arg(QString::fromUtf8(g.src->text ? g.src->text : ""));
        auto *item = new QListWidgetItem(label, graphs_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(g.style.visible ? Qt::Checked : Qt::Unchecked);
        const QColor c((g.style.color >> 16) & 0xFF, (g.style.color >> 8) & 0xFF, g.style.color & 0xFF);
        item->setForeground(c);
        item->setToolTip(QString::fromUtf8(g.src->text ? g.src->text : ""));
    }
    if (selected_ >= 0 && selected_ < graphs_->count()) graphs_->setCurrentRow(selected_);
    updating_ = false;
}

void MainWindow::updateErrors()
{
    updating_ = true;
    errors_->clear();
    for (int i = 0; i < scene_.doc.count; i++) {
        const ExprLine &L = scene_.doc.lines[i];
        if (!L.has_error) continue;
        auto *item = new QListWidgetItem(
            QStringLiteral("Строка %1: %2").arg(L.line + 1).arg(QString::fromUtf8(L.err.msg)), errors_);
        item->setData(Qt::UserRole, L.line);
        item->setToolTip(QString::fromUtf8(L.text ? L.text : ""));
    }
    updating_ = false;
}

void MainWindow::updateWidthLabel()
{
    const double w = (selected_ >= 0 && selected_ < scene_.ng) ? (double)scene_.g[selected_].style.width : 2.0;
    widthLabel_->setText(QStringLiteral("%1 px").arg(w, 0, 'f', 1));
}

void MainWindow::stepWidth(int dir)
{
    if (selected_ < 0 || selected_ >= scene_.ng) return;
    double w = (double)scene_.g[selected_].style.width + 0.5 * dir;
    if (w < 1.0) w = 1.0;
    if (w > 8.0) w = 8.0;
    scene_.g[selected_].style.width = (float)w;
    styles_[selected_].width = (float)w;
    updateWidthLabel();
    plot_->update();
}

void MainWindow::onWidthDec() { stepWidth(-1); }
void MainWindow::onWidthInc() { stepWidth(+1); }

void MainWindow::onGraphChanged(QListWidgetItem *item)
{
    if (updating_ || !item) return;
    const int row = graphs_->row(item);
    if (row < 0 || row >= scene_.ng) return;
    const bool visible = item->checkState() == Qt::Checked;
    scene_.g[row].style.visible = visible;
    styles_[row].visible = visible;
    plot_->update();
}

void MainWindow::onGraphDoubleClicked(QListWidgetItem *item)
{
    if (!item) return;
    const int row = graphs_->row(item);
    if (row < 0 || row >= scene_.ng) return;
    const GraphStyle st = scene_.g[row].style;
    const QColor initial((st.color >> 16) & 0xFF, (st.color >> 8) & 0xFF, st.color & 0xFF);
    const QColor c = QColorDialog::getColor(initial, this, QStringLiteral("Цвет графика"));
    if (!c.isValid()) return;
    scene_.g[row].style.color = (uint32_t)c.rgb() & 0xFFFFFFu;
    styles_[row].color = scene_.g[row].style.color;
    updateGraphList();
    plot_->update();
}

void MainWindow::onErrorActivated(QListWidgetItem *item)
{
    if (!item) return;
    const QTextBlock block = editor_->document()->findBlockByNumber(item->data(Qt::UserRole).toInt());
    if (!block.isValid()) return;
    editor_->setTextCursor(QTextCursor(block));
    editor_->setFocus();
}

void MainWindow::onViewChanged()
{
    if (!sceneReady_ || !statusCalc_) return;
    statusCalc_->setText(QStringLiteral("графиков: %1   ошибок: %2   расчёт: %3 мс")
                             .arg(scene_.ng)
                             .arg(errors_ ? errors_->count() : 0)
                             .arg(plot_->lastMs(), 0, 'f', 1));
}

/* ===================== файлы и экспорт ===================== */

void MainWindow::onOpen()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Открыть набор функций"), lastDir_.isEmpty() ? currentFile_ : lastDir_,
        QStringLiteral("Текстовые файлы (*.txt);;Все файлы (*)"));
    if (path.isEmpty()) return;
    loadTextFile(path);
}

void MainWindow::loadTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Открыть"),
                             QStringLiteral("Не удалось открыть файл:\n%1").arg(path));
        return;
    }
    currentFile_ = path;
    lastDir_ = QFileInfo(path).absolutePath();
    setEditorText(QString::fromUtf8(f.readAll()));
    statusBar()->showMessage(QStringLiteral("Открыт %1").arg(path), 4000);
}

void MainWindow::onSaveText()
{
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Сохранить текст"), currentFile_.isEmpty() ? lastDir_ : currentFile_,
        QStringLiteral("Текстовые файлы (*.txt)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".txt"), Qt::CaseInsensitive)) path += QStringLiteral(".txt");
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, QStringLiteral("Сохранить"),
                             QStringLiteral("Не удалось записать файл:\n%1").arg(path));
        return;
    }
    f.write(editor_->toPlainText().toUtf8());
    currentFile_ = path;
    lastDir_ = QFileInfo(path).absolutePath();
    statusBar()->showMessage(QStringLiteral("Сохранено в %1").arg(path), 4000);
}

void MainWindow::onExportSvg()
{
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Экспорт SVG"), lastDir_,
                                                QStringLiteral("SVG (*.svg)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) path += QStringLiteral(".svg");
    exportSvg(path);
}

void MainWindow::onExportPng()
{
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Экспорт PNG"), lastDir_,
                                                QStringLiteral("PNG (*.png)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) path += QStringLiteral(".png");
    exportPng(path);
}

bool MainWindow::exportSvg(const QString &path, int only)
{
    if (!batch_) plot_->computeNow();
    char err[512] = {0};
    if (svg_export(&scene_, only, 1.0, wpath(path), err, (int)sizeof err) != 0) {
        if (batch_)
            std::fprintf(stderr, "SVG: %s\n", err[0] ? err : "не удалось сохранить");
        else
            QMessageBox::warning(this, QStringLiteral("Экспорт SVG"), QString::fromUtf8(err));
        return false;
    }
    lastDir_ = QFileInfo(path).absolutePath();
    statusBar()->showMessage(QStringLiteral("SVG сохранён: %1").arg(path), 5000);
    return true;
}

bool MainWindow::exportPng(const QString &path)
{
    if (!batch_) plot_->computeNow();
    const QImage img = plot_->renderImage().convertToFormat(QImage::Format_RGB32);
    const int w = img.width();
    const int h = img.height();
    if (w <= 0 || h <= 0) return false;
    std::vector<uint32_t> buf((size_t)w * (size_t)h);
    for (int y = 0; y < h; y++)
        std::memcpy(buf.data() + (size_t)y * (size_t)w, img.constScanLine(y), (size_t)w * sizeof(uint32_t));
    /* png_write_rgb возвращает 1 при успехе (в отличие от svg_export: 0). */
    if (png_write_rgb(wpath(path), buf.data(), w, h) == 0) {
        if (batch_)
            std::fprintf(stderr, "PNG: не удалось записать %s\n", qPrintable(path));
        else
            QMessageBox::warning(this, QStringLiteral("Экспорт PNG"),
                                 QStringLiteral("Не удалось записать %1").arg(path));
        return false;
    }
    lastDir_ = QFileInfo(path).absolutePath();
    statusBar()->showMessage(QStringLiteral("PNG сохранён: %1").arg(path), 5000);
    return true;
}

bool MainWindow::batchPlot(const QString &text, const QRectF &view, const QSize &size, bool pi)
{
    batch_ = true;
    noIni_ = true;
    plot_->setPiTicks(pi);
    plot_->resize(size);
    setEditorText(text);

    View v;
    v.xmin = view.left();
    v.xmax = view.right();
    v.ymin = view.top();
    v.ymax = view.bottom();
    v.w = qMax(1, size.width());
    v.h = qMax(1, size.height());
    plot_->setBatchView(v);
    return scene_.doc.count > 0;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!noIni_) {
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("window/geometry"), saveGeometry());
        s.setValue(QStringLiteral("view/dark"), dark_);
        s.setValue(QStringLiteral("view/pi"), actPi_->isChecked());
        s.setValue(QStringLiteral("view/extrema"), actExtrema_->isChecked());
        s.setValue(QStringLiteral("editor/text"), editor_->toPlainText());
    }
    QMainWindow::closeEvent(event);
}
