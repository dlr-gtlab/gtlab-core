/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_runnable.cpp
 *
 *  Created on: 22.03.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QDir>

#include <optional>

#include "gt_runnable.h"

#include "gt_exceptions.h"
#include "gt_objectmemento.h"
#include "gt_objectfactory.h"
#include "gt_coreapplication.h"
#include "gt_task.h"
#include "gt_project.h"
#include "gt_logging.h"
#include "internal/gt_legacyprojectaccess.h"

GtRunnable::GtRunnable(QString projectPath) :
    GtRunnable(std::move(projectPath), GtExecutionContext())
{
}

GtRunnable::GtRunnable(QString projectPath,
                       GtExecutionContext executionContext) :
    m_projectPath{std::move(projectPath)},
    m_executionContext{std::move(executionContext)}
{
    setObjectName("GtRunnable");
}

void
GtRunnable::run()
{
    std::optional<GtExecutionContextScope> contextScope;
    if (m_executionContext.isValid())
    {
        contextScope.emplace(m_executionContext);
    }

    bool success = true;

    readObjects();

    // set all states to QUEUED
    for (GtProcessComponent* calc : qAsConst(m_queue))
    {
        calc->setStateRecursively(GtProcessComponent::QUEUED);
    }

    for (GtProcessComponent* pc : qAsConst(m_queue))
    {
        // marks the component as executing on this thread for developer
        // diagnostics only, e.g. legacy project access warnings
        GtProcessComponentExecutionScope componentScope(pc);

        try
        {
            success = pc->exec();
        }
        catch (GTlabException& e)
        {
            gtError() << tr("Process element %1 crashed. Error message:")
                             .arg(pc->objectName())
                      << e.errMsg();
            success = false;
        }
        catch (std::exception& e)
        {
            gtError() << tr("Process element %1 crashed. Error message:")
                             .arg(pc->objectName())
                      << e.what();
            success = false;
        }
        catch (...)
        {
            gtError() << tr("Process element %1 crashed with unhandled "
                            "exception")
                             .arg(pc->objectName());
            success = false;
        }

        // success
        if (success) continue;

        pc->setState(GtProcessComponent::FAILED);

        // failure
        gtError() << tr("Calculator execution failed!");

        auto const tasks = pc->findChildren<GtTask*>();

        for (GtTask* task : tasks)
        {
            if (task->currentState() ==
                GtProcessComponent::TERMINATION_REQUESTED)
            {
                task->setState(GtProcessComponent::TERMINATED);
            }

            if (task->currentState() == GtProcessComponent::TERMINATED &&
                pc->currentState() != GtProcessComponent::TERMINATED)
            {
                pc->setState(GtProcessComponent::TERMINATED);
            }
        }
        break;
    }

    if (success)
    {
        writeObjects();
    }

    m_successfulRun = success;

    emit runnableFinished();
}

void
GtRunnable::requestInterruption()
{
    QList<GtTask*> tasks;

    foreach (GtProcessComponent* calc, m_queue)
    {
        GtTask* task = qobject_cast<GtTask*>(calc);

        if (task)
        {
            tasks << task;
        }

        tasks.append(calc->findChildren<GtTask*>());
    }

    foreach (GtTask* task, tasks)
    {
        task->requestInterruption();
    }
}

QDir
GtRunnable::tempDir()
{
    return GtCoreApplication::applicationTempDir();
}

QString
GtRunnable::projectPath()
{
    if (auto const* context = GtExecutionContext::current())
    {
        return context->projectPath();
    }

    if (!m_projectPath.isEmpty())
    {
        return m_projectPath;
    }

    if (!gtApp->currentProject())
    {
        return QString();
    }

    return gtApp->currentProject()->path();
}

bool
GtRunnable::clearTempDir(const QString& path)
{
    return GtCoreApplication::removeTempDir(path);
}

void
GtRunnable::readObjects()
{
    for (GtObjectMemento& memento : m_inputData)
    {
        auto obj = memento.restore_unique(gtObjectFactory);

        if (obj)
        {
            m_linkedObjects.append(obj.release());
        }
    }
}

void
GtRunnable::writeObjects()
{
    for (GtObject* obj : qAsConst(m_linkedObjects))
    {
        m_outputData << GtObjectMemento(obj);
    }
}
