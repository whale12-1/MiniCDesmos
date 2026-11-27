#include "prank.h"

#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QMainWindow>
#include <QRandomGenerator>
#include <QStatusBar>
#include <QStringList>
#include <QTimer>

#include <cmath>
#include <cstdlib>

namespace {

prank::Level g_level = prank::Off;
quint32 g_seed = 0;
QRandomGenerator *rng() { return QRandomGenerator::global(); }

prank::Level parse_level()
{
    const char *env = std::getenv("GRAPHER_PRANK");
    if (!env || !*env) return prank::Off;
    int v = std::atoi(env);
    if (v <= 0) return prank::Off;
    return v >= 2 ? prank::Chaos : prank::Mild;
}

} // namespace

namespace prank {

Level level() { return g_level; }

void setLevel(Level l) { g_level = l; }

bool enabled() { return g_level != Off; }

bool chaos() { return g_level == Chaos; }

quint32 seed() { return g_seed; }

void init()
{
    g_level = parse_level();
    const char *env = std::getenv("GRAPHER_PRANK_SEED");
    g_seed = env && *env ? (quint32)std::strtoul(env, nullptr, 10) : rng()->generate();
}

double wheelDirection()
{
    if (g_level == Off) return 1.0;
    if (g_level == Mild) return -1.0;
    return (rng()->bounded(2) == 0) ? 1.0 : -1.0;
}

QString scramble(const QString &text, double p)
{
    if (g_level == Off || p <= 0.0) return text;
    QString out = text;
    for (int i = 0; i < out.size(); i++) {
        if (rng()->generateDouble() < p) {
            QChar c = out.at(i);
            if (c.isLetter()) out[i] = c.isUpper() ? c.toLower() : c.toUpper();
        }
    }
    if (g_level == Chaos && rng()->generateDouble() < p * 0.5) out += QStringLiteral("?");
    return out;
}

void chaosTick(QMainWindow *w)
{
    if (!w || !enabled()) return;
    switch (rng()->bounded(4)) {
    case 0: /* окно «дёргается» на пару пикселей и возвращается */
        if (!w->isMaximized()) {
            const QPoint pos = w->pos();
            w->move(pos + QPoint(rng()->bounded(7) - 3, rng()->bounded(7) - 3));
            QTimer::singleShot(120, w, [w, pos]() { w->move(pos); });
        }
        break;
    case 1: /* фокус перескакивает между полями */
        if (QWidget *f = QApplication::focusWidget()) {
            QWidget *p = f->parentWidget();
            if (p) p->setFocus();
        }
        break;
    case 2: /* случайное сообщение в строке состояния */
        w->statusBar()->showMessage(QStringLiteral("Всё под контролем (наверное)"), 1800);
        break;
    default:
        break;
    }
}

} // namespace prank

PrankEngine::PrankEngine(QObject *parent) : QObject(parent)
{
    prank::init();
    timer_ = new QTimer(this);
    timer_->setInterval(2400);
    connect(timer_, &QTimer::timeout, this, [this]() {
        if (prank::enabled()) emit chaos();
    });
    if (prank::enabled()) timer_->start();
}

void PrankEngine::installOn(QApplication *app) { app->installEventFilter(this); }

bool PrankEngine::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress) {
        const QKeyEvent *k = static_cast<QKeyEvent *>(ev);
        if (k->key() == Qt::Key_F12 && (k->modifiers() & Qt::ControlModifier) &&
            (k->modifiers() & Qt::ShiftModifier)) {
            const bool was = prank::enabled();
            prank::setLevel(prank::Off);
            timer_->stop();
            if (was) emit panic();
            return true; /* паник-клавиша не доходит до приложения */
        }
    }
    return QObject::eventFilter(obj, ev);
}
