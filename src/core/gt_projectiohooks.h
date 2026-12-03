/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTIOHOOKS_H
#define GT_PROJECTIOHOOKS_H

#include "gt_core_exports.h"

#include <functional>
#include <memory>

class GtObject;
class GtProject;
class QObject;

namespace gt
{

using ProjectLoadHook =
    std::function<std::unique_ptr<GtObject>(const GtProject&)>;
using ProjectSaveHook = std::function<bool(GtProject&)>;

/**
 * @brief Registers a callback for loading project data.
 * @param hook Callback returning an object to attach, or nullptr to skip it.
 * @param lifetimeOwner Object whose destruction unregisters the hook.
 * Use nullptr to keep it until registry shutdown.
 * @return true if registered. Each owner may register one load hook.
 *
 * The hook may run on an I/O worker. The owner and any objects used by the
 * callback must outlive any invocation already in progress.
 */
GT_CORE_EXPORT bool registerProjectLoadHook(ProjectLoadHook hook,
                                            QObject* lifetimeOwner = nullptr);

/**
 * @brief Registers a callback that runs before the project manifest is written.
 * @param hook Callback that writes module files and returns false to abort
 * the save. The module handles recovery from write failures.
 * @param lifetimeOwner Object whose destruction unregisters the hook.
 * Use nullptr to keep it until registry shutdown.
 * @return true if registered. Each owner may register one save hook.
 *
 * The hook may run on an I/O worker. The owner and any objects used by the
 * callback must outlive any invocation already in progress.
 */
GT_CORE_EXPORT bool registerProjectSaveHook(ProjectSaveHook hook,
                                            QObject* lifetimeOwner = nullptr);

} // namespace gt

#endif // GT_PROJECTIOHOOKS_H
