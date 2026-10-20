#pragma once

#include <QObject>
#include <QProcess>
#include <QElapsedTimer>
#include "LaTeXLogParser.h"

class TectonicProcess : public QObject {
    Q_OBJECT

public:
    explicit TectonicProcess(QObject* parent = nullptr);
    ~TectonicProcess() override;

    void compile(const QString& texFilePath, const QString& outDir);
    void cancel();
    bool isCompiling() const;

signals:
    void compilationStarted();
    void compilationFinished(bool success, 
                             const QString& pdfPath, 
                             const QString& synctexPath, 
                             qint64 durationMs, 
                             const QString& rawLog, 
                             const QList<LaTeXDiagnostic>& diagnostics);
    void errorOccurred(const QString& errorMsg);

private slots:
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);

private:
    QString getTectonicBinaryPath() const;
    QString getCacheDirectory() const;

    QProcess* m_process = nullptr;
    QElapsedTimer m_timer;
    QString m_currentTexFile;
    QString m_currentOutDir;
    bool m_isCompiling = false;
};
