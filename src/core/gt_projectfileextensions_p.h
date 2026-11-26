/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTFILEEXTENSIONS_P_H
#define GT_PROJECTFILEEXTENSIONS_P_H

#include "gt_projectfileextension.h"

#include <QList>

namespace gt::detail
{
bool validProjectExtensionDirectory(const QString& directory);
QList<ProjectFileExtension> projectFileExtensions();
}

#endif // GT_PROJECTFILEEXTENSIONS_P_H
