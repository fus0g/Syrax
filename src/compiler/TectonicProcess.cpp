#include "TectonicProcess.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcessEnvironment>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

TectonicProcess::TectonicProcess(QObject* parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::finished, this, &TectonicProcess::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &TectonicProcess::onProcessError);
}

TectonicProcess::~TectonicProcess() {
    cancel();
}

bool TectonicProcess::isCompiling() const {
    return m_isCompiling;
}

QString TectonicProcess::getTectonicBinaryPath() const {
    QString appDir = QCoreApplication::applicationDirPath();
    
#ifdef Q_OS_WIN
    const QString exe = QStringLiteral("tectonic.exe");
#else
    const QString exe = QStringLiteral("tectonic");
#endif
    QStringList candidates = {
        appDir + QStringLiteral("/bin/") + exe,
        appDir + QLatin1Char('/') + exe,
        appDir + QStringLiteral("/../bin/") + exe,
        appDir + QStringLiteral("/resources/bin/win/") + exe,
        appDir + QStringLiteral("/../resources/bin/win/") + exe,
        appDir + QStringLiteral("/../../resources/bin/win/") + exe
    };

    for (const auto& path : candidates) {
        if (QFile::exists(path)) {
            return QDir::cleanPath(path);
        }
    }
    // Last resort: whatever is on PATH
    const QString onPath = QStandardPaths::findExecutable(exe);
    return onPath.isEmpty() ? exe : onPath;
}

QString TectonicProcess::getCacheDirectory() const {
    // Check local AppData cache or bundled cache
    QString localAppData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
#ifdef Q_OS_WIN
    QString appDataCache = QDir::homePath() + QStringLiteral("/AppData/Local/TectonicProject/Tectonic/cache");
#else
    QString appDataCache; // let Tectonic use its default per-user cache
#endif
    if (!appDataCache.isEmpty() && QDir(appDataCache + QStringLiteral("/formats")).exists()) {
        return appDataCache;
    }

    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        appDir + QStringLiteral("/bundle/cache"),
        appDir + QStringLiteral("/resources/bundle/cache"),
        appDir + QStringLiteral("/../resources/bundle/cache"),
        appDir + QStringLiteral("/../../resources/bundle/cache")
    };

    for (const auto& path : candidates) {
        if (QDir(path).exists()) {
            return QDir::cleanPath(path);
        }
    }
    return appDataCache;
}

void TectonicProcess::cancel() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
    m_isCompiling = false;
}

void TectonicProcess::compile(const QString& texFilePath, const QString& outDir) {
    cancel(); // Cancel any stale in-flight compilation immediately

    m_currentTexFile = texFilePath;
    m_currentOutDir = outDir.isEmpty() ? QFileInfo(texFilePath).absolutePath() : outDir;

    QString tectonicExe = getTectonicBinaryPath();
    if (!QFile::exists(tectonicExe)) {
        emit errorOccurred(QStringLiteral("Tectonic compiler not found at: ") + tectonicExe);
        return;
    }

    QDir().mkpath(m_currentOutDir);

    QStringList args = {
        QStringLiteral("-Z"),
        QStringLiteral("continue-on-errors"),
        QStringLiteral("--synctex"),
        QStringLiteral("--keep-intermediates"),
        QStringLiteral("--outdir"),
        m_currentOutDir,
        m_currentTexFile
    };

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString cacheDir = getCacheDirectory();
    if (!cacheDir.isEmpty()) {
        env.insert(QStringLiteral("TECTONIC_CACHE_DIR"), cacheDir);
    }
    m_process->setProcessEnvironment(env);
    m_process->setWorkingDirectory(QFileInfo(texFilePath).absolutePath());

    m_isCompiling = true;
    m_timer.restart();
    emit compilationStarted();

    m_process->start(tectonicExe, args);

#ifdef Q_OS_WIN
    if (m_process->processId() > 0) {
        HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION, FALSE, static_cast<DWORD>(m_process->processId()));
        if (hProcess) {
            SetPriorityClass(hProcess, HIGH_PRIORITY_CLASS);
            CloseHandle(hProcess);
        }
    }
#endif
}

void TectonicProcess::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_isCompiling = false;
    qint64 durationMs = m_timer.elapsed();

    QString rawLog = QString::fromUtf8(m_process->readAllStandardOutput());
    rawLog += QString::fromUtf8(m_process->readAllStandardError());

    QString baseName = QFileInfo(m_currentTexFile).completeBaseName();
    QString pdfPath = QDir(m_currentOutDir).filePath(baseName + QStringLiteral(".pdf"));
    QString synctexGzPath = QDir(m_currentOutDir).filePath(baseName + QStringLiteral(".synctex.gz"));
    QString synctexPlainPath = QDir(m_currentOutDir).filePath(baseName + QStringLiteral(".synctex"));
    QString synctexPath;
    if (QFile::exists(synctexGzPath)) {
        synctexPath = synctexGzPath;
    } else if (QFile::exists(synctexPlainPath)) {
        synctexPath = synctexPlainPath;
    }

    QList<LaTeXDiagnostic> diagnostics = LaTeXLogParser::parse(rawLog);
    bool hasErrors = false;
    for (const auto& d : diagnostics) {
        if (d.type == DiagnosticType::Error) {
            hasErrors = true;
            break;
        }
    }

    bool pdfExists = QFile::exists(pdfPath);
    bool success = (exitCode == 0 || pdfExists) && !hasErrors;

    emit compilationFinished(success, 
                             pdfExists ? pdfPath : QString(), 
                             !synctexPath.isEmpty() ? synctexPath : QString(),
                             durationMs, 
                             rawLog, 
                             diagnostics);
}

void TectonicProcess::onProcessError(QProcess::ProcessError error) {
    m_isCompiling = false;
    if (error != QProcess::Crashed) {
        emit errorOccurred(m_process->errorString());
    }
}
