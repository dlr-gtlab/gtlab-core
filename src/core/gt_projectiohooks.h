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

/** Registers one load hook for the owner, typically during module init.
 * The returned object is attached to the project. Return an empty pointer
 * when there is no data to attach. Hooks may run on an I/O worker.
 * The owner must outlive any running project I/O.
 */
GT_CORE_EXPORT bool registerProjectLoadHook(QObject* owner,
                                            ProjectLoadHook hook);

/** Registers one save hook for the owner, typically during module init.
 * The hook runs before the project manifest is written. Return false to
 * report a save failure. The module writes its own files and is responsible
 * for recovering them from write failures. Hooks may run on an I/O worker.
 * The owner must outlive any running project I/O.
 */
GT_CORE_EXPORT bool registerProjectSaveHook(QObject* owner,
                                            ProjectSaveHook hook);

} // namespace gt

#endif // GT_PROJECTIOHOOKS_H
