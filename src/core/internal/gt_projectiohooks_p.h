/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTIOHOOKS_P_H
#define GT_PROJECTIOHOOKS_P_H

#include "gt_projectiohooks.h"

#include <QList>

namespace gt::detail
{

QList<ProjectLoadHook> projectLoadHooks();
QList<ProjectSaveHook> projectSaveHooks();

} // namespace gt::detail

#endif // GT_PROJECTIOHOOKS_P_H
