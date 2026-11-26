/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "test_gt_processtestclasses.h"

#include "gt_blueprintcatalog.h"
#include "gt_workflowblueprint.h"

#include "gt_objectfactory.h"
#include "gt_objectlinkproperty.h"
#include "gt_objectmemento.h"
#include "gt_propertyconnection.h"
#include "gt_task.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace
{
class BlueprintTestCalculator : public TestGtCalculator
{
    Q_OBJECT

public:
    Q_INVOKABLE BlueprintTestCalculator()
    {
        registerProperty(link);
    }

    GtObjectLinkProperty link{QStringLiteral("compressor"), QStringLiteral("Compressor"),
                              {}, this, {QStringLiteral("GtObject")}};
};
}

TEST(TestWorkflowBlueprint, EncodesIdentityAndRejectsDuplicateInputs)
{
    GtTask task;
    task.setObjectName(QStringLiteral("Example"));
    gt::blueprints::Definition definition;
    definition.id = gt::blueprints::newId();
    definition.revision = gt::blueprints::newId();
    definition.name = task.objectName();
    definition.task = task.toMemento().toByteArray();
    definition.category = QStringLiteral("Aerodynamics / Compressors");
    definition.description = QStringLiteral("Optimizes the operating point.\nUses a project object.");

    QString error;
    const auto serialized = gt::blueprints::writeDefinition(definition);
    const auto loaded = gt::blueprints::readDefinition(serialized, error);
    ASSERT_TRUE(loaded) << error.toStdString();
    EXPECT_EQ(loaded->id, definition.id);
    EXPECT_EQ(loaded->revision, definition.revision);
    EXPECT_EQ(loaded->task, definition.task);
    EXPECT_EQ(loaded->category, definition.category);
    EXPECT_EQ(loaded->description, definition.description);

    auto previous = QJsonDocument::fromJson(serialized).object();
    previous.remove(QStringLiteral("category"));
    previous.remove(QStringLiteral("description"));
    const auto previousBytes = QJsonDocument(previous).toJson();
    const auto legacy = gt::blueprints::readDefinition(previousBytes, error);
    ASSERT_TRUE(legacy) << error.toStdString();
    EXPECT_TRUE(legacy->category.isEmpty());
    EXPECT_TRUE(legacy->description.isEmpty());
    EXPECT_EQ(gt::blueprints::writeDefinition(*legacy), previousBytes);

    gt::blueprints::Input input;
    input.id = gt::blueprints::newId();
    input.owner = task.uuid();
    input.reference = QStringLiteral("input");
    input.name = QStringLiteral("Input");
    definition.inputs = {input, input};
    EXPECT_FALSE(gt::blueprints::readDefinition(
        gt::blueprints::writeDefinition(definition), error));
}

TEST(TestWorkflowBlueprint, SavesIndividuallyAndPreservesUnreadableFiles)
{
    using namespace gt::blueprints;
    QTemporaryDir storage;
    ASSERT_TRUE(storage.isValid());
    QDir dir(storage.path());
    QFile broken(dir.filePath(QStringLiteral("invalid.gtblueprint")));
    ASSERT_TRUE(broken.open(QIODevice::WriteOnly));
    ASSERT_GT(broken.write("unreadable"), 0);
    broken.close();

    if (!gtObjectFactory->knownClass(GT_CLASSNAME(GtTask)))
    {
        gtObjectFactory->registerClass(GtTask::staticMetaObject, QStringLiteral("UnitTest"));
    }
    GtTask task;
    Definition definition{newId(), newId(), QStringLiteral("Workflow"),
                          task.toMemento().toByteArray(), {}};
    auto catalog = Catalog::load(dir);
    catalog->put(definition);
    const auto taskId = newId();
    catalog->recordOrigin(taskId, {definition.id, definition.revision, definition.name, {}});
    const auto path = dir.filePath(definition.id + QStringLiteral(".gtblueprint"));
    EXPECT_FALSE(QFile::exists(path));
    ASSERT_TRUE(catalog->save(dir));
    EXPECT_TRUE(QFile::exists(path));

    auto unavailable = definition;
    unavailable.id = newId();
    auto unknownType = GtObjectMemento(unavailable.task);
    unknownType.setClassName(QStringLiteral("UnavailableBlueprintTask"));
    unavailable.task = unknownType.toByteArray();
    QString writeError;
    const auto unavailableFile = unavailable.id + QStringLiteral(".gtblueprint");
    ASSERT_TRUE(writeFile(dir.filePath(unavailableFile), writeDefinition(unavailable), writeError));

    catalog = Catalog::load(dir);
    EXPECT_TRUE(catalog->unavailableFiles().contains(unavailableFile));
    ASSERT_TRUE(catalog->definition(definition.id));
    EXPECT_EQ(catalog->definition(definition.id)->revision, definition.revision);
    catalog->remove(definition.id);
    ASSERT_TRUE(catalog->save(dir));
    EXPECT_FALSE(QFile::exists(path));
    EXPECT_TRUE(QFile::exists(dir.filePath(unavailableFile)));
    const auto savedOrigin = Catalog::load(dir)->origin(taskId);
    ASSERT_TRUE(savedOrigin);
    EXPECT_EQ(savedOrigin->revision, definition.revision);
    ASSERT_TRUE(broken.open(QIODevice::ReadOnly));
    EXPECT_EQ(broken.readAll(), QByteArray("unreadable"));
}

TEST(TestWorkflowBlueprint, MovesBlueprintsAndRenamesCategoryBranches)
{
    using namespace gt::blueprints;
    QTemporaryDir storage;
    ASSERT_TRUE(storage.isValid());
    const QDir dir(storage.path());
    if (!gtObjectFactory->knownClass(GT_CLASSNAME(GtTask)))
    {
        gtObjectFactory->registerClass(GtTask::staticMetaObject, QStringLiteral("UnitTest"));
    }

    GtTask task;
    const auto memento = task.toMemento().toByteArray();
    const Definition direct{newId(), newId(), QStringLiteral("Direct"), memento, {},
                            QStringLiteral("Aero"), {}};
    const Definition nested{newId(), newId(), QStringLiteral("Nested"), memento, {},
                            QStringLiteral(" Aero/ Compressors "), {}};
    const Definition other{newId(), newId(), QStringLiteral("Other"), memento, {},
                           QStringLiteral("Aerodynamics"), {}};
    const Definition ungrouped{newId(), newId(), QStringLiteral("Ungrouped"), memento, {}, {}, {}};
    Catalog catalog;
    catalog.put(direct);
    catalog.put(nested);
    catalog.put(other);
    catalog.put(ungrouped);
    const auto instanceId = newId();
    catalog.recordOrigin(instanceId, {direct.id, direct.revision, direct.name, {}});

    QString error;
    EXPECT_FALSE(catalog.renameCategory({QStringLiteral("Aero")}, QStringLiteral("Aero / New"), error));
    EXPECT_FALSE(error.isEmpty());
    EXPECT_FALSE(catalog.renameCategory({QStringLiteral("Aero")}, QStringLiteral("Aerodynamics"), error));
    EXPECT_FALSE(error.isEmpty());
    ASSERT_TRUE(catalog.definition(direct.id));
    EXPECT_EQ(catalog.definition(direct.id)->revision, direct.revision);
    ASSERT_TRUE(catalog.definition(nested.id));
    EXPECT_EQ(catalog.definition(nested.id)->category, nested.category);

    EXPECT_TRUE(catalog.renameCategory({QStringLiteral("Aero")}, QStringLiteral("Fluid Dynamics"), error));
    EXPECT_TRUE(error.isEmpty());
    EXPECT_TRUE(catalog.moveBlueprint(ungrouped.id, {QStringLiteral("Fluid Dynamics")}));
    EXPECT_FALSE(catalog.moveBlueprint(ungrouped.id, {QStringLiteral("Fluid Dynamics")}));
    EXPECT_TRUE(catalog.moveBlueprint(direct.id, {}));
    ASSERT_TRUE(catalog.save(dir));

    const auto loaded = Catalog::load(dir);
    ASSERT_TRUE(loaded->definition(nested.id));
    EXPECT_EQ(loaded->definition(nested.id)->category, QStringLiteral("Fluid Dynamics / Compressors"));
    EXPECT_NE(loaded->definition(nested.id)->revision, nested.revision);
    ASSERT_TRUE(loaded->definition(other.id));
    EXPECT_EQ(loaded->definition(other.id)->revision, other.revision);
    ASSERT_TRUE(loaded->definition(ungrouped.id));
    EXPECT_EQ(loaded->definition(ungrouped.id)->category, QStringLiteral("Fluid Dynamics"));
    ASSERT_TRUE(loaded->definition(direct.id));
    EXPECT_TRUE(loaded->definition(direct.id)->category.isEmpty());
    EXPECT_EQ(loaded->definition(direct.id)->task, direct.task);
    ASSERT_TRUE(loaded->origin(instanceId));
    EXPECT_EQ(loaded->origin(instanceId)->revision, direct.revision);
}

TEST(TestWorkflowBlueprint, CopiesCustomTaskAndRebindsOnePortableInput)
{
    using namespace gt::blueprints;
    gtObjectFactory->registerClass(BlueprintTestCalculator::staticMetaObject,
                                   QStringLiteral("UnitTest"));
    if (!gtObjectFactory->knownClass(GT_CLASSNAME(TestTaskWithRelativeObjectLinkProperty)))
    {
        gtObjectFactory->registerClass(TestTaskWithRelativeObjectLinkProperty::staticMetaObject,
                                       QStringLiteral("UnitTest"));
    }
    TestTaskWithRelativeObjectLinkProperty source;
    source.setFactory(gtObjectFactory);
    auto* first = new BlueprintTestCalculator;
    auto* second = new BlueprintTestCalculator;
    source.appendChild(first);
    source.appendChild(second);
    first->setObjectName(QStringLiteral("Calculator"));
    second->setObjectName(first->objectName());
    source.propRelObjLink()->setVal(second->uuid());

    GtObject sourceObject;
    first->link.setVal(sourceObject.uuid());
    auto* connection = new GtPropertyConnection;
    connection->setSourceUuid(first->uuid());
    connection->setTargetUuid(second->uuid());
    connection->setSourceProp(first->link.ident());
    connection->setTargetProp(second->link.ident());
    source.appendChild(connection);
    connection->makeConnection();
    ASSERT_TRUE(connection->isConnected());

    Input input{newId(), first->uuid(), first->link.ident(),
                QStringLiteral("Compressor"), {}, {}};
    Definition local{newId(), newId(), QStringLiteral("Compressor example"),
                     source.toMemento().toByteArray(), {input}};
    QString error;
    auto shared = portable(local, error);
    ASSERT_TRUE(shared) << error.toStdString();
    EXPECT_EQ(first->link.linkedObjectUUID(), sourceObject.uuid());

    QList<Input> firstInputs;
    QList<Input> secondInputs;
    auto firstTask = instantiate(*shared, firstInputs, error);
    ASSERT_TRUE(firstTask) << error.toStdString();
    auto secondTask = instantiate(*shared, secondInputs, error);
    ASSERT_TRUE(secondTask) << error.toStdString();
    EXPECT_NE(firstTask->uuid(), secondTask->uuid());

    const auto check = [](GtTask& task, const Input& binding, const QString& uuid) {
        auto* concrete = qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(&task);
        ASSERT_NE(concrete, nullptr);
        auto* link = qobject_cast<GtObjectLinkProperty*>(resolve(task, binding));
        ASSERT_NE(link, nullptr);
        EXPECT_TRUE(link->linkedObjectUUID().isEmpty());
        link->setVal(uuid);
        auto* receiver = qobject_cast<BlueprintTestCalculator*>(
            task.getObjectByUuid(concrete->propRelObjLink()->getVal()));
        ASSERT_NE(receiver, nullptr);
        EXPECT_NE(receiver->uuid(), binding.owner);
        EXPECT_EQ(receiver->link.linkedObjectUUID(), uuid);
    };
    ASSERT_EQ(firstInputs.size(), 1);
    ASSERT_EQ(secondInputs.size(), 1);
    GtObject firstCompressor;
    GtObject secondCompressor;
    check(*firstTask, firstInputs.front(), firstCompressor.uuid());
    check(*secondTask, secondInputs.front(), secondCompressor.uuid());
    EXPECT_EQ(qobject_cast<GtObjectLinkProperty*>(resolve(*firstTask, firstInputs.front()))
                  ->linkedObjectUUID(), firstCompressor.uuid());
}

#include "test_gt_workflowblueprint.moc"
