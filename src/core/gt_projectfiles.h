/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTFILES_H
#define GT_PROJECTFILES_H

#include "gt_core_exports.h"

#include <QDomDocument>
#include <QStringList>

class QDir;
class GtProject;

/** File declarations stored in a project's manifest. */
class GT_CORE_EXPORT GtProjectFiles
{
public:
    /**
     * Declares a directory for files a module persists as project state.
     * The relative directory uses forward slashes. An empty suffix list
     * covers the whole subtree. Otherwise a file must end in at least one of
     * the literal suffixes, including the leading dot (e.g. ".gtblueprint").
     *
     * Restore replaces matching files with the backed-up versions and may
     * remove matching files created since the backup. Use this for project
     * data written by the module's save routine. Imported files and
     * calculator outputs have their own lifecycle.
     *
     * Repeating an identical declaration succeeds. An overlapping directory,
     * an unsafe path or an incompatible declaration returns false. Call
     * before writing module data and propagate failure to the project save.
     */
    bool registerProjectDataDirectory(const QString& moduleId,
                                      const QString& relativeDirectory,
                                      const QStringList& suffixes = {});

private:
    friend class GtProject;
    Q_DISABLE_COPY(GtProjectFiles)
    explicit GtProjectFiles(QString projectPath);

    void read(const QDomElement& projectRoot);
    void write(QDomElement& projectRoot, QDomDocument& document) const;
    QStringList managedFiles(const QDir& projectDir) const;
    bool copyUnclaimedData(const GtProjectFiles& source);

    QString m_projectPath;
    QDomDocument m_declarations;
};

#endif // GT_PROJECTFILES_H
