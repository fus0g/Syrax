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
        // Environments
        "\\begin{document}", "\\begin{abstract}", "\\begin{equation}", "\\begin{equation*}",
        "\\begin{align}", "\\begin{align*}", "\\begin{gather}", "\\begin{figure}[htbp]",
        "\\begin{table}[htbp]", "\\begin{tabular}{}", "\\begin{itemize}", "\\begin{enumerate}",
        "\\begin{description}", "\\begin{verbatim}", "\\begin{center}", "\\begin{minipage}{}",
        "\\begin{theorem}", "\\begin{lemma}", "\\begin{proof}", "\\begin{definition}",
        "\\begin{tikzpicture}", "\\begin{lstlisting}", "\\begin{bmatrix}", "\\begin{pmatrix}",
        "\\begin{cases}", "\\begin{frame}{}", "\\begin{thebibliography}{}",
        // Structure
        "\\documentclass{}", "\\usepackage{}", "\\title{}", "\\author{}", "\\date{}",
        "\\maketitle", "\\tableofcontents", "\\chapter{}", "\\part{}", "\\section{}",
        "\\subsection{}", "\\subsubsection{}", "\\paragraph{}", "\\input{}", "\\include{}",
        "\\bibliography{}", "\\bibliographystyle{}", "\\appendix", "\\newpage", "\\clearpage",
        "\\item", "\\footnote{}", "\\caption{}", "\\centering", "\\includegraphics[width=\\linewidth]{}",
        "\\hline", "\\toprule", "\\midrule", "\\bottomrule", "\\multicolumn{}{}{}",
        // Text
        "\\textbf{}", "\\textit{}", "\\emph{}", "\\underline{}", "\\texttt{}", "\\textsc{}",
        "\\textrm{}", "\\textsf{}", "\\href{}{}", "\\url{}", "\\hspace{}", "\\vspace{}",
        "\\newcommand{}{}", "\\renewcommand{}{}", "\\newtheorem{}{}", "\\setlength{}{}",
        "\\tiny", "\\small", "\\large", "\\Large", "\\LARGE", "\\huge", "\\noindent",
        // References
        "\\cite{}", "\\citep{}", "\\citet{}", "\\nocite{}", "\\ref{}", "\\eqref{}",
        "\\pageref{}", "\\label{}", "\\autoref{}", "\\cref{}",
        // Math
        "\\frac{}{}", "\\dfrac{}{}", "\\sqrt{}", "\\sqrt[]{}", "\\int_{}^{}", "\\sum_{}^{}",
        "\\prod_{}^{}", "\\lim_{}", "\\partial", "\\nabla", "\\infty", "\\cdot", "\\cdots",
        "\\ldots", "\\times", "\\leq", "\\geq", "\\neq", "\\approx", "\\equiv", "\\in",
        "\\subset", "\\subseteq", "\\cup", "\\cap", "\\forall", "\\exists", "\\rightarrow",
        "\\Rightarrow", "\\leftrightarrow", "\\mathbb{}", "\\mathcal{}", "\\mathbf{}",
        "\\mathrm{}", "\\text{}", "\\left(", "\\right)", "\\hat{}", "\\bar{}", "\\vec{}",
        "\\overline{}", "\\alpha", "\\beta", "\\gamma", "\\delta", "\\epsilon", "\\varepsilon",
        "\\theta", "\\lambda", "\\mu", "\\pi", "\\sigma", "\\phi", "\\omega", "\\Delta",
        "\\Gamma", "\\Omega", "\\Sigma"
    };
    m_baseSnippets.removeDuplicates();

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
