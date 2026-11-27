/* prank.h — режим «странного управления» (шутка для начальника).
 *
 * Уровень берётся из переменной окружения GRAPHER_PRANK (0 — выкл, 1 — мягко,
 * 2 — хаос) и действует только на текущий запуск: скрипт tools/prank.ps1
 * выставляет переменную и запускает программу, поэтому «вернуть как было» —
 * это просто запустить программу обычным способом (или Ctrl+Shift+F12).
 */
#ifndef GRAPHER_QT_PRANK_H
#define GRAPHER_QT_PRANK_H

#include <QObject>
#include <QString>

class QApplication;
class QMainWindow;
class QTimer;
class QEvent;

namespace prank {

enum Level { Off = 0, Mild = 1, Chaos = 2 };

Level level();
void setLevel(Level l);
void init(); /* прочитать GRAPHER_PRANK / GRAPHER_PRANK_SEED */
bool enabled();
bool chaos();
quint32 seed();

/* Направление прокрутки: +1 как обычно, −1 наоборот. Mild — всегда −1,
 * Chaos — случайно на каждое событие. */
double wheelDirection();

/* Случайная «порча» подписи: регистр букв, редкие вставки. p — вероятность. */
QString scramble(const QString &text, double p);

/* Небольшая случайная выходка (сдвиг окна, смена фокуса) — вызывается
 * MainWindow по сигналу chaos(). */
void chaosTick(QMainWindow *w);

} // namespace prank

/* Ставит фильтр событий на приложение: Ctrl+Shift+F12 выключает шалость. */
class PrankEngine : public QObject {
    Q_OBJECT
public:
    explicit PrankEngine(QObject *parent = nullptr);
    void installOn(QApplication *app);

signals:
    void panic();  /* шалость выключена пользователем */
    void chaos();  /* пора устроить очередную странность */

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    QTimer *timer_ = nullptr;
};

#endif /* GRAPHER_QT_PRANK_H */
