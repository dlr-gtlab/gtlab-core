/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTTASK_H
#define GT_BLUEPRINTTASK_H

#include "gt_workflowblueprint.h"

#include "gt_stringproperty.h"
#include "gt_task.h"

#include <QMutex>

#include <functional>

namespace gt::blueprints
{
class BlueprintTask : public GtTask
{
    Q_OBJECT

public:
    Q_INVOKABLE BlueprintTask();

    using FindObject = std::function<const GtObject*(const QString&)>;

    static std::unique_ptr<BlueprintTask> create(const Definition& definition, QString& error);
    QString iconId() const;
    std::optional<Definition> definition(QString& error) const;
    std::unique_ptr<GtTask> workflow(QString& error, const FindObject& findObject = {}) const;

    bool exec() override;

protected:
    bool childAccepted(GtObject* child) override;
    bool runIteration() override;

private:
    GtStringProperty m_snapshot;
    QString m_iconId;
    QMutex m_runningMutex;
    QList<GtTask*> m_runningTasks;
};
}

#endif
