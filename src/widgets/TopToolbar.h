#pragma once

#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QMouseEvent>
#include <QEvent>

enum class AutoCompileMode {
    Off,
    OnSave,
    WhileTyping
};

class QMenu;

class TopToolbar : public QWidget {
    Q_OBJECT

public:
    explicit TopToolbar(QWidget* parent = nullptr);

    void setProjectName(const QString& name);
    void setCompilingState(bool isCompiling);
    void setLastDuration(qint64 durationMs, bool success, int errorCount);
    void setMaximizedState(bool isMaximized);
    AutoCompileMode autoCompileMode() const { return m_autoMode; }
    void attachActionsToWindow(QWidget* window);

signals:
    // File Menu Actions
    void newFileClicked();
    void newBibFileClicked();
    void newProjectClicked();
    void openFolderClicked();
    void openFileClicked();
    void saveClicked();
    void saveAllClicked();
    void templatesClicked();
    void compileClicked();
    void revealExplorerClicked();
    void closeProjectClicked();
    void exitClicked();
    void autoCompileModeChanged(AutoCompileMode mode);

    // View & Layout Actions
    void toggleExplorerClicked();
    void togglePreviewClicked();
    void toggleDiagnosticsClicked();
    void resetLayoutClicked();
    void closeTabClicked();
    void closeAllTabsClicked();
    void gotoLineClicked();
    void nextTabClicked();
    void prevTabClicked();

    // Native window controls
    void minimizeClicked();
    void maximizeClicked();
    void closeClicked();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void cycleAutoCompileMode();

private:
    void setupUi();

    // Brand & File / View Menus
    QPushButton* m_btnFileMenu = nullptr;
    QMenu* m_fileMenu = nullptr;
    QPushButton* m_btnViewMenu = nullptr;
    QMenu* m_viewMenu = nullptr;

    // Action buttons (Compile, Auto, Templates)
    QPushButton* m_btnCompile = nullptr;
    QPushButton* m_btnAuto = nullptr;
    QPushButton* m_btnTemplates = nullptr;

    // Window controls
    QPushButton* m_btnMinimize = nullptr;
    QPushButton* m_btnMaximize = nullptr;
    QPushButton* m_btnClose = nullptr;

    AutoCompileMode m_autoMode = AutoCompileMode::OnSave;
    bool m_isMaximized = false;
};
