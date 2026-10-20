#include "SyraxHighlighter.h"

SyraxHighlighter::SyraxHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    setupRules();
}

void SyraxHighlighter::setupRules() {
    // 1. LaTeX Commands (\documentclass, \usepackage, \begin, \end, \frac, \sqrt, etc.): Lavender #BA9BF7
    m_commandFormat.setForeground(QColor(QStringLiteral("#BA9BF7")));
    m_commandFormat.setFontWeight(QFont::Normal);

    // 2. Headings & Titles (\section, \subsection, \title, etc.): Peach #FFC799 Bold
    m_headingFormat.setForeground(QColor(QStringLiteral("#FFC799")));
    m_headingFormat.setFontWeight(QFont::Bold);

    // 3. Environment names & Package classes ({article}, {equation}, {amsmath}): Peach #FFC799
    m_atomFormat.setForeground(QColor(QStringLiteral("#FFC799")));
    m_atomFormat.setFontWeight(QFont::Normal);

    // 4. Citations & References (\cite{...}, \ref{...}, \label{...}): Sky Blue #64D2FF
    m_citationFormat.setForeground(QColor(QStringLiteral("#64D2FF")));
    m_citationFormat.setFontWeight(QFont::Normal);

    // 5. Math Mode ($...$, $$...$$, \[...\]): Mint #99FFE4
    m_mathFormat.setForeground(QColor(QStringLiteral("#99FFE4")));

    // 6. Numbers & Dimensions (12pt, 0.8\linewidth, 42): Orange #FF9E64
    m_numberFormat.setForeground(QColor(QStringLiteral("#FF9E64")));

    // 7. Brackets & Delimiters ({, }, [, ], (, )): Slate Blue #9CA8B6
    m_bracketFormat.setForeground(QColor(QStringLiteral("#9CA8B6")));

    // 8. Operators (=, +, -, *, /, ^, _, &): Slate #8B9BAC
    m_operatorFormat.setForeground(QColor(QStringLiteral("#8B9BAC")));

    // 9. Comments (% ...): Slate Gray #788290 (normal font)
    m_commentFormat.setForeground(QColor(QStringLiteral("#788290")));
    m_commentFormat.setFontItalic(false);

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
