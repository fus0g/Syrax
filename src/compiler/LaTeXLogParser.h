#pragma once

#include <QString>
#include <QList>

enum class DiagnosticType {
    Error,
    Warning,
    Info
};

struct LaTeXDiagnostic {
    DiagnosticType type;
    QString message;
    QString file;
    int line = -1;
    QString snippet;
    QString suggestion;
};

class LaTeXLogParser {
public:
    static QList<LaTeXDiagnostic> parse(const QString& rawLog);
};
