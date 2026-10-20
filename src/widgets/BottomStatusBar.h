#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>

class BottomStatusBar : public QWidget {
    Q_OBJECT

public:
    explicit BottomStatusBar(QWidget* parent = nullptr);

    void setCursorInfo(int line, int col);
    void setCompileStatus(qint64 durationMs, bool success, int errorCount);
    void setCompilingState(bool isCompiling);
    void setEncoding(const QString& encoding);
    void setLanguageMode(const QString& mode);

signals:
    void syncClicked();
    void diagnosticsClicked();
    void gotoLineClicked();

private:
    void setupUi();

    // Left controls
    QPushButton* m_btnDiagnostics = nullptr;
    QLabel* m_lblCompileStatus = nullptr;

    // Right controls
    QPushButton* m_btnSyncHint = nullptr;
    QPushButton* m_btnCursor = nullptr;
    QPushButton* m_btnEncoding = nullptr;
    QPushButton* m_btnMode = nullptr;
};
