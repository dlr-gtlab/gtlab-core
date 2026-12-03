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

/** @brief File declarations stored in a project's manifest. */
class GT_CORE_EXPORT GtProjectFiles
{
public:
    /**
     * @brief Declares a directory for files written by a module's save routine.
     * @param moduleId ID of the module that writes the files.
     * @param relativeDirectory Project-relative path with forward slashes.
     * @param suffixes Literal suffixes including the leading dot. An empty
     * list covers all files in the subtree.
     * @return true if registered or already declared with the same settings.
     *
     * Register before writing files and abort the save if registration fails.
     * Restoring a backup may replace or remove matching files.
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
