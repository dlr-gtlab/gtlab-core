/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#include "gt_cleanuppropertyconnections.h"
#include "gt_taskanalysis.h"

#include "gt_propertyconnection.h"
#include "gt_task.h"

#include "gt_logging.h"

#include <QtAlgorithms>


namespace gt
{
namespace process
{


bool
cleanupPropertyConnections(GtTask& task)
{
    if (&task != findRootTask(task))
    {
        gtWarning() << "Performing cleanup is only allowed on root tasks";
        return false;
    }

    auto allCons = analyzePropertyConnections(task);
    if (!allCons.has_value())
    {
        gtError() << "Analyzing the task property connections of original task "
                     "failed.";
        return false;
    }

    QList<const GtPropertyConnection*> toRemove;

    toRemove << allCons.value().obsolete;
    toRemove << allCons.value().stale;

    qDeleteAll(toRemove);

    return true;
}


} // namespace process
} // namespace gt
