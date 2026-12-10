/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTSTATEIO_H
#define GT_PROJECTSTATEIO_H

#include "gt_core_exports.h"
#include "gt_object.h"

#include <QString>

#include <functional>
#include <memory>

class QDir;
class GtProject;

namespace gt
{

/** @brief Result of loading one module's project state directory. */
struct ProjectStateLoadResult
{
    /** @brief Parentless root object to attach, or nullptr for no object. */
    std::unique_ptr<GtObject> object;
    /** @brief Non-empty on failure. GTlab discards the object on failure. */
    QString error;
};

/** @brief Loads project state from the supplied directory, which may be absent. */
using ProjectStateLoader = std::function<ProjectStateLoadResult(
    const GtProject& project, const QDir& sourceDirectory)>;

/** @brief Saves project state to the supplied directory. Returns false on failure. */
using ProjectStateSaver =
    std::function<bool(const GtProject& project, const QDir& targetDirectory)>;

/** @brief Owns one project state directory and its full contents. */
struct ProjectStateIO
{
    QString relativeDirectory;
    ProjectStateLoader load;
    ProjectStateSaver save;
};

/**
 * @brief Registers project state IO during module initialization.
 * @param moduleId ID of the module that owns the state.
 * @param io One direct project subdirectory and two mandatory callbacks.
 * @return true if registered. Use a unique, unreserved name containing only
 * lowercase ASCII letters, digits, hyphens or underscores.
 *
 * Callbacks run synchronously, possibly on an IO worker. They must use the
 * supplied directory, must leave the project unchanged and must avoid GUI
 * operations. Modules manage the files inside their directory. Create it
 * only when writing state. Return a
 * parentless object created on the calling thread. GTlab transfers and
 * attaches it to the project. Callbacks must remain valid while GTlab uses them.
 *
 * A load failure preserves the saved state and disables its saver for that
 * open project. A save failure stops the save without rolling back files.
 */
[[nodiscard]] GT_CORE_EXPORT bool registerProjectStateIO(
    const QString& moduleId, ProjectStateIO io);

} // namespace gt

#endif // GT_PROJECTSTATEIO_H
