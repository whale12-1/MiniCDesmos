/* highlighter.h — подсветка синтаксиса языка выражений в QPlainTextEdit. */
#ifndef GRAPHER_QT_HIGHLIGHTER_H
#define GRAPHER_QT_HIGHLIGHTER_H

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

class ExprHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit ExprHighlighter(QTextDocument *doc);

    void setDark(bool dark);
    bool dark() const { return dark_; }

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Rule {
        QRegularExpression re;
        QTextCharFormat fmt;
        int group;
    };
    void rebuild();

    QVector<Rule> rules_;
    QTextCharFormat comment_, error_;
    bool dark_ = false;
};

#endif /* GRAPHER_QT_HIGHLIGHTER_H */
