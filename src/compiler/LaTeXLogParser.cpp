#include "LaTeXLogParser.h"
#include <QRegularExpression>
#include <QStringList>

QList<LaTeXDiagnostic> LaTeXLogParser::parse(const QString& rawLog) {
    QList<LaTeXDiagnostic> diagnostics;
    QStringList lines = rawLog.split(QRegularExpression(QStringLiteral(R"(\r?\n)")));

    QString currentFile = QStringLiteral("main.tex");
    QList<QString> fileStack;
    fileStack.append(currentFile);

    QRegularExpression fileRegex(QStringLiteral(R"(\(([^()]+(?:\.tex|\.sty|\.cls)))"));
    QRegularExpression lineNumRegex(QStringLiteral(R"(^l\.(\d+)\s*(.*)$)"));
    QRegularExpression warnLineRegex(QStringLiteral(R"(line (\d+))"), QRegularExpression::CaseInsensitiveOption);

    for (int i = 0; i < lines.size(); ++i) {
        const QString& line = lines[i];

        // Track file stack
        auto match = fileRegex.match(line);
        if (match.hasMatch()) {
            currentFile = match.captured(1);
            if (currentFile.startsWith(QStringLiteral("./"))) {
                currentFile = currentFile.mid(2);
            }
            fileStack.append(currentFile);
        }

        // Fatal TeX error lines start with '!'
        if (line.startsWith(QLatin1Char('!'))) {
            LaTeXDiagnostic diag;
            diag.type = DiagnosticType::Error;
            diag.message = line.mid(1).trimmed();
            diag.file = currentFile;

            // Search ahead for "l.<num>"
            int maxSearch = qMin(i + 6, static_cast<int>(lines.size()));
            for (int j = i + 1; j < maxSearch; ++j) {
                auto lineMatch = lineNumRegex.match(lines[j]);
                if (lineMatch.hasMatch()) {
                    diag.line = lineMatch.captured(1).toInt();
                    diag.snippet = lineMatch.captured(2);
                    break;
                }
            }

            // Intelligent fix suggestions
            if (diag.message.contains(QStringLiteral("Undefined control sequence"))) {
                diag.suggestion = QStringLiteral("Check for spelling typos or ensure the required \\usepackage{...} is imported.");
            } else if (diag.message.contains(QStringLiteral("Missing $ inserted"))) {
                diag.suggestion = QStringLiteral("Math symbols like superscripts (^), subscripts (_), or Greek letters must be enclosed inside $ ... $ or an equation environment.");
            } else if (diag.message.contains(QStringLiteral("File")) && diag.message.contains(QStringLiteral("not found"))) {
                diag.suggestion = QStringLiteral("Ensure the file or image exists in the project folder and the filename matches case-sensitively.");
            } else if (diag.message.contains(QStringLiteral("Undefined color"))) {
                diag.suggestion = QStringLiteral("Ensure \\usepackage{xcolor} is included in your preamble.");
            } else if (diag.message.contains(QStringLiteral("Environment")) && diag.message.contains(QStringLiteral("undefined"))) {
                diag.suggestion = QStringLiteral("Ensure the package defining this environment is loaded, or check for typos in \\begin{...}.");
            }

            diagnostics.append(diag);
        }
        // LaTeX Warnings
        else if (line.contains(QStringLiteral("LaTeX Warning:")) ||
                 (line.contains(QStringLiteral("Package")) && line.contains(QStringLiteral("Warning:")))) {
            LaTeXDiagnostic diag;
            diag.type = DiagnosticType::Warning;
            diag.message = line.trimmed();
            diag.file = currentFile;

            auto warnMatch = warnLineRegex.match(line);
            if (warnMatch.hasMatch()) {
                diag.line = warnMatch.captured(1).toInt();
            }

            if (diag.message.contains(QStringLiteral("Citation")) && diag.message.contains(QStringLiteral("undefined"))) {
                diag.suggestion = QStringLiteral("Ensure your .bib file contains this citation key and bibliography compilation was triggered.");
            } else if (diag.message.contains(QStringLiteral("Reference")) && diag.message.contains(QStringLiteral("undefined"))) {
                diag.suggestion = QStringLiteral("Ensure matching \\label{...} exists elsewhere in your document.");
            }

            diagnostics.append(diag);
        }
    }

    return diagnostics;
}
