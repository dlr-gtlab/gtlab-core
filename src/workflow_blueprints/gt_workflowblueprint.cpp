/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_workflowblueprint.h"

#include "gt_abstractproperty.h"
#include "gt_deepcopytask.h"
#include "gt_dummyproperty.h"
#include "gt_objectfactory.h"
#include "gt_objectlinkproperty.h"
#include "gt_objectmemento.h"
#include "gt_objectuuidmap.h"
#include "gt_propertyconnection.h"
#include "gt_propertyreference.h"
#include "gt_propertystructcontainer.h"
#include "gt_relativeobjectlinkproperty.h"
#include "gt_structproperty.h"
#include "gt_task.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

using namespace gt::blueprints;

namespace
{
bool
isId(const QString& text)
{
    const QUuid uuid(text);
    return !uuid.isNull() && uuid.toString() == text;
}

QList<GtObject*>
objects(GtTask& root)
{
    auto result = root.findChildren<GtObject*>();
    result.prepend(&root);
    return result;
}

QList<GtAbstractProperty*>
properties(GtObject& object)
{
    auto result = object.fullPropertyList();
    for (auto container : object.propertyContainers())
    {
        for (auto& entry : container.get())
        {
            result.append(entry.properties());
        }
    }
    return result;
}

GtAbstractProperty*
resolveEndpoint(GtObject& root, const QString& owner, const QString& reference)
{
    bool valid = false;
    const auto propertyReference = GtPropertyReference::fromString(reference, valid);
    auto* component = root.getObjectByUuid(owner);
    return valid && component ? propertyReference.resolve(*component) : nullptr;
}

bool
isWritable(GtAbstractProperty& property)
{
    return !property.isHidden() && !property.isReadOnly() &&
           !property.isMonitoring() && property.properties().isEmpty();
}

QString
treeProblem(const GtObjectMemento& item)
{
    if (item.isFlagEnabled(GtObjectMemento::IsUnresolved) ||
        !gtObjectFactory->knownClass(item.className()))
    {
        return QObject::tr("Template object %1 requires class %2.")
            .arg(item.ident(), item.className());
    }
    for (const auto& property : item.dynamicProperties)
    {
        if (!gtObjectFactory->hasPropertyFactory(property.typeId))
        {
            return QObject::tr("Property %1 requires property type %2.")
                .arg(property.ident, property.typeId);
        }
    }
    for (const auto& child : item.childObjects)
    {
        const auto error = treeProblem(child);
        if (!error.isEmpty()) return error;
    }
    return {};
}

QString
relativeLinkProblem(GtTask& task)
{
    for (auto* object : objects(task))
    {
        for (auto* property : properties(*object))
        {
            const auto* link = qobject_cast<GtRelativeObjectLinkProperty*>(property);
            if (link && !link->getVal().isEmpty() && !task.getObjectByUuid(link->getVal()))
            {
                return QObject::tr("Relative link %1 on %2 points outside the task.")
                            .arg(link->objectName(), object->objectName());
            }
        }
    }
    return {};
}

std::unique_ptr<GtTask>
copyTree(GtTask& original, GtObjectUUIDMap& mapping)
{
    auto copy = gt::utils::process::deepCopyTask(&original, mapping);
    if (!copy) return {};

    for (auto* object : objects(*copy))
    {
        for (auto* property : properties(*object))
        {
            if (auto* link = qobject_cast<GtObjectLinkProperty*>(property))
            {
                const auto mapped = mapping.copiedUuid(link->linkedObjectUUID());
                if (!mapped.isEmpty()) link->setVal(mapped);
            }
            else if (auto* link = qobject_cast<GtRelativeObjectLinkProperty*>(property))
            {
                const auto mapped = mapping.copiedUuid(link->getVal());
                if (!mapped.isEmpty()) link->setVal(mapped);
            }
        }
    }
    return copy;
}
}

QString
gt::blueprints::newId()
{
    return QUuid::createUuid().toString();
}

QJsonArray
gt::blueprints::writeInputs(const QList<Input>& inputs)
{
    QJsonArray result;
    for (const auto& input : inputs)
    {
        result.append(QJsonObject{{"id", input.id}, {"owner", input.owner},
                                  {"property", input.reference}, {"name", input.name},
                                  {"description", input.description}, {"group", input.group}});
    }
    return result;
}

std::optional<QList<Input>>
gt::blueprints::readInputs(const QJsonArray& data)
{
    QList<Input> result;
    QSet<QString> ids;
    QSet<QString> properties;
    for (const auto& value : data)
    {
        const auto entry = value.toObject();
        Input input{entry["id"].toString(), entry["owner"].toString(),
                    entry["property"].toString(), entry["name"].toString(),
                    entry["description"].toString(), entry["group"].toString()};
        bool valid = false;
        GtPropertyReference::fromString(input.reference, valid);
        const auto key = input.owner + QLatin1Char(':') + input.reference;
        if (!isId(input.id) || QUuid(input.owner).isNull() || !valid ||
            input.name.trimmed().isEmpty() || ids.contains(input.id) ||
            properties.contains(key))
        {
            return std::nullopt;
        }
        ids.insert(input.id);
        properties.insert(key);
        result.append(std::move(input));
    }
    return result;
}

QByteArray
gt::blueprints::writeDefinition(const Definition& definition)
{
    QJsonObject object{
        {"format", 1}, {"id", definition.id}, {"revision", definition.revision},
        {"name", definition.name}, {"task", QString::fromUtf8(definition.task)},
        {"inputs", writeInputs(definition.inputs)}};
    if (!definition.category.isEmpty()) object.insert("category", definition.category);
    if (!definition.description.isEmpty()) object.insert("description", definition.description);
    if (!definition.iconId.isEmpty()) object.insert("icon", definition.iconId);
    return QJsonDocument(object).toJson();
}

std::optional<Definition>
gt::blueprints::readDefinition(const QByteArray& data, QString& error)
{
    const auto root = QJsonDocument::fromJson(data).object();
    auto inputs = readInputs(root["inputs"].toArray());
    Definition definition{root["id"].toString(), root["revision"].toString(),
                          root["name"].toString(), root["task"].toString().toUtf8(),
                          inputs.value_or(QList<Input>{}),
                          root["category"].toString(), root["description"].toString(),
                          root["icon"].toString()};
    if (root["format"].toInt() != 1 || !isId(definition.id) ||
        !isId(definition.revision) || definition.name.trimmed().isEmpty() ||
        !root["inputs"].isArray() || !inputs ||
        GtObjectMemento(definition.task).isNull())
    {
        error = QObject::tr("The blueprint file is invalid or uses an unsupported format.");
        return std::nullopt;
    }
    error.clear();
    return definition;
}

GtAbstractProperty*
gt::blueprints::resolve(GtObject& tree, const Input& input)
{
    return resolveEndpoint(tree, input.owner, input.reference);
}

QString
gt::blueprints::templateProblem(const Definition& definition)
{
    return treeProblem(GtObjectMemento(definition.task));
}

bool
gt::blueprints::isEligible(GtTask& tree, const Input& input)
{
    auto* owner = qobject_cast<GtProcessComponent*>(tree.getObjectByUuid(input.owner));
    bool valid = false;
    const auto reference = GtPropertyReference::fromString(input.reference, valid);
    if (!owner || !valid) return false;

    if (!reference.containerId().isEmpty())
    {
        const auto* container = owner->findPropertyContainer(reference.containerId());
        if (!container || (container->getFlags() &
            (GtPropertyStructContainer::Hidden | GtPropertyStructContainer::ReadOnly)))
        {
            return false;
        }
    }
    auto* property = reference.resolve(*owner);
    if (!property || !isWritable(*property)) return false;

    for (const auto* connection : tree.findChildren<GtPropertyConnection*>())
    {
        if (connection->targetUuid() == input.owner &&
            connection->targetProp() == input.reference)
        {
            return false;
        }
    }
    return true;
}

QList<Input>
gt::blueprints::eligibleInputs(GtTask& tree, GtObject& component)
{
    QList<Input> result;
    auto append = [&](GtAbstractProperty* property, const GtPropertyReference& reference) {
        if (!property || !isWritable(*property)) return;
        if (gtObjectFactory->propertyTypeId(*property).isEmpty()) return;
        Input input{newId(), component.uuid(), reference.toString(),
                    property->objectName(), property->brief(), {}};
        if (input.name.isEmpty()) input.name = property->ident();
        if (isEligible(tree, input)) result.append(std::move(input));
    };

    for (auto* property : component.fullPropertyList())
    {
        append(property, GtPropertyReference(property->ident()));
    }
    for (auto container : component.propertyContainers())
    {
        if (container.get().getFlags() &
            (GtPropertyStructContainer::Hidden | GtPropertyStructContainer::ReadOnly))
        {
            continue;
        }
        for (auto& entry : container.get())
        {
            for (auto* property : entry.properties())
            {
                append(property, GtPropertyReference(container.get().ident(),
                                                      entry.ident(), property->ident()));
            }
        }
    }
    return result;
}

std::unique_ptr<GtTask>
gt::blueprints::capture(GtTask& task, QString& error)
{
    error = relativeLinkProblem(task);
    if (!error.isEmpty()) return {};

    GtObjectUUIDMap mapping;
    auto copy = copyTree(task, mapping);
    if (!copy) error = QObject::tr("The task could not be copied.");
    return copy;
}

std::unique_ptr<GtTask>
gt::blueprints::restore(const Definition& definition, QString& error)
{
    GtObjectMemento memento(definition.task);
    error = treeProblem(memento);
    if (!error.isEmpty()) return {};

    auto task = memento.restore_unique<GtTask>(gtObjectFactory);
    if (!task)
    {
        error = QObject::tr("Could not restore task class %1. Check the installed modules.")
                    .arg(memento.className());
        return {};
    }

    QSet<QString> uuids;
    for (auto* object : objects(*task))
    {
        if (object->isDummy() || QUuid(object->uuid()).isNull() ||
            uuids.contains(object->uuid()))
        {
            error = QObject::tr("The template contains an unavailable or invalid object: %1.")
                        .arg(object->objectName());
            return {};
        }
        uuids.insert(object->uuid());
        for (auto* property : properties(*object))
        {
            if (qobject_cast<GtDummyProperty*>(property))
            {
                error = QObject::tr("Unavailable property %1 on %2.")
                    .arg(property->objectName(), object->objectName());
                return {};
            }
        }
    }
    error = relativeLinkProblem(*task);
    if (!error.isEmpty()) return {};

    for (const auto& input : definition.inputs)
    {
        if (!isEligible(*task, input))
        {
            error = QObject::tr("The input %1 is no longer eligible.").arg(input.name);
            return {};
        }
    }
    return task;
}

std::unique_ptr<GtTask>
gt::blueprints::instantiate(const Definition& definition, QList<Input>& inputs,
                            QString& error)
{
    auto original = restore(definition, error);
    if (!original) return {};

    GtObjectUUIDMap mapping;
    auto copy = copyTree(*original, mapping);
    if (!copy)
    {
        error = QObject::tr("Could not instantiate the blueprint task.");
        return {};
    }

    auto mapped = definition.inputs;
    for (auto& input : mapped)
    {
        input.owner = mapping.copiedUuid(input.owner);
        if (!isEligible(*copy, input))
        {
            error = QObject::tr("Could not locate copied input %1.").arg(input.name);
            return {};
        }
    }
    inputs = std::move(mapped);
    return copy;
}

std::optional<Definition>
gt::blueprints::portable(const Definition& definition, QString& error)
{
    auto task = restore(definition, error);
    if (!task) return std::nullopt;

    QSet<GtAbstractProperty*> exposed;
    for (const auto& input : definition.inputs)
    {
        exposed.insert(resolve(*task, input));
    }

    QHash<GtAbstractProperty*, GtAbstractProperty*> sources;
    for (const auto* connection : task->findChildren<GtPropertyConnection*>())
    {
        auto* target = resolveEndpoint(*task, connection->targetUuid(),
                                       connection->targetProp());
        auto* source = resolveEndpoint(*task, connection->sourceUuid(),
                                       connection->sourceProp());
        if (target && source) sources.insert(target, source);
    }

    QList<GtObjectLinkProperty*> toClear;
    for (auto* object : objects(*task))
    {
        for (auto* property : properties(*object))
        {
            auto* link = qobject_cast<GtObjectLinkProperty*>(property);
            if (!link || link->linkedObjectUUID().isEmpty() ||
                task->getObjectByUuid(link->linkedObjectUUID()))
            {
                continue;
            }

            QSet<GtAbstractProperty*> visited;
            auto* source = property;
            while (source && !exposed.contains(source) && !visited.contains(source))
            {
                visited.insert(source);
                source = sources.value(source);
            }
            if (!source || !exposed.contains(source))
            {
                error = QObject::tr("Expose the project link %1 on %2 before exporting.")
                            .arg(property->objectName(), object->objectName());
                return std::nullopt;
            }
            toClear.append(link);
        }
    }

    for (auto* link : toClear) link->setVal(QString{});
    auto result = definition;
    result.task = task->toMemento().toByteArray();
    return result;
}
