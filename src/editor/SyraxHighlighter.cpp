#include "SyraxHighlighter.h"

SyraxHighlighter::SyraxHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    setupRules();
}

void SyraxHighlighter::setupRules() {
    // 1. LaTeX Commands (\documentclass, \usepackage, \begin, \end, \frac, \sqrt, etc.): Main Theme Color #FFC799
    m_commandFormat.setForeground(QColor(QStringLiteral("#FFC799")));
    m_commandFormat.setFontWeight(QFont::Normal);

    // 2. Headings & Titles (\section, \subsection, \title, etc.): Main Theme Color #FFC799 Bold
    m_headingFormat.setForeground(QColor(QStringLiteral("#FFC799")));
    m_headingFormat.setFontWeight(QFont::Bold);

    // 3. Environment names & Package classes ({article}, {equation}, {amsmath}): Soft Peach #FFE0C2
    m_atomFormat.setForeground(QColor(QStringLiteral("#FFE0C2")));
    m_atomFormat.setFontWeight(QFont::Normal);

    // 4. Citations & References (\cite{...}, \ref{...}, \label{...}): Warm Amber Tint #FFD2AB
    m_citationFormat.setForeground(QColor(QStringLiteral("#FFD2AB")));
    m_citationFormat.setFontWeight(QFont::Normal);

    // 5. Math Mode ($...$, $$...$$, \[...\]): Pure Crisp White #F4F4F5
    m_mathFormat.setForeground(QColor(QStringLiteral("#F4F4F5")));

    // 6. Numbers & Dimensions (12pt, 0.8\linewidth, 42): Light Zinc #E4E4E7
    m_numberFormat.setForeground(QColor(QStringLiteral("#E4E4E7")));

    // 7. Brackets & Delimiters ({, }, [, ], (, )): Medium Zinc #71717A
    m_bracketFormat.setForeground(QColor(QStringLiteral("#71717A")));

    // 8. Operators (=, +, -, *, /, ^, _, &): Muted Silver #A1A1AA
    m_operatorFormat.setForeground(QColor(QStringLiteral("#A1A1AA")));

    // 9. Comments (% ...): Graphite Gray #52525B (italic)
    m_commentFormat.setForeground(QColor(QStringLiteral("#52525B")));
    m_commentFormat.setFontItalic(true);

    // Build Rules
    // Headings
    HighlightingRule headingRule;
    headingRule.pattern = QRegularExpression(QStringLiteral(R"(\\(section|subsection|subsubsection|chapter|part|title)\*?)"));
    headingRule.format = m_headingFormat;
    m_rules.append(headingRule);

    // Citations & Refs
    HighlightingRule citeRule;
    citeRule.pattern = QRegularExpression(QStringLiteral(R"(\\(cite|citep|citet|nocite|ref|eqref|label|pageref)\b)"));
    citeRule.format = m_citationFormat;
    m_rules.append(citeRule);

    // LaTeX generic commands: \command
    HighlightingRule cmdRule;
    cmdRule.pattern = QRegularExpression(QStringLiteral(R"(\\[a-zA-Z@]+)"));
    cmdRule.format = m_commandFormat;
    m_rules.append(cmdRule);

    // Escaped characters (\%, \$, \&, \\)
    HighlightingRule escapeRule;
    escapeRule.pattern = QRegularExpression(QStringLiteral(R"(\\[$%&#_{}\\])"));
    escapeRule.format = m_operatorFormat;
    m_rules.append(escapeRule);

    // Brackets
    HighlightingRule bracketRule;
    bracketRule.pattern = QRegularExpression(QStringLiteral(R"([\{\}\[\]\(\)])"));
    bracketRule.format = m_bracketFormat;
    m_rules.append(bracketRule);

    // Numbers with units or bare numbers
    HighlightingRule numberRule;
    numberRule.pattern = QRegularExpression(QStringLiteral(R"(\b\d+(\.\d+)?(pt|mm|cm|in|ex|em|%)?\b)"));
    numberRule.format = m_numberFormat;
    m_rules.append(numberRule);

    // Operators
    HighlightingRule opRule;
    opRule.pattern = QRegularExpression(QStringLiteral(R"([+\-*\/=<>^_\&|~])"));
    opRule.format = m_operatorFormat;
    m_rules.append(opRule);

    // Math Delimiters & inline formulas
    HighlightingRule mathRule;
    mathRule.pattern = QRegularExpression(QStringLiteral(R"((\$\$[^\$]*\$\$|\$[^\$]*\$|\\\[.*?\\\]|\\\(.*?\\\)))"));
    mathRule.format = m_mathFormat;
    m_rules.append(mathRule);

    // Comments (highest precedence: matches from unescaped % to end of line)
    HighlightingRule commentRule;
    commentRule.pattern = QRegularExpression(QStringLiteral(R"((?<!\\)%.*$)"));
    commentRule.format = m_commentFormat;
    m_rules.append(commentRule);
}

void SyraxHighlighter::highlightBlock(const QString& text) {
    for (const auto& rule : m_rules) {
        auto matchIterator = rule.pattern.globalMatch(text);
        while (matchIterator.hasNext()) {
            auto match = matchIterator.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }
}
