/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_WORKFLOWBLUEPRINT_H
#define GT_WORKFLOWBLUEPRINT_H

#include <QByteArray>
#include <QJsonArray>
#include <QList>
#include <QString>

#include <memory>
#include <optional>

class GtAbstractProperty;
class GtObject;
class GtTask;

namespace gt::blueprints
{
struct Input
{
    QString id;
    QString owner;
    QString reference;
    QString name;
    QString description;
    QString group;
};

struct Definition
{
    QString id;
    QString revision;
    QString name;
    QByteArray task;
    QList<Input> inputs;
    QString category;
    QString description;
    QString iconId{};
};

QString newId();
QJsonArray writeInputs(const QList<Input>& inputs);
std::optional<QList<Input>> readInputs(const QJsonArray& data);
QByteArray writeDefinition(const Definition& definition);
std::optional<Definition> readDefinition(const QByteArray& data, QString& error);
QString templateProblem(const Definition& definition);

GtAbstractProperty* resolve(GtObject& tree, const Input& input);
QList<Input> eligibleInputs(GtTask& tree, GtObject& component);
bool isEligible(GtTask& tree, const Input& input);

std::unique_ptr<GtTask> capture(GtTask& task, QString& error);
std::unique_ptr<GtTask> restore(const Definition& definition, QString& error);
std::unique_ptr<GtTask> instantiate(const Definition& definition,
                                    QList<Input>& inputs, QString& error);
std::optional<Definition> portable(const Definition& definition, QString& error);
}

#endif
