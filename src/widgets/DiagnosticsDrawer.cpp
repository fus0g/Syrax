#include "DiagnosticsDrawer.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QStyle>

DiagnosticsDrawer::DiagnosticsDrawer(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void DiagnosticsDrawer::setupUi() {
    setMinimumWidth(0);
    setMinimumHeight(0);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    setObjectName(QStringLiteral("diagnosticsDrawer"));

    // Body tab widget (VS Code style panel)
    m_tabWidget = new QTabWidget(this);
    m_tabWidget->setObjectName(QStringLiteral("diagnosticsTabWidget"));
    m_tabWidget->setMinimumHeight(60);

    // Diagnostics Table
    m_table = new QTableWidget(m_tabWidget);
    m_table->setObjectName(QStringLiteral("diagnosticsTable"));
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("Type"), 
        QStringLiteral("Line"), 
        QStringLiteral("Message"), 
        QStringLiteral("Source File")
    });
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->setShowGrid(false);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &DiagnosticsDrawer::onTableRowDoubleClicked);

    m_tabWidget->addTab(m_table, QIcon(QStringLiteral(":/icons/alert-triangle.svg")), QStringLiteral("Problems"));

    // Raw Output Log
    m_rawLogEdit = new QPlainTextEdit(m_tabWidget);
    m_rawLogEdit->setObjectName(QStringLiteral("rawLogEdit"));
    m_rawLogEdit->setReadOnly(true);
    QFont monoFont(QStringLiteral("JetBrains Mono"));
    if (!monoFont.exactMatch()) {
        monoFont.setFamily(QStringLiteral("Consolas"));
    }
    monoFont.setPointSize(10);
    m_rawLogEdit->setFont(monoFont);
    m_tabWidget->addTab(m_rawLogEdit, QIcon(QStringLiteral(":/icons/file-generic.svg")), QStringLiteral("Compiler Output"));

    // Corner close button to hide panel
    m_btnClose = new QPushButton(m_tabWidget);
    m_btnClose->setObjectName(QStringLiteral("diagnosticsCloseBtn"));
    m_btnClose->setIcon(QIcon(QStringLiteral(":/icons/window-close.svg")));
    m_btnClose->setIconSize(QSize(12, 12));
    m_btnClose->setFixedSize(26, 24);
    m_btnClose->setToolTip(QStringLiteral("Close Panel"));
    connect(m_btnClose, &QPushButton::clicked, this, [this]() {
        setCollapsed(true);
    });
    m_tabWidget->setCornerWidget(m_btnClose, Qt::TopRightCorner);

    mainLayout->addWidget(m_tabWidget);

    setCollapsed(true);
}

void DiagnosticsDrawer::setCollapsed(bool collapsed) {
    m_collapsed = collapsed;
    setVisible(!collapsed);
    emit collapseToggled(collapsed);
}

void DiagnosticsDrawer::setDiagnostics(const QList<LaTeXDiagnostic>& diagnostics, const QString& rawLog, qint64 durationMs) {
    m_table->setRowCount(0);

    QString timeStr;
    if (durationMs >= 0) {
        if (durationMs < 1000) {
            timeStr = QStringLiteral("%1ms").arg(durationMs);
        } else {
            timeStr = QString::asprintf("%.2fs", durationMs / 1000.0);
        }
    }

    QString banner;
    if (durationMs >= 0) {
        banner = QStringLiteral(">>> [Syrax Native Engine] Compilation completed in %1\n\n").arg(timeStr);
    }
    m_rawLogEdit->setPlainText(banner + rawLog);

    int errors = 0;
    int warnings = 0;

    for (int i = 0; i < diagnostics.size(); ++i) {
        const auto& d = diagnostics[i];
        if (d.type == DiagnosticType::Error) errors++;
        else if (d.type == DiagnosticType::Warning) warnings++;

        m_table->insertRow(i);

        auto* typeItem = new QTableWidgetItem(d.type == DiagnosticType::Error ? QStringLiteral("Error") : QStringLiteral("Warning"));
        typeItem->setIcon(QIcon(d.type == DiagnosticType::Error ? QStringLiteral(":/icons/alert-circle.svg") : QStringLiteral(":/icons/alert-triangle.svg")));
        m_table->setItem(i, 0, typeItem);

        auto* lineItem = new QTableWidgetItem(d.line > 0 ? QString::number(d.line) : QStringLiteral("—"));
        lineItem->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(i, 1, lineItem);

        auto* msgItem = new QTableWidgetItem(d.message);
        m_table->setItem(i, 2, msgItem);

        auto* fileItem = new QTableWidgetItem(d.file.isEmpty() ? QStringLiteral("main.tex") : d.file);
        m_table->setItem(i, 3, fileItem);
    }

    // Update tab title with error count (VS Code style: "Problems (2)")
    if (errors > 0) {
        m_tabWidget->setTabText(0, QStringLiteral("Problems (%1)").arg(errors));
    } else {
        m_tabWidget->setTabText(0, QStringLiteral("Problems"));
    }
}

void DiagnosticsDrawer::onTableRowDoubleClicked(int row, int /* column */) {
    auto* item = m_table->item(row, 1);
    if (item) {
        bool ok = false;
        int line = item->text().toInt(&ok);
        if (ok && line > 0) {
            emit jumpToLine(line);
        }
    }
}
