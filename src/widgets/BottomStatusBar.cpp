#include "BottomStatusBar.h"
#include <QHBoxLayout>
#include <QStyle>

BottomStatusBar::BottomStatusBar(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void BottomStatusBar::setupUi() {
    setFixedHeight(24);
    setMinimumWidth(0);
    setObjectName(QStringLiteral("bottomStatusBar"));

    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(10, 0, 10, 0);
    mainLayout->setSpacing(4);

    // 1. Left: Diagnostics drawer indicator button
    m_btnDiagnostics = new QPushButton(QStringLiteral("⨂ 0  ⚠ 0"), this);
    m_btnDiagnostics->setObjectName(QStringLiteral("statusDiagBtn"));
    m_btnDiagnostics->setProperty("hasErrors", false);
    m_btnDiagnostics->setToolTip(QStringLiteral("Toggle Diagnostics & Output Panel"));
    connect(m_btnDiagnostics, &QPushButton::clicked, this, &BottomStatusBar::diagnosticsClicked);
    mainLayout->addWidget(m_btnDiagnostics);

    // 2. Left: Compilation status badge
    m_lblCompileStatus = new QLabel(this);
    m_lblCompileStatus->setObjectName(QStringLiteral("statusCompile"));
    m_lblCompileStatus->hide();
    mainLayout->addWidget(m_lblCompileStatus);

    // Stretch spacer between left and right items
    mainLayout->addStretch(1);

    // 3. Right: Sync forward hint / locate button
    m_btnSyncHint = new QPushButton(QStringLiteral("Ctrl+Alt+J  Locate in PDF"), this);
    m_btnSyncHint->setObjectName(QStringLiteral("statusSyncBtn"));
    m_btnSyncHint->setToolTip(QStringLiteral("Sync forward from cursor to PDF preview (Ctrl+Alt+J)"));
    connect(m_btnSyncHint, &QPushButton::clicked, this, &BottomStatusBar::syncClicked);
    mainLayout->addWidget(m_btnSyncHint);

    // 4. Right: Line and Column info
    m_btnCursor = new QPushButton(QStringLiteral("Ln 1, Col 1"), this);
    m_btnCursor->setObjectName(QStringLiteral("statusBtn"));
    m_btnCursor->setToolTip(QStringLiteral("Current line and column (Click to Go to Line)"));
    connect(m_btnCursor, &QPushButton::clicked, this, &BottomStatusBar::gotoLineClicked);
    mainLayout->addWidget(m_btnCursor);

    // 5. Right: Encoding
    m_btnEncoding = new QPushButton(QStringLiteral("UTF-8"), this);
    m_btnEncoding->setObjectName(QStringLiteral("statusBtn"));
    m_btnEncoding->setToolTip(QStringLiteral("File Encoding: UTF-8"));
    mainLayout->addWidget(m_btnEncoding);

    // 6. Right: Language Mode
    m_btnMode = new QPushButton(QStringLiteral("LaTeX"), this);
    m_btnMode->setObjectName(QStringLiteral("statusModeBtn"));
    m_btnMode->setToolTip(QStringLiteral("Language Mode: LaTeX"));
    mainLayout->addWidget(m_btnMode);
}

void BottomStatusBar::setCursorInfo(int line, int col) {
    m_btnCursor->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(col));
}

void BottomStatusBar::setCompilingState(bool isCompiling) {
    if (isCompiling) {
        m_lblCompileStatus->setText(QStringLiteral("⏳ Compiling..."));
        m_lblCompileStatus->setProperty("status", "running");
        m_lblCompileStatus->style()->unpolish(m_lblCompileStatus);
        m_lblCompileStatus->style()->polish(m_lblCompileStatus);
        m_lblCompileStatus->show();
    }
}

void BottomStatusBar::setCompileStatus(qint64 durationMs, bool success, int errorCount) {
    QString timeStr;
    if (durationMs < 1000) {
        timeStr = QStringLiteral("%1ms").arg(durationMs);
    } else {
        timeStr = QString::asprintf("%.2fs", durationMs / 1000.0);
    }

    if (success) {
        m_lblCompileStatus->setText(QStringLiteral("✓ %1").arg(timeStr));
        m_lblCompileStatus->setProperty("status", "success");
        m_lblCompileStatus->setToolTip(QStringLiteral("Last build completed in %1 (%2 ms)").arg(timeStr).arg(durationMs));
    } else {
        m_lblCompileStatus->setText(QStringLiteral("✗ %1").arg(timeStr));
        m_lblCompileStatus->setProperty("status", "error");
        m_lblCompileStatus->setToolTip(QStringLiteral("Last build failed after %1 (%2 ms)").arg(timeStr).arg(durationMs));
    }

    m_lblCompileStatus->style()->unpolish(m_lblCompileStatus);
    m_lblCompileStatus->style()->polish(m_lblCompileStatus);
    m_lblCompileStatus->show();

    // Update diagnostics badge
    m_btnDiagnostics->setText(QStringLiteral("⨂ %1").arg(errorCount));
    m_btnDiagnostics->setProperty("hasErrors", errorCount > 0);
    m_btnDiagnostics->style()->unpolish(m_btnDiagnostics);
    m_btnDiagnostics->style()->polish(m_btnDiagnostics);
    m_btnDiagnostics->setToolTip(QStringLiteral("%1 %2 found in build log").arg(errorCount).arg(errorCount == 1 ? "Error" : "Errors"));
}

void BottomStatusBar::setEncoding(const QString& encoding) {
    m_btnEncoding->setText(encoding);
    m_btnEncoding->setToolTip(QStringLiteral("File Encoding: %1").arg(encoding));
}

void BottomStatusBar::setLanguageMode(const QString& mode) {
    m_btnMode->setText(mode);
    m_btnMode->setToolTip(QStringLiteral("Language Mode: %1").arg(mode));
}
