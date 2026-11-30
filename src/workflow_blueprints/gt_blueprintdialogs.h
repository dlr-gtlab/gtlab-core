/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTDIALOGS_H
#define GT_BLUEPRINTDIALOGS_H

#include "gt_workflowblueprint.h"

class GtProject;
class QWidget;

namespace gt::blueprints
{
class BlueprintTask;

bool editInterface(Definition& definition, GtTask& task, const QString& title,
                   QWidget* parent);
bool configureInputs(BlueprintTask& task, GtProject& scope,
                     const QString& title, const QString& origin, QWidget* parent);
}

#endif
