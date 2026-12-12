#pragma once

#include <QJsonObject>
#include <functional>

class QTextDocument;

namespace GoWorkspace {

struct Target {
    QTextDocument *document = nullptr; // Null for an unopened file.
    int version = -1;
    int expectedRevision = -1;
    bool readOnly = false;
};

using Lookup = std::function<Target(const QString &path)>;

// Returns an empty string on success. Validate all ranges and stage all writes
// before committing any files or modifying open documents.
QString applyEdit(const QJsonObject &workspaceEdit, const Lookup &lookup);

} // namespace GoWorkspace
