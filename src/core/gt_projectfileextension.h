/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTFILEEXTENSION_H
#define GT_PROJECTFILEEXTENSION_H

#include "gt_core_exports.h"

#include <QString>

#include <functional>
#include <memory>

class GtObject;
class QDir;
class QObject;

namespace gt
{
/** Loads and saves a module-owned project directory. Callbacks may run on an
 * I/O worker and must not access GUI objects. The loaded object enters the
 * regular project object tree and is available to the project's undo system.
 */
struct ProjectFileExtension
{
    QString directory;
    std::function<std::unique_ptr<GtObject>(const QDir&)> load;
    std::function<bool(const GtObject&, const QDir&)> save;
};

/** Register from module initialization before opening projects.
 * The directory name must be a unique, single path component.
 * Registrations expire when their owner is destroyed.
 */
GT_CORE_EXPORT bool registerProjectFileExtension(QObject* owner,
                                                  ProjectFileExtension extension);
}

#endif
