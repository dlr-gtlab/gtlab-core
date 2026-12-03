/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#include "gt_deepcopytask.h"

#include "gt_objectuuidmap.h"
#include "gt_propertyconnection.h"
#include "gt_qtutilities.h"
#include "gt_relativeobjectlinkproperty.h"
#include "gt_taskanalysis.h"

#include "gt_logging.h"

#include <QList>
#include <QSet>


namespace gt
{
namespace process
{


namespace
{

bool
transferPropertyConnectionsViaMapping(const GtTask& taskOrig, GtTask& taskCopy,
                                      const GtObjectUUIDMap& uuidMap,
                                      QStringList& warnings)
{
    bool transferAllOk = true;

    // Root tasks already contain their connections in the copy. A subtask
    // also needs its internal and stale connections stored on the root task.
    if (findRootTask(taskOrig) != &taskOrig)
    {
        const auto analysis = analyzePropertyConnections(taskOrig);
        if (!analysis)
        {
            gtError() << "Analyzing the task property connections of original "
                         "task failed.";
            return false;
        }

        QSet<QString> retainedConnectionUuids;
        QList<const GtPropertyConnection*> connectionsToCopy;

        // Split the internal and stale connections into copies to keep and
        // connections to bring over from the original root task.
        for (const auto* connection : analysis->internal + analysis->stale)
        {
            if (uuidMap.containsOriginalUuid(connection->uuid()))
            {
                retainedConnectionUuids.insert(
                    uuidMap.copiedUuid(connection->uuid()));
            }
            else
            {
                connectionsToCopy.append(connection);
            }
        }

        // Check which connections cloned with the subtree belong in the copy.
        for (auto* connection : taskCopy.findChildren<GtPropertyConnection*>())
        {
            // Delete copies that reference an existing process component
            // outside the subtree or have neither endpoint inside it.
            if (!retainedConnectionUuids.contains(connection->uuid()))
            {
                delete connection;
            }
        }

        // Attach the remaining internal and stale connections to the copy.
        for (const auto* connection : connectionsToCopy)
        {
            if (!taskCopy.appendChild(
                    std::unique_ptr<GtObject>{connection->copy()}))
            {
                warnings.append("Failed to copy connection: " +
                                connection->objectName());
                transferAllOk = false;
            }
        }
    }

    const auto connections = taskCopy.findChildren<GtPropertyConnection*>();
    for (auto* connection : connections)
    {
        const auto sourceUuid = connection->sourceUuid();
        const auto targetUuid = connection->targetUuid();
        const bool sourceMapped = uuidMap.containsOriginalUuid(sourceUuid);
        const bool targetMapped = uuidMap.containsOriginalUuid(targetUuid);

        if (sourceMapped)
        {
            connection->setSourceUuid(uuidMap.copiedUuid(sourceUuid));
        }

        if (targetMapped)
        {
            connection->setTargetUuid(uuidMap.copiedUuid(targetUuid));
        }

        if (sourceMapped && targetMapped)
        {
            connection->makeConnection();
            if (connection->isConnected()) continue;
        }

        const auto description =
            QStringLiteral("%1\n      |-> %2(%3) -> %4(%5)")
                .arg(connection->objectName(), sourceUuid,
                     connection->sourceProp(), targetUuid,
                     connection->targetProp());
        if (sourceMapped && targetMapped)
        {
            warnings.append("Failed to establish transferred connection: " +
                            description);
        }
        else
        {
            auto message = "Failed to update connection: " + description;
            if (!sourceMapped)
            {
                message +=
                    "\n      |-> Source UUID not in original task to copy";
            }
            if (!targetMapped)
            {
                message +=
                    "\n      |-> Target UUID not in original task to copy";
            }
            warnings.append(message);
        }
        transferAllOk = false;
    }

    return transferAllOk;
}

void
transferRelativeObjectLinkPropertyViaMapping(GtObject& objCopy,
                                             const GtObjectUUIDMap& uuidMap,
                                             QStringList& warnings)
{
    for (auto* property :
         objCopy.propertiesByType<GtRelativeObjectLinkProperty*>())
    {
        const auto originalUuid = property->getVal();
        if (originalUuid.isEmpty()) continue;

        if (uuidMap.containsOriginalUuid(originalUuid))
        {
            property->setVal(uuidMap.copiedUuid(originalUuid));
        }
        else
        {
            warnings.append(
                QStringLiteral("%1: Transfer of relative object link "
                               "'%2': UUID %3 not possible (outside of "
                               "copied sub-structure), retained the "
                               "originally linked UUID")
                    .arg(objCopy.objectName(), property->ident(),
                         originalUuid));
        }
    }

    for (auto* child : objCopy.findDirectChildren<GtObject*>())
    {
        transferRelativeObjectLinkPropertyViaMapping(*child, uuidMap, warnings);
    }
}

} // namespace

std::unique_ptr<GtTask>
deepCopyTask(const GtTask& taskOrig, QStringList* warnings)
{
    GtObjectUUIDMap uuidMap;

    //TODO: copy will fire a gtError: "Property connection could not be established!   Source object not found! "
    //During restoring from memento, GtTask::onObjectDataMerged() will trigger makeConnection() of each property connection
    //This error needs to be suppressed, PR #1701 makes a suggestion for that
    auto copiedTask = gt::unique_qobject_cast<GtTask>(
        std::unique_ptr<GtObject>{taskOrig.copy(uuidMap)});

    if (!copiedTask)
    {
        return {};
    }

    QStringList connectionWarnings;
    if (!transferPropertyConnectionsViaMapping(taskOrig, *copiedTask, uuidMap,
                                               connectionWarnings) &&
        warnings)
    {
        warnings->append("Could not transfer all property connections.");
        warnings->append(connectionWarnings);
    }

    QStringList relativeLinkWarnings;
    transferRelativeObjectLinkPropertyViaMapping(*copiedTask, uuidMap,
                                                 relativeLinkWarnings);
    if (warnings && !relativeLinkWarnings.isEmpty())
    {
        warnings->append(
            "Could not transfer all relative object link properties.");
        warnings->append(relativeLinkWarnings);
    }

    return copiedTask;
}

} // namespace process
} // namespace gt
