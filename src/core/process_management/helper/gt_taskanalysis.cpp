/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#include "gt_taskanalysis.h"

#include "gt_processcomponent.h"
#include "gt_propertyconnection.h"
#include "gt_task.h"
#include "gt_taskgroup.h"

#include "gt_logging.h"

#include <algorithm>
#include <iterator>
#include <type_traits>

namespace gt
{
namespace process
{


namespace
{

template <typename T>
auto
findRootTaskImpl(T& component)
{
    using Task = std::conditional_t<std::is_const_v<T>, const GtTask, GtTask>;
    using TaskGroup =
        std::conditional_t<std::is_const_v<T>, const GtTaskGroup, GtTaskGroup>;

    auto* current = &component;

    while (auto* parent = current->parent())
    {
        if (qobject_cast<TaskGroup*>(parent)) break;

        current = qobject_cast<Task*>(parent);

        if (!current) return static_cast<Task*>(nullptr);
    }

    return qobject_cast<Task*>(current);
}

} // namespace

GtTask*
findRootTask(GtProcessComponent& processComponent)
{
    return findRootTaskImpl(processComponent);
}

const GtTask*
findRootTask(const GtProcessComponent& processComponent)
{
    return findRootTaskImpl(processComponent);
}

std::optional<PropertyConnectionAnalysis>
analyzePropertyConnections(const GtProcessComponent& pComp)
{
    auto rootTask = findRootTask(pComp);

    if (!rootTask)
    {
        gtError() << "Cannot find the root task";
        return {};
    }

    auto allPropCons = rootTask->findChildren<GtPropertyConnection*>();

    const auto descendants = pComp.findChildren<GtProcessComponent*>();
    QList<const GtProcessComponent*> internalProcComps;
    std::copy(descendants.cbegin(), descendants.cend(),
              std::back_inserter(internalProcComps));
    internalProcComps.append(&pComp);

    PropertyConnectionAnalysis retVal;

    foreach (auto propCon, allPropCons)
    {
        const GtProcessComponent* const sourceObj =
            qobject_cast<const GtProcessComponent*>(
                rootTask->getObjectByUuid(propCon->sourceUuid()));
        const GtProcessComponent* const targetObj =
            qobject_cast<const GtProcessComponent*>(
                rootTask->getObjectByUuid(propCon->targetUuid()));

        // lost connection to any object
        if (!sourceObj && !targetObj)
        {
            retVal.obsolete.append(propCon);
        }
        // if one connection side is lost and other connects internally
        else if ((!sourceObj && targetObj &&
                  internalProcComps.contains(targetObj)) ||
                 (sourceObj && !targetObj &&
                  internalProcComps.contains(sourceObj)))
        {
            retVal.stale.append(propCon);
        }
        // both internal
        else if (sourceObj && targetObj &&
                 internalProcComps.contains(sourceObj) &&
                 internalProcComps.contains(targetObj))
        {
            retVal.internal.append(propCon);
        }
        // one side is outside
        else if (sourceObj && targetObj &&
                 (internalProcComps.contains(sourceObj) ||
                  internalProcComps.contains(targetObj)))
        {
            retVal.external.append(propCon);
        }
        // otherwise its "foreign"
        else
        {
            retVal.foreign.append(propCon);
        }
    }

    return retVal;
}


QString
propertyConnectionsPrint(const QList<const GtPropertyConnection*>& cons)
{
    QStringList retval;
    std::transform(cons.cbegin(), cons.cend(), std::back_inserter(retval),
                   [](const GtPropertyConnection* c) {
                       return "   |-> Connection: " + c->objectName() +
                              "Connected:" +
                              (c->isConnected() ? QStringLiteral("true")
                                                : QStringLiteral("false")) +
                              "\n      |-> " + c->sourceUuid() + "(" +
                              c->sourceProp() + ")" + " -> " + c->targetUuid() +
                              "(" + c->targetProp() + ")";
                   });

    return retval.join("\n");
}

void
printPropConAnalysis(const PropertyConnectionAnalysis& x)
{
    gtInfo() << "Property connections analysis:"
             << "\n|-> internal:\n" + propertyConnectionsPrint(x.internal)
             << "\n|-> external:\n" + propertyConnectionsPrint(x.external)
             << "\n|-> foreign:\n" + propertyConnectionsPrint(x.foreign)
             << "\n|-> stale:\n" + propertyConnectionsPrint(x.stale)
             << "\n|-> obsolete:\n" + propertyConnectionsPrint(x.obsolete);
}

void
warnAboutLostPropertyConnections(const GtTask& task, bool verbose)
{
    auto allCons = analyzePropertyConnections(task);
    if (!allCons.has_value())
    {
        gtError() << "Analyzing the task property connections of task failed.";
        return;
    }

    warnAboutLostPropertyConnections(task, allCons.value(), verbose);
}

void
warnAboutLostPropertyConnections(const GtTask& task,
                                 const PropertyConnectionAnalysis& allCons,
                                 bool verbose)
{

    if (allCons.external.size() > 0)
    {
        gtWarning() << "Task" << task.objectName()
                    << "has property connections to process components "
                       "outside the task that will be omitted from the copy";
    }

    if (allCons.stale.size() > 0)
    {
        gtWarning()
            << "Task" << task.objectName()
            << "has stale property connections with one missing endpoint";
    }

    if (allCons.obsolete.size() > 0)
    {
        gtWarning()
            << "Task" << task.objectName()
            << "has obsolete property connections with both endpoints missing";
    }

    if (verbose)
    {
        printPropConAnalysis(allCons);
    }
}


} // namespace process
} // namespace gt
