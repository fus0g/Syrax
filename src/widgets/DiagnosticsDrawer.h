#pragma once

#include <QWidget>
#include <QTableWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include "../compiler/LaTeXLogParser.h"

class DiagnosticsDrawer : public QWidget {
    Q_OBJECT

public:
    explicit DiagnosticsDrawer(QWidget* parent = nullptr);
    ~DiagnosticsDrawer() override = default;

    void setDiagnostics(const QList<LaTeXDiagnostic>& diagnostics, const QString& rawLog, qint64 durationMs = -1);
    bool isCollapsed() const { return m_collapsed; }
    void setCollapsed(bool collapsed);

signals:
    void jumpToLine(int line);
    void collapseToggled(bool collapsed);

private slots:
    void onTableRowDoubleClicked(int row, int column);

private:
    void setupUi();

    bool m_collapsed = true;
    QTabWidget* m_tabWidget = nullptr;
    QTableWidget* m_table = nullptr;
    QPlainTextEdit* m_rawLogEdit = nullptr;
    QPushButton* m_btnClose = nullptr;
};
