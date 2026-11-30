/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 * Author: Matthias Schuff (SG-VTM)
 */

#include "gt_pasteprocesselement.h"

#include "gt_processcomponent.h"
#include "gt_task.h"
#include "gt_propertyconnection.h"
#include "gt_coredatamodel.h"
#include "gt_taskanalysis.h"

namespace gt
{
namespace process
{
namespace utils
{


bool
pasteProcessComponentHelper(GtObject* targetParent, GtProcessComponent* child,
                            bool useGtDataModel = false,
                            QModelIndex* modelIndex = nullptr)
{
    if (!targetParent || !child)
    {
        return false;
    }

    // Validate everything before modifying the object hierarchy.
    auto parentTask = qobject_cast<GtTask*>(targetParent);
    GtTask* rootTask = nullptr;

    if (parentTask)
    {
        rootTask = findRootTask(parentTask);

        if (!rootTask)
        {
            gtError() << "Could not find root task to transfer "
                         "property connections";
            return false;
        }
    }

    // Move the object to new parent
    if (useGtDataModel)
    {
        auto newIndex = gtDataModel->appendChild(child, targetParent);

        if (!newIndex.isValid())
        {
            gtError() << "Pasting process component failed!";
            return false;
        }

        if (modelIndex)
        {
            *modelIndex = newIndex;
        }
    }
    else
    {
        if (!targetParent->appendChild(child))
        {
            gtError() << "Pasting process component failed!";
            return false;
        }
    }

    // The child has been inserted successfully.
    // Transfer its property connections to the root task.
    if (rootTask)
    {
        auto propCons = child->findChildren<GtPropertyConnection*>();

        for (auto* connection : propCons)
        {
            if (useGtDataModel)
            {
                gtDataModel->appendChild(connection, rootTask);
            }
            else
            {
                rootTask->appendChild(connection);
            }
        }
    }

    return true;
}

bool
pasteProcessComponent(GtObject* targetParent, GtProcessComponent* child)
{
    return pasteProcessComponentHelper(targetParent, child, false, nullptr);
}

QModelIndex
pasteProcessComponentToDatamodel(GtObject* targetParent,
                                 GtProcessComponent* child, bool* success)
{
    QModelIndex idx;
    bool helperRetval =
        pasteProcessComponentHelper(targetParent, child, true, &idx);

    if (success)
    {
        *success = helperRetval;
    }

    if (!helperRetval)
    {
        return {};
    }

    return idx;
}


} // namespace utils
} // namespace process
} // namespace gt
