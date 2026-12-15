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

namespace
{

/**
 * @brief Returns the process component that most likely threw an exception.
 *
 * During exception propagation the execution scope is unwound, so the
 * component that threw can no longer be queried directly. Instead, the
 * chain of components that are still running (or connecting) is walked
 * down; the deepest such component is assumed to be the thrower. Falls
 * back to the given process component if no running component is found.
 */
GtProcessComponent*
findCrashedComponent(GtProcessComponent* pc)
{
    GtProcessComponent* thrower = pc;

    while (true)
    {
        GtProcessComponent* next = nullptr;

        for (GtProcessComponent* child :
             thrower->findDirectChildren<GtProcessComponent*>())
        {
            auto const state = child->currentState();

            if (state == GtProcessComponent::RUNNING ||
                state == GtProcessComponent::CONNECTING)
            {
                next = child;
                break;
            }
        }

        if (!next) break;

        thrower = next;
    }

    return thrower;
}

/**
 * @brief Resets the states of a process component and its descendants
 *        after an exception occurred.
 *
 * Running components are marked as failed, components that have not been
 * executed yet are marked as skipped, and components whose termination has
 * already been requested remain terminated. Components in a terminal state
 * are left untouched.
 */
void
resetStatesAfterCrash(GtProcessComponent* comp)
{
    if (!comp) return;

    switch (comp->currentState())
    {
        case GtProcessComponent::RUNNING:
        case GtProcessComponent::CONNECTING:
            comp->setState(GtProcessComponent::FAILED);
            break;
        case GtProcessComponent::QUEUED:
            comp->setState(GtProcessComponent::SKIPPED);
            break;
        case GtProcessComponent::TERMINATION_REQUESTED:
            comp->setState(GtProcessComponent::TERMINATED);
            break;
        default:
            break;
    }

    for (GtProcessComponent* child :
         comp->findDirectChildren<GtProcessComponent*>())
    {
        resetStatesAfterCrash(child);
    }
}

} // namespace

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

    for (int i = 0; i < m_queue.size(); ++i)
    {
        GtProcessComponent* pc = m_queue.at(i);

        // marks the component as executing on this thread for developer
        // diagnostics only, e.g. legacy project access warnings
        GtProcessComponentExecutionScope componentScope(pc);

        bool crashed = false;
        GtProcessComponent* thrower = pc;

        try
        {
            success = pc->exec();
        }
        catch (GTlabException& e)
        {
            // the execution scope is unwound during exception propagation,
            // so the component that actually threw is looked up via the
            // chain of still running components
            thrower = findCrashedComponent(pc);

            gtError() << tr("Process element %1 crashed. Error message:")
                             .arg(thrower->objectName())
                      << e.errMsg();
            success = false;
            crashed = true;
        }
        catch (std::exception& e)
        {
            thrower = findCrashedComponent(pc);

            gtError() << tr("Process element %1 crashed. Error message:")
                             .arg(thrower->objectName())
                      << e.what();
            success = false;
            crashed = true;
        }
        catch (...)
        {
            thrower = findCrashedComponent(pc);

            gtError() << tr("Process element %1 crashed with unhandled "
                            "exception")
                             .arg(thrower->objectName());
            success = false;
            crashed = true;
        }

        // success
        if (success) continue;

        if (crashed)
        {
            // reset the states of the whole tree of the crashed component:
            // running components are marked as failed, unexecuted components
            // as skipped and components with requested termination stay
            // terminated
            resetStatesAfterCrash(pc);

            // the component that actually threw is marked as failed; a
            // thrower whose termination has already been requested keeps
            // its terminated state
            auto const throwerState = thrower->currentState();

            if (throwerState == GtProcessComponent::SKIPPED ||
                throwerState == GtProcessComponent::FAILED)
            {
                thrower->setState(GtProcessComponent::FAILED);
            }

            // mark all remaining queue entries as skipped
            for (int j = i + 1; j < m_queue.size(); ++j)
            {
                resetStatesAfterCrash(m_queue.at(j));
            }

            break;
        }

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
