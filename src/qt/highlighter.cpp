#include "highlighter.h"

#include <QColor>
#include <QFont>

namespace {

/* Имена функций и констант из README (expr/builtins.c, expr/ops.h). */
const char *kFunctions =
    "sin cos tan tg cot ctg sec csc asin acos atan acot arcsin arccos arctan "
    "sinh cosh tanh coth sh ch th asinh acosh atanh exp ln lg log2 log sqrt cbrt "
    "root abs sign floor ceil round trunc gamma fact erf sinc min max clamp mod "
    "atan2 hypot pow";

} // namespace

ExprHighlighter::ExprHighlighter(QTextDocument *doc) : QSyntaxHighlighter(doc) { rebuild(); }

void ExprHighlighter::setDark(bool dark)
{
    if (dark_ == dark) return;
    dark_ = dark;
    rebuild();
    rehighlight();
}

void ExprHighlighter::rebuild()
{
    rules_.clear();
    const QColor num = dark_ ? QColor("#f0b86e") : QColor("#b45309");
    const QColor fn = dark_ ? QColor("#7dd3fc") : QColor("#0369a1");
    const QColor var = dark_ ? QColor("#c4b5fd") : QColor("#6d28d9");
    const QColor op = dark_ ? QColor("#9aa4b2") : QColor("#64748b");

    QTextCharFormat f;
    f.setForeground(num);
    rules_.append({QRegularExpression(QStringLiteral("(\\b\\d+(\\.\\d*)?|\\.\\d+)([eE][+-]?\\d+)?\\b")), f, 0});

    f = QTextCharFormat();
    f.setForeground(fn);
    f.setFontWeight(QFont::DemiBold);
    rules_.append(
        {QRegularExpression(QStringLiteral("\\b(%1)\\b").arg(QString::fromLatin1(kFunctions))), f, 0});

    f = QTextCharFormat();
    f.setForeground(var);
    f.setFontItalic(true);
    rules_.append({QRegularExpression(QStringLiteral("\\b(pi|tau|e|x|y)\\b")), f, 0});

    f = QTextCharFormat();
    f.setForeground(op);
    rules_.append({QRegularExpression(QStringLiteral("[+\\-*/^!|=()<>·×−√π²]")), f, 0});

    comment_ = QTextCharFormat();
    comment_.setForeground(dark_ ? QColor("#6b7280") : QColor("#94a3b8"));
    comment_.setFontItalic(true);

    error_ = QTextCharFormat();
    error_.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    error_.setUnderlineColor(QColor("#dc2626"));
}

void ExprHighlighter::highlightBlock(const QString &text)
{
    for (const Rule &r : rules_) {
        auto it = r.re.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            setFormat(m.capturedStart(r.group), m.capturedLength(r.group), r.fmt);
        }
    }
    /* комментарий до конца строки: # или // */
    const int hash = text.indexOf(QLatin1Char('#'));
    const int slash = text.indexOf(QStringLiteral("//"));
    int start = -1;
    if (hash >= 0) start = hash;
    if (slash >= 0 && (start < 0 || slash < start)) start = slash;
    if (start >= 0) setFormat(start, text.size() - start, comment_);
}
