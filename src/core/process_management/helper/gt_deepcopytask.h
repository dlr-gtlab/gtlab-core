/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#ifndef GT_DEEPCOPYTASK_H
#define GT_DEEPCOPYTASK_H

#include "gt_core_exports.h"
#include "gt_task.h"

namespace gt
{
namespace process
{


/**
 * @brief Copy a task and assign new UUIDs to its objects.
 *
 * A root task copy preserves all property connections. A subtask copy
 * preserves connections within the subtree, including stale connections
 * with one endpoint in the subtree and one missing endpoint. Existing
 * endpoints are remapped and missing endpoint UUIDs are preserved.
 *
 * @param taskOrig Task to copy.
 * @param warnings Optional list to append property connection and relative
 * object link transfer warnings to.
 * @return The copied task, or an empty pointer if the copy failed.
 */
[[nodiscard]] GT_CORE_EXPORT std::unique_ptr<GtTask> deepCopyTask(
    const GtTask& taskOrig, QStringList* warnings = nullptr);

} // namespace process
} // namespace gt


#endif // GT_DEEPCOPYTASK_H
