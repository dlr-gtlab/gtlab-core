/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_taskoverviewmodel.cpp
 *
 *  Created on: 03.11.2017
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QIcon>

#include "gt_application.h"
#include "gt_taskfactory.h"
#include "gt_processcategoryitem.h"
#include "gt_processtaskitem.h"
#include "gt_extendedtaskdata.h"
#include "gt_objectui.h"
#include "gt_icons.h"

#include "gt_taskoverviewmodel.h"

namespace
{
class TaskChoiceItem : public GtAbstractProcessItem
{
public:
    explicit TaskChoiceItem(const gt::gui::ProcessTaskChoice& choice) :
        create(choice.create)
    {
        setObjectName(choice.name);
    }

    std::function<void()> create;
};
}

GtTaskOverviewModel::GtTaskOverviewModel(QObject* parent) :
    GtProcessOverviewModel(parent)
{

}

void
GtTaskOverviewModel::setUpModel()
{
    foreach (GtTaskData taskData,
             gtTaskFactory->taskDataList())
    {
        if (!gtApp->devMode() &&
            taskData->status != GtTaskDataImpl::RELEASE)
        {
            continue;
        }

        QString catId = taskData->category;

        if (catId.isEmpty())
        {
            catId = tr("Uncategorized");
        }

        GtProcessCategoryItem* catItem = categoryItem(catId);

        GtProcessTaskItem* pItem = new GtProcessTaskItem(taskData,
                                                         catItem);

        catItem->addItem(pItem);
    }
}

void
GtTaskOverviewModel::addTaskChoices(const QList<gt::gui::ProcessTaskChoices>& choices)
{
    if (choices.isEmpty()) return;

    beginResetModel();
    for (const auto& group : choices)
    {
        if (group.choices.isEmpty()) continue;

        auto* category = categoryItem(group.category.isEmpty() ? group.title : group.category);
        for (const auto& choice : group.choices)
        {
            category->addItem(new TaskChoiceItem(choice));
        }
    }
    endResetModel();
}

std::function<void()>
GtTaskOverviewModel::taskChoice(const QModelIndex& index) const
{
    const auto* item = dynamic_cast<const TaskChoiceItem*>(itemFromIndex(index));
    return item ? item->create : std::function<void()>{};
}

QString
GtTaskOverviewModel::id(GtAbstractProcessItem* item) const
{
    if (!item) return {};

    if (dynamic_cast<TaskChoiceItem*>(item)) return item->objectName();

    GtProcessTaskItem* taskItem = qobject_cast<GtProcessTaskItem*>(item);

    if (!taskItem) return {};

    GtTaskData taskData = taskItem->taskData();

    QString tmpStr = taskData->id;

    if (gtApp->devMode())
    {
        tmpStr = tmpStr + QStringLiteral(" [") +
                 taskData->statusToString(taskData->status) +
                 QStringLiteral("]");
    }

    return tmpStr;
}

QString
GtTaskOverviewModel::version(GtAbstractProcessItem* item) const
{
    if (!item) return {};

    GtProcessTaskItem* taskItem = qobject_cast<GtProcessTaskItem*>(item);

    if (!taskItem) return {};

    GtTaskData taskData = taskItem->taskData();

    return taskData->version.toString();
}

QIcon
GtTaskOverviewModel::icon(GtAbstractProcessItem* item) const
{
    if (!item) return {};

    if (dynamic_cast<TaskChoiceItem*>(item)) return gt::gui::icon::fileDoc();

    GtProcessTaskItem* taskItem = qobject_cast<GtProcessTaskItem*>(item);

    if (!taskItem) return {};

    GtTaskData taskData = taskItem->taskData();

    auto* extendedData = dynamic_cast<GtExtendedTaskDataImpl*>(taskData.get());

    if (!extendedData || extendedData->icon.isNull())
    {
        if (GtObjectUI* oui = gtApp->defaultObjectUI(
                taskData->metaData().className()))
        {
            QIcon icn = oui->icon(nullptr);

            if (!icn.isNull())
            {
                return icn;
            }
        }

        return gt::gui::icon::process();
    }

    return extendedData->icon;
}

QString
GtTaskOverviewModel::description(GtAbstractProcessItem* item) const
{
    if (!item) return {};

    auto* taskItem = qobject_cast<GtProcessTaskItem*>(item);

    if (!taskItem) return {};

    GtTaskData taskData = taskItem->taskData();

    if (taskData->description.isNull())
    {
        return taskData->id;
    }

    return taskData->description;
}

gt::ProcessInformation
GtTaskOverviewModel::processElementInformation(GtAbstractProcessItem* item) const
{
    if (!item) return {};

    if (dynamic_cast<TaskChoiceItem*>(item))
    {
        gt::ProcessInformation info;
        info.id = item->objectName();
        if (const auto* category = item->parentObject()) info.category = category->objectName();
        return info;
    }

    auto* taskItem = qobject_cast<GtProcessTaskItem*>(item);

    if (!taskItem) return {};

    GtTaskData taskData = taskItem->taskData();

    gt::ProcessInformation info;
    info.id = taskData->id;
    info.version = taskData->version;

    QString descriptionVal = taskData->description;
    if (!descriptionVal.isEmpty())
    {
        info.description = descriptionVal;
    }

    QString authorVal = taskData->author;
    if (!authorVal.isEmpty())
    {
        info.author = authorVal;
    }

    QString contactVal = taskData->contact;
    if (!contactVal.isEmpty())
    {
        info.contact = contactVal;
    }

    QString companyVal = taskData->company;
    if (!companyVal.isEmpty())
    {
        info.company = companyVal;
    }

    return info;
}
