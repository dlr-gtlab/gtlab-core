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
#include <QMap>

#include <optional>

namespace gt::detail
{

struct ProjectStateRegistration
{
    QString moduleId;
    ProjectStateIO io;
};

// Directory name to module ID.
using ProjectStateDirectories = QMap<QString, QString>;

/**
 * @brief Returns the registry of module callbacks for loading and saving state.
 * @return Registrations in registration order.
 */
const QList<ProjectStateRegistration>& projectStateRegistrations();

/**
 * @brief Reads the project state directories and their owners from the manifest.
 * @param root Root element of the project manifest.
 * @return The directory-to-module map. The map is empty if the manifest has no
 * state directories. Returns std::nullopt if the root is missing or the
 * declarations are invalid.
 */
std::optional<ProjectStateDirectories> readProjectStateDirectories(
    const QDomElement& root);

/**
 * @brief Appends the project state directory declarations to a manifest.
 * @param root Root element that receives the declarations.
 * @param doc Document used to create the elements.
 * @param dirs Directory names and their owning module IDs. An empty map adds
 * no declarations.
 */
void writeProjectStateDirectories(QDomElement& root, QDomDocument& doc,
                                  const ProjectStateDirectories& dirs);

/** @brief Uses an empty registry for the duration of a test. */
class ScopedProjectStateIORegistry
{
public:
    /** @brief Saves the current registry and replaces it with an empty one. */
    GT_CORE_EXPORT ScopedProjectStateIORegistry();

    /** @brief Restores the registry saved at construction. */
    GT_CORE_EXPORT ~ScopedProjectStateIORegistry();

private:
    Q_DISABLE_COPY(ScopedProjectStateIORegistry)
    QList<ProjectStateRegistration> m_previous;
};

} // namespace gt::detail

#endif // GT_PROJECTSTATEIO_P_H
