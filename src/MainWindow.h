#pragma once

#include <QMainWindow>
#include <QDockWidget>
#include <QTimer>
#include <QEvent>
#include "widgets/TopToolbar.h"
#include "widgets/BottomStatusBar.h"
#include "widgets/DiagnosticsDrawer.h"
#include "editor/ProjectTreeWidget.h"
#include "editor/EditorPane.h"
#include "preview/PdfPreviewWidget.h"
#include "compiler/TectonicProcess.h"
#include "compiler/SyncTeXEngine.h"

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const QString& initialPath = QString(), QWidget* parent = nullptr);
    ~MainWindow() override;

    void openProjectDirectory(const QString& dirPath, const QString& preferredFile = QString());
    void openFile(const QString& filePath);

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onCompileRequested();
    void onSaveRequested();
    void onSaveAll();
    void onNewFile();
    void onNewBibFile();
    void onNewProject();
    void onOpenFolder();
    void onOpenFile();
    void onOpenTemplates();
    void onRevealInExplorer();
    void onCloseProject();
    void onFileSelected(const QString& filePath);
    void onFileCreated(const QString& filePath);
    void onCompilationStarted();
    void onCompilationFinished(bool success, 
                               const QString& pdfPath, 
                               const QString& synctexPath, 
                               qint64 durationMs, 
                               const QString& rawLog, 
                               const QList<LaTeXDiagnostic>& diagnostics);
    void onSyncForward(int line);
    void onSyncBackward(int page, double x, double y);
    void onTextChanged();
    void onAutoCompileTimeout();
    void onCurrentTabFileChanged(const QString& filePath);
    void resetDockLayout();
    void toggleExplorer();
    void togglePreview();
    void toggleDiagnostics();

private:
    void setupUi();
    void setupDefaultProject();
    void saveCurrentFile();

    TopToolbar* m_toolbar = nullptr;
    BottomStatusBar* m_statusBar = nullptr;

    // Docking System & Workspace
    QMainWindow* m_dockWorkspace = nullptr;
    QDockWidget* m_explorerDock = nullptr;
    QDockWidget* m_previewDock = nullptr;
    QDockWidget* m_diagnosticsDock = nullptr;

    ProjectTreeWidget* m_projectTree = nullptr;
    EditorPane* m_editorPane = nullptr;
    PdfPreviewWidget* m_pdfPreview = nullptr;
    DiagnosticsDrawer* m_diagnostics = nullptr;

    TectonicProcess* m_compiler = nullptr;
    SyncTeXEngine m_synctex;

    QString m_projectDir;
    QString m_activeFilePath;
    QString m_lastTexFilePath;
    QString m_synctexPath;
    QTimer m_typingDebounceTimer;
};
