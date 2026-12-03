/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTSTATEIO_P_H
#define GT_PROJECTSTATEIO_P_H

#include "gt_projectstateio.h"

#include <QDomElement>
#include <QList>

#include <optional>

namespace gt
{
namespace detail
{

struct ProjectStateRegistration
{
    QString moduleId;
    ProjectStateIO io;
};

struct ProjectStateDirectory
{
    QString moduleId;
    QString relativeDirectory;
};

const QList<ProjectStateRegistration>& projectStateRegistrations();
std::optional<QList<ProjectStateDirectory>> readProjectStateDirectories(
    const QDomElement& root);
void writeProjectStateDirectories(QDomElement& root, QDomDocument& doc,
                                  const QList<ProjectStateDirectory>& dirs);

bool isProjectStateDirectoryPath(const QString& path);
bool projectStateDirectoriesOverlap(const QString& a, const QString& b);
void preserveOpaqueProjectState(const QDomElement& source, QDomElement& target,
                                QDomDocument& doc);

/** @brief Uses an empty registry for the duration of a test. */
class ScopedProjectStateIORegistry
{
public:
    GT_CORE_EXPORT ScopedProjectStateIORegistry();
    GT_CORE_EXPORT ~ScopedProjectStateIORegistry();

private:
    Q_DISABLE_COPY(ScopedProjectStateIORegistry)
    QList<ProjectStateRegistration> m_previous;
};

} // namespace detail
} // namespace gt

#endif // GT_PROJECTSTATEIO_P_H
