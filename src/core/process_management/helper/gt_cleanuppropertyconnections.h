/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#ifndef GT_CLEANUPPROPERTYCONNECTIONS_H
#define GT_CLEANUPPROPERTYCONNECTIONS_H

#include "gt_core_exports.h"

class GtTask;

namespace gt
{
namespace process
{


/**
 * @brief Remove stale or obsolete property connections from a task
 * As the property connections are only stored in the root task, it can only be applied to root tasks.
 * If tasks is no root task, a warning will be issued and the function returns false.
 * @param task
 * @return Whether cleanup was successful
 */
GT_CORE_EXPORT bool cleanupPropertyConnections(GtTask& task);

} // namespace process
} // namespace gt


#endif // GT_CLEANUPPROPERTYCONNECTIONS_H
