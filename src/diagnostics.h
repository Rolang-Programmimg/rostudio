#pragma once

#include <QString>

// One language-server diagnostic, kept in the server's UTF-16 coordinates.
struct LspDiagnostic {
    QString path;
    QString message;
    QString source;
    int severity = 1;
    int code = 0;
    int startLine = 0;
    int startCharacter = 0;
    int endLine = 0;
    int endCharacter = 0;
};
