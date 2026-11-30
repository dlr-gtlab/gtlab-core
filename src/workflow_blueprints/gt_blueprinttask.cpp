/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprinttask.h"

#include "gt_abstractrunnable.h"
#include "gt_objectfactory.h"
#include "gt_objectlinkproperty.h"

#include "gt_logging.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>

using namespace gt::blueprints;

namespace
{
class WorkflowContext : public GtAbstractRunnable
{
public:
    explicit WorkflowContext(GtAbstractRunnable& outer) : m_outer(outer)
    {
        m_linkedObjects = outer.linkedObjects();
    }

    ~WorkflowContext() override
    {
        // The outer runner owns these objects and collects their results.
        m_linkedObjects.clear();
    }

    void run() override
    {
        m_successfulRun = m_queue.constFirst()->exec();
    }

    QDir tempDir() override { return m_outer.tempDir(); }
    bool clearTempDir(const QString& path) override { return m_outer.clearTempDir(path); }
    QString projectPath() override { return m_outer.projectPath(); }

private:
    GtAbstractRunnable& m_outer;
};
}

BlueprintTask::BlueprintTask()
    : m_snapshot(QStringLiteral("blueprintSnapshot"), tr("Workflow snapshot"))
{
    setObjectName(tr("Blueprint Task"));
    m_snapshot.hide();
    connect(&m_snapshot, &GtAbstractProperty::changed, this, [this] {
        // The process model requests icons during painting, so decode on changes.
        m_iconId = QJsonDocument::fromJson(m_snapshot.getVal().toUtf8())
                       .object().value(QStringLiteral("icon")).toString();
    });
    registerProperty(m_snapshot);

    connect(this, &GtProcessComponent::stateChanged, this, [this](STATE state) {
        if (state != TERMINATION_REQUESTED) return;
        const QMutexLocker lock(&m_runningMutex);
        for (auto* task : m_runningTasks) task->requestInterruption();
    }, Qt::DirectConnection);
}

std::unique_ptr<BlueprintTask>
BlueprintTask::create(const Definition& definition, QString& error)
{
    auto snapshot = definition;
    auto original = instantiate(definition, snapshot.inputs, error);
    if (!original) return {};

    auto instance = std::make_unique<BlueprintTask>();
    instance->setObjectName(definition.name);
    for (const auto& input : snapshot.inputs)
    {
        const auto* source = resolve(*original, input);
        auto property = source ? gtObjectFactory->createProperty(
            gtObjectFactory->propertyTypeId(*source), input.id) : nullptr;
        if (!property || !property->applyConfiguration(source->configuration()) ||
            !property->setValueFromVariant(source->valueToVariant(), {}))
        {
            error = tr("The input %1 cannot be restored as a dynamic property.").arg(input.name);
            return {};
        }
        property->setObjectName(input.name);
        property->setBrief(input.description);
        property->setCategory(input.group.isEmpty() ? tr("Inputs") : input.group);
        property->setOptional(source->isOptional());
        if (source->isOptional()) property->setActive(source->isActive());
        if (!instance->addDynamicProperty(std::move(property)))
        {
            error = tr("Could not add the input %1 to the blueprint task.").arg(input.name);
            return {};
        }
    }
    snapshot.task = original->toMemento().toByteArray();
    instance->m_snapshot.setVal(QString::fromUtf8(writeDefinition(snapshot)));
    return instance;
}

QString
BlueprintTask::iconId() const
{
    return m_iconId;
}

std::optional<Definition>
BlueprintTask::definition(QString& error) const
{
    return readDefinition(m_snapshot.getVal().toUtf8(), error);
}

std::unique_ptr<GtTask>
BlueprintTask::workflow(QString& error, const FindObject& findObject) const
{
    const auto snapshot = definition(error);
    if (!snapshot) return {};
    auto task = restore(*snapshot, error);
    if (!task) return {};

    for (const auto& input : snapshot->inputs)
    {
        const auto* value = findProperty(input.id);
        auto* target = resolve(*task, input);
        if (!value || !target || value->metaObject() != target->metaObject())
        {
            error = tr("The input %1 no longer matches the workflow.").arg(input.name);
            return {};
        }
        if (target->isOptional())
        {
            target->setActive(value->isActive());
            if (!value->isActive()) continue;
        }
        if (const auto* link = qobject_cast<const GtObjectLinkProperty*>(value);
            link && findObject)
        {
            const auto uuid = link->linkedObjectUUID();
            const auto* object = task->getObjectByUuid(uuid);
            if (!object) object = findObject(uuid);
            if ((!object || !link->isAllowed(*object)) &&
                !(uuid.isEmpty() && link->isOptional()))
            {
                error = tr("Select a valid object for %1.").arg(input.name);
                return {};
            }
        }
        if (!target->setValueFromVariant(value->valueToVariant(), {}) || !target->isValid())
        {
            error = tr("Invalid value for the input %1.").arg(input.name);
            return {};
        }
    }
    return task;
}

bool
BlueprintTask::exec()
{
    const auto success = GtTask::exec();
    if (!success && isInterruptionRequested()) setState(TERMINATED);
    return success;
}

bool
BlueprintTask::childAccepted(GtObject* child)
{
    return !qobject_cast<GtProcessComponent*>(child) && GtTask::childAccepted(child);
}

bool
BlueprintTask::runIteration()
{
    if (!processComponents().isEmpty())
    {
        gtError() << tr("A Blueprint Task cannot run with additional process steps.");
        return false;
    }

    const auto outer = runnable();
    QString error;
    auto task = workflow(error, [outer](const QString& uuid) {
        return outer->data<GtObject*>(uuid);
    });
    if (!task)
    {
        gtError() << error;
        return false;
    }

    connect(task.get(), &GtProcessComponent::progressStateChanged,
            this, &GtProcessComponent::setProgress, Qt::DirectConnection);
    WorkflowContext context(*outer);
    if (!context.appendProcessComponent(task.get())) return false;
    auto* inner = task.release();
    {
        const QMutexLocker lock(&m_runningMutex);
        if (isInterruptionRequested()) return false;
        m_runningTasks = inner->findChildren<GtTask*>();
        m_runningTasks.prepend(inner);
    }
    const auto clear = qScopeGuard([this] {
        const QMutexLocker lock(&m_runningMutex);
        m_runningTasks.clear();
    });

    context.run();
    if (isInterruptionRequested() || !context.successful()) return false;
    if (inner->currentState() == WARN_FINISHED) setState(WARN_FINISHED);
    return true;
}
