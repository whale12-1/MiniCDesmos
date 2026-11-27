/* main.cpp — точка входа Qt-версии Grapher.
 *
 * Обычный запуск — окно с редактором и холстом. Пакетный режим (без окна):
 *   grapher-qt.exe --input examples/03_roots.txt --view -4 4 -3 4 \
 *                  --size 1200 800 --no-ini --svg out.svg [--png out.png] [--pi]
 */
#include "mainwindow.h"
#include "plotview.h"
#include "prank.h"

#include <QApplication>
#include <QFile>
#include <QRectF>
#include <QSize>
#include <QStringList>

#include <cstdio>

namespace {

void usage()
{
    std::fprintf(stderr,
                 "grapher-qt [--input file] [--view x0 x1 y0 y1] [--size W H] [--pi]\n"
                 "           [--no-ini] [--svg out.svg] [--png out.png]\n");
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Grapher (Qt)"));
    QApplication::setOrganizationName(QStringLiteral("M3O211"));

    PrankEngine engine;
    engine.installOn(&app);

    const QStringList args = app.arguments();
    QString input, svgPath, pngPath;
    double x0 = -6, x1 = 6, y0 = -4.5, y1 = 4.5;
    QSize size(1200, 800);
    bool noIni = false;
    bool piTicks = false;

    for (int i = 1; i < args.size(); i++) {
        const QString a = args.at(i);
        const auto value = [&args, &i](const char *name) -> QString {
            if (i + 1 >= args.size()) {
                std::fprintf(stderr, "grapher-qt: у ключа %s нет значения\n", name);
                return QString();
            }
            return args.at(++i);
        };
        if (a == QLatin1String("--input")) input = value("--input");
        else if (a == QLatin1String("--svg")) svgPath = value("--svg");
        else if (a == QLatin1String("--png")) pngPath = value("--png");
        else if (a == QLatin1String("--no-ini")) noIni = true;
        else if (a == QLatin1String("--pi")) piTicks = true;
        else if (a == QLatin1String("--size")) {
            size.setWidth(value("--size").toInt());
            size.setHeight(value("--size").toInt());
        } else if (a == QLatin1String("--view")) {
            x0 = value("--view").toDouble();
            x1 = value("--view").toDouble();
            y0 = value("--view").toDouble();
            y1 = value("--view").toDouble();
        } else if (a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        }
    }
    if (size.width() < 200 || size.height() < 150) size = QSize(1200, 800);

    if (!svgPath.isEmpty() || !pngPath.isEmpty()) {
        MainWindow w;
        w.setNoIni(true);
        QString text;
        if (!input.isEmpty()) {
            QFile f(input);
            if (!f.open(QIODevice::ReadOnly)) {
                std::fprintf(stderr, "grapher-qt: не удалось открыть %s\n", qPrintable(input));
                return 2;
            }
            text = QString::fromUtf8(f.readAll());
        }
        w.batchPlot(text, QRectF(x0, y0, x1 - x0, y1 - y0), size, piTicks);
        bool ok = true;
        if (!svgPath.isEmpty()) ok = w.exportSvg(svgPath) && ok;
        if (!pngPath.isEmpty()) ok = w.exportPng(pngPath) && ok;
        return ok ? 0 : 1;
    }

    MainWindow w;
    w.setNoIni(noIni);
    QObject::connect(&engine, &PrankEngine::panic, &w, &MainWindow::panic);
    QObject::connect(&engine, &PrankEngine::chaos, &w, &MainWindow::onChaos);
    if (!input.isEmpty()) w.loadTextFile(input);
    w.show();
    return app.exec();
}
