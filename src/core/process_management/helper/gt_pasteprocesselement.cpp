/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#include "gt_pasteprocesselement.h"

#include "gt_coredatamodel.h"
#include "gt_processcomponent.h"
#include "gt_propertyconnection.h"
#include "gt_task.h"
#include "gt_taskanalysis.h"

#include "gt_logging.h"

#include <vector>

namespace gt
{
namespace process
{
namespace
{

struct DetachedConnection
{
    std::unique_ptr<GtPropertyConnection> connection;
    GtObject* originalParent;
};

bool
pasteProcessComponentHelper(GtObject& targetParent,
                            std::unique_ptr<GtProcessComponent> child,
                            QModelIndex* modelIndex = nullptr)
{
    if (!child) return false;

    std::vector<DetachedConnection> connections;
    GtTask* rootTask = nullptr;
    if (auto* parentTask = qobject_cast<GtTask*>(&targetParent))
    {
        rootTask = findRootTask(*parentTask);
        if (!rootTask)
        {
            gtError() << "Could not find root task to transfer "
                         "property connections";
            return false;
        }

        // Detach before insertion so the model only sees rows added under
        // their final parent.
        const auto childConnections =
            child->findChildren<GtPropertyConnection*>();
        connections.reserve(childConnections.size());
        for (auto* connection : childConnections)
        {
            auto* originalParent = connection->parentObject();
            connection->disconnectFromParent();
            connections.push_back(
                {std::unique_ptr<GtPropertyConnection>{connection},
                 originalParent});
        }
    }

    bool inserted;
    if (modelIndex)
    {
        *modelIndex = gtDataModel->appendChild(std::move(child), &targetParent);
        inserted = modelIndex->isValid();
    }
    else
    {
        inserted = targetParent.appendChild(std::move(child));
    }

    if (!inserted)
    {
        gtError() << "Pasting process component failed!";
        return false;
    }

    const auto appendConnection = [modelIndex](GtPropertyConnection* connection,
                                               GtObject* parent) {
        return modelIndex
                   ? gtDataModel->appendChild(connection, parent).isValid()
                   : parent->appendChild(connection);
    };

    for (auto& detached : connections)
    {
        auto* connection = detached.connection.get();
        if (appendConnection(connection, rootTask) ||
            appendConnection(connection, detached.originalParent))
        {
            static_cast<void>(detached.connection.release());
        }
        else
        {
            gtError() << QStringLiteral(
                             "Property connection '%1' was lost during paste. "
                             "Could not add it to the root task or its "
                             "original parent.")
                             .arg(connection->objectName());
        }
    }

    return true;
}

} // namespace

bool
pasteProcessComponent(GtObject& targetParent,
                      std::unique_ptr<GtProcessComponent> child)
{
    return pasteProcessComponentHelper(targetParent, std::move(child));
}

QModelIndex
pasteProcessComponentToDataModel(GtObject& targetParent,
                                 std::unique_ptr<GtProcessComponent> child)
{
    QModelIndex idx;
    bool helperRetval =
        pasteProcessComponentHelper(targetParent, std::move(child), &idx);

    if (!helperRetval)
    {
        return {};
    }

    return idx;
}


} // namespace process
} // namespace gt
