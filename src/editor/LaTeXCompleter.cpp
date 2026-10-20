#include "LaTeXCompleter.h"
#include <QRegularExpression>

LaTeXCompleter::LaTeXCompleter(QObject* parent)
    : QCompleter(parent)
    , m_model(new QStringListModel(this))
{
    setModel(m_model);
    setCompletionMode(QCompleter::PopupCompletion);
    setCaseSensitivity(Qt::CaseInsensitive);

    m_baseSnippets = {
        QStringLiteral("\\begin{equation}"),
        QStringLiteral("\\begin{align}"),
        QStringLiteral("\\begin{figure}[htbp]"),
        QStringLiteral("\\begin{table}[htbp]"),
        QStringLiteral("\\begin{itemize}"),
        QStringLiteral("\\begin{enumerate}"),
        QStringLiteral("\\section{}"),
        QStringLiteral("\\subsection{}"),
        QStringLiteral("\\subsubsection{}"),
        QStringLiteral("\\textbf{}"),
        QStringLiteral("\\textit{}"),
        QStringLiteral("\\emph{}"),
        QStringLiteral("\\usepackage{}"),
        QStringLiteral("\\documentclass{}"),
        QStringLiteral("\\cite{}"),
        QStringLiteral("\\ref{}"),
        QStringLiteral("\\eqref{}"),
        QStringLiteral("\\label{}"),
        QStringLiteral("\\frac{}{}"),
        QStringLiteral("\\sqrt{}"),
        QStringLiteral("\\int_{}^{}"),
        QStringLiteral("\\sum_{}^{}")
    };

    rebuildModel();
}

void LaTeXCompleter::rebuildModel() {
    QStringList all = m_baseSnippets;
    for (const auto& c : m_citations) {
        all.append(QStringLiteral("\\cite{%1}").arg(c));
    }
    for (const auto& l : m_labels) {
        all.append(QStringLiteral("\\ref{%1}").arg(l));
        all.append(QStringLiteral("\\eqref{%1}").arg(l));
    }
    m_model->setStringList(all);
}

void LaTeXCompleter::updateCitationsFromBib(const QString& bibContent) {
    m_citations.clear();
    QRegularExpression bibRegex(QStringLiteral(R"(@\w+\s*\{\s*([^,]+),)"));
    auto it = bibRegex.globalMatch(bibContent);
    while (it.hasNext()) {
        auto match = it.next();
        QString key = match.captured(1).trimmed();
        if (!m_citations.contains(key)) {
            m_citations.append(key);
        }
    }
    rebuildModel();
}

void LaTeXCompleter::updateLabelsFromText(const QString& docText) {
    m_labels.clear();
    QRegularExpression labelRegex(QStringLiteral(R"(\\label\{([^}]+)\})"));
    auto it = labelRegex.globalMatch(docText);
    while (it.hasNext()) {
        auto match = it.next();
        QString key = match.captured(1).trimmed();
        if (!m_labels.contains(key)) {
            m_labels.append(key);
        }
    }
    rebuildModel();
}
