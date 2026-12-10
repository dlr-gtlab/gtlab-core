/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */
#include "gt_processcomponent.h"
#include "gt_movepropertyconnectionstonewroot.h"
#include "gt_taskanalysis.h"
#include "gt_logging.h"
#include "gt_propertyconnection.h"

namespace gt
{
namespace process
{

std::optional<PropertyConnectionMovePlan>
prepareMovePropertyConnectionToNewRoot(const GtProcessComponent& pComp,
                                       const GtTask& oldRoot,
                                       const GtTask& newRoot)
{
    if (&oldRoot == &newRoot)
    {
        gtWarning() << QObject::tr("Root task does not change");
        return {};
    }

    auto allConsRet = analyzePropertyConnections(pComp);
    if (!allConsRet.has_value())
    {
        gtError() << QObject::tr("Could not analyze property connections of ")
                  << pComp.uuid();
        return {};
    }

    PropertyConnectionMovePlan plan;

    auto allCons = allConsRet.value();

    // The analysis exposes read-only views of connections in the mutable root.
    foreach (auto c, allCons.external)
    {
        plan.toDelete.append(const_cast<GtPropertyConnection*>(c));
    }

    // A stale connection's only endpoint in the old root moves as well.
    foreach (auto c, allCons.internal + allCons.stale)
    {
        plan.toMove.append(const_cast<GtPropertyConnection*>(c));
    }

    return plan;
}

void
printWarningForLostPropertyConnectionsWhenMovingToNewRoot(
    GtProcessComponent& pComp, bool verbose)
{
    auto allCons = analyzePropertyConnections(pComp);
    if (allCons.has_value() && allCons.value().external.size() > 0)
    {
        gtWarning() << pComp.objectName()
                    << QObject::tr(
                           "has property connection(s) lost during moving");
        if (verbose)
        {
            foreach (auto c, allCons.value().external)
            {
                gtWarning()
                    << QObject::tr("   |-> Connection lost: %1 Connected: ")
                               .arg(c->objectName()) +
                           (c->isConnected() ? QStringLiteral("true")
                                             : QStringLiteral("false")) +
                           "\n      |-> " + c->sourceUuid() + "(" +
                           c->sourceProp() + ")" + " -> " + c->targetUuid() +
                           "(" + c->targetProp() + ")";
            }
        }
    }
}

} // namespace process
} // namespace gt
