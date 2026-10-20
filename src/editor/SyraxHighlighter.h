#pragma once

#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QRegularExpression>
#include <QList>

struct HighlightingRule {
    QRegularExpression pattern;
    QTextCharFormat format;
};

class SyraxHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit SyraxHighlighter(QTextDocument* parent = nullptr);

protected:
    void highlightBlock(const QString& text) override;

private:
    void setupRules();

    QList<HighlightingRule> m_rules;
    QTextCharFormat m_commandFormat;
    QTextCharFormat m_headingFormat;
    QTextCharFormat m_atomFormat;
    QTextCharFormat m_citationFormat;
    QTextCharFormat m_mathFormat;
    QTextCharFormat m_numberFormat;
    QTextCharFormat m_commentFormat;
    QTextCharFormat m_bracketFormat;
    QTextCharFormat m_operatorFormat;
};
