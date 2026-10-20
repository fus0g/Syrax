#include "TemplatesDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QPushButton>
#include <QIcon>

TemplatesDialog::TemplatesDialog(QWidget* parent)
    : QDialog(parent)
{
    setupUi();
}

void TemplatesDialog::setupUi() {
    setWindowTitle(QStringLiteral("Starter Templates — Syrax"));
    resize(860, 560);
    setMinimumSize(700, 450);
    setObjectName(QStringLiteral("templatesDialog"));

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Dialog Header
    auto* headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 4);

    auto* titleIcon = new QLabel(this);
    titleIcon->setPixmap(QIcon(QStringLiteral(":/icons/templates.svg")).pixmap(20, 20));
    headerLayout->addWidget(titleIcon);

    auto* title = new QLabel(QStringLiteral("Choose a Starter Template"), this);
    title->setObjectName(QStringLiteral("modalTitle"));
    headerLayout->addWidget(title);

    headerLayout->addStretch();
    mainLayout->addLayout(headerLayout);

    // Splitter: List on Left, Preview on Right
    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    // Left Panel: Template List
    m_listWidget = new QListWidget(splitter);
    m_listWidget->setObjectName(QStringLiteral("templatesList"));
    m_listWidget->setFixedWidth(280);

    // Right Panel: Details + Live Code Preview
    auto* previewContainer = new QWidget(splitter);
    auto* previewLayout = new QVBoxLayout(previewContainer);
    previewLayout->setContentsMargins(0, 0, 0, 0);
    previewLayout->setSpacing(8);

    m_lblDesc = new QLabel(previewContainer);
    m_lblDesc->setObjectName(QStringLiteral("templateDesc"));
    m_lblDesc->setWordWrap(true);
    previewLayout->addWidget(m_lblDesc);

    m_previewEdit = new QPlainTextEdit(previewContainer);
    m_previewEdit->setObjectName(QStringLiteral("templatePreviewEdit"));
    m_previewEdit->setReadOnly(true);
    QFont monoFont(QStringLiteral("JetBrains Mono"));
    if (!monoFont.exactMatch()) {
        monoFont.setFamily(QStringLiteral("Consolas"));
    }
    monoFont.setPointSize(10);
    m_previewEdit->setFont(monoFont);

    m_highlighter = new SyraxHighlighter(m_previewEdit->document());
    previewLayout->addWidget(m_previewEdit);

    splitter->addWidget(m_listWidget);
    splitter->addWidget(previewContainer);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);

    mainLayout->addWidget(splitter);

    // Define Templates
    m_templates = {
        {
            QStringLiteral("Academic Research Paper"),
            QStringLiteral("Article"),
            QStringLiteral("Standard scientific paper format with AMS equations, abstract, figures, and BibTeX citations."),
            QStringLiteral(
                "\\documentclass[11pt,a4paper]{article}\n"
                "\\usepackage[utf8]{inputenc}\n"
                "\\usepackage{amsmath,amssymb,amsfonts}\n"
                "\\usepackage{graphicx}\n"
                "\\usepackage{xcolor}\n"
                "\\usepackage{hyperref}\n"
                "\\usepackage{booktabs}\n\n"
                "\\hypersetup{\n"
                "    colorlinks=true,\n"
                "    linkcolor=teal,\n"
                "    urlcolor=blue,\n"
                "    citecolor=teal\n"
                "}\n\n"
                "\\title{\\textbf{Deep Learning for Automated Typography}}\n"
                "\\author{\\textbf{Alex Morgan}$^1$, \\textbf{Jordan Lee}$^2$ \\\\\n"
                "\\small $^1$Department of Computer Science \\\\\n"
                "\\small $^2$Institute for Advanced Computation}\n"
                "\\date{\\today}\n\n"
                "\\begin{document}\n"
                "\\maketitle\n\n"
                "\\begin{abstract}\n"
                "We present a novel approach to local, offline document composition with zero-latency compilation.\n"
                "\\end{abstract}\n\n"
                "\\section{Introduction}\n"
                "Typesetting scientific manuscripts requires typographic precision and instant feedback.\n\n"
                "\\section{Mathematical Formulation}\n"
                "\\begin{equation}\n"
                "\\label{eq:integral}\n"
                "\\int_{-\\infty}^\\infty e^{-x^2} dx = \\sqrt{\\pi}\n"
                "\\end{equation}\n"
                "Equation~\\eqref{eq:integral} forms the foundation of Gaussian analysis.\n\n"
                "\\end{document}\n"
            )
        },
        {
            QStringLiteral("Professional Curriculum Vitae"),
            QStringLiteral("Resume"),
            QStringLiteral("Clean, high-impact one-page curriculum vitae for software engineers and researchers."),
            QStringLiteral(
                "\\documentclass[10pt,a4paper]{article}\n"
                "\\usepackage[margin=0.75in]{geometry}\n"
                "\\usepackage{enumitem}\n"
                "\\usepackage{xcolor}\n"
                "\\usepackage{hyperref}\n\n"
                "\\begin{document}\n"
                "\\pagestyle{empty}\n\n"
                "{\\LARGE \\textbf{Jane Developer}} \\\\\n"
                "{\\small Email: \\href{mailto:jane@example.com}{jane@example.com} | GitHub: github.com/janedev}\n\n"
                "\\vspace{8pt}\\hrule\\vspace{8pt}\n\n"
                "\\section*{Technical Skills}\n"
                "\\textbf{Languages:} C++20, Rust, Python, TypeScript \\\\\n"
                "\\textbf{Frameworks:} Qt6, CMake, Ninja, PyTorch\n\n"
                "\\section*{Experience}\n"
                "\\textbf{Senior Systems Engineer} \\hfill \\textbf{2022 -- Present} \\\\\n"
                "High-Performance Computing Group \\\\\n"
                "\\begin{itemize}[leftmargin=1.5em,noitemsep]\n"
                "  \\item Architected native C++ typesetting engine delivering 25x faster turnaround.\n"
                "  \\item Designed zero-allocation in-memory synchronization layer.\n"
                "\\end{itemize}\n\n"
                "\\end{document}\n"
            )
        },
        {
            QStringLiteral("Problem Set / Homework"),
            QStringLiteral("Assignment"),
            QStringLiteral("Structured layout for mathematics, physics, and computer science problem solutions."),
            QStringLiteral(
                "\\documentclass[11pt]{article}\n"
                "\\usepackage[margin=1in]{geometry}\n"
                "\\usepackage{amsmath,amssymb,amsthm}\n"
                "\\usepackage{enumerate}\n\n"
                "\\theoremstyle{definition}\n"
                "\\newtheorem{problem}{Problem}\n\n"
                "\\title{\\textbf{Problem Set 1: Discrete Mathematics}}\n"
                "\\author{Student Name}\n"
                "\\date{\\today}\n\n"
                "\\begin{document}\n"
                "\\maketitle\n\n"
                "\\begin{problem}\n"
                "Prove that $\\sqrt{2}$ is irrational.\n"
                "\\end{problem}\n\n"
                "\\begin{proof}\n"
                "Assume towards contradiction that $\\sqrt{2} = \\frac{p}{q}$ in lowest terms...\n"
                "\\end{proof}\n\n"
                "\\end{document}\n"
            )
        }
    };

    for (const auto& tpl : m_templates) {
        auto* item = new QListWidgetItem(QStringLiteral("%1\n[%2]").arg(tpl.name, tpl.category), m_listWidget);
        m_listWidget->addItem(item);
    }

    connect(m_listWidget, &QListWidget::currentRowChanged, this, &TemplatesDialog::onSelectionChanged);
    m_listWidget->setCurrentRow(0);

    // Footer Buttons
    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    auto* btnCancel = new QPushButton(QStringLiteral("Cancel"), this);
    btnCancel->setObjectName(QStringLiteral("modalCancelBtn"));
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(btnCancel);

    auto* btnApply = new QPushButton(QStringLiteral("Use Template"), this);
    btnApply->setObjectName(QStringLiteral("modalApplyBtn"));
    connect(btnApply, &QPushButton::clicked, this, &TemplatesDialog::onApplyClicked);
    btnLayout->addWidget(btnApply);

    mainLayout->addLayout(btnLayout);
}

void TemplatesDialog::onSelectionChanged(int row) {
    if (row >= 0 && row < m_templates.size()) {
        const auto& tpl = m_templates[row];
        m_lblDesc->setText(tpl.description);
        m_previewEdit->setPlainText(tpl.content);
    }
}

void TemplatesDialog::onApplyClicked() {
    int row = m_listWidget->currentRow();
    if (row >= 0 && row < m_templates.size()) {
        emit templateSelected(m_templates[row].content);
        accept();
    }
}
