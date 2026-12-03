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

/** Registers one project load hook, typically during module initialization.
 * The registry owns the hook callable. `lifetimeOwner` only controls the
 * registration lifetime; it is not a Qt parent and does not own the hook.
 * When non-null, the hook is unregistered when `lifetimeOwner` is destroyed.
 * When null, the registration remains until the registry is destroyed.
 * A non-null lifetime owner may register at most one load hook; registrations
 * without a lifetime owner are not deduplicated.
 * Hooks may run on an I/O worker. A non-null `lifetimeOwner` and any objects
 * captured by the hook must outlive project I/O that may already be running.
 * The returned object is attached to the project. Return an empty pointer
 * when there is no data to attach.
 */
GT_CORE_EXPORT bool registerProjectLoadHook(ProjectLoadHook hook,
                                            QObject* lifetimeOwner = nullptr);

/** Registers one project save hook, typically during module initialization.
 * The registry owns the hook callable. `lifetimeOwner` only controls the
 * registration lifetime; it is not a Qt parent and does not own the hook.
 * When non-null, the hook is unregistered when `lifetimeOwner` is destroyed.
 * When null, the registration remains until the registry is destroyed.
 * A non-null lifetime owner may register at most one save hook; registrations
 * without a lifetime owner are not deduplicated.
 * The hook runs before the project manifest is written. Return false to
 * report a save failure. The module writes its own files and is responsible
 * for recovering them from write failures. Hooks may run on an I/O worker.
 * A non-null `lifetimeOwner` and any objects captured by the hook must
 * outlive project I/O that may already be running.
 */
GT_CORE_EXPORT bool registerProjectSaveHook(ProjectSaveHook hook,
                                            QObject* lifetimeOwner = nullptr);

} // namespace gt

#endif // GT_PROJECTIOHOOKS_H
