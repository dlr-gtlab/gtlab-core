/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *  Author: Matthias Schuff (SG-VTM)
 */

#include "gtest/gtest.h"

#include <functional>
#include <memory>
#include <utility>

#include "gt_objectgroup.h"


#include "gt_pasteprocesselement.h"
#include "test_gt_processtestclasses.h"
#include "gt_task.h"

#include "gt_cleanuppropertyconnections.h"
#include "gt_deepcopytask.h"
#include "gt_taskanalysis.h"
#include "gt_processdata.h"
#include "gt_propertyconnection.h"
#include "gt_finally.h"
#include "gt_objectfactory.h"
#include "gt_objectmemento.h"

#include "gt_logdestfunctor.h"
#include "gt_logging.h"

namespace
{
class TaskWithRestoreCallback : public TestTaskWithProperty
{
public:
    using Callback = std::function<void(GtTask&, bool)>;

    explicit TaskWithRestoreCallback(const Callback& callback) :
        m_callback(callback)
    { }

protected:
    void onObjectDataMerged() override
    {
        TestTaskWithProperty::onObjectDataMerged();
        m_callback(*this, propertyConnectionInitializationDeferred());
    }

private:
    Callback m_callback;
};

class TaskRestoreCallbackFactory : public GtAbstractObjectFactory
{
public:
    TaskWithRestoreCallback::Callback callback;

    GtObject* newObject(const QString& className, GtObject* parent) override
    {
        if (className == GT_CLASSNAME(TestTaskWithProperty))
        {
            auto task = std::make_unique<TaskWithRestoreCallback>(callback);
            if (!parent)
            {
                // Restore st1 into a default child and create st2 from scratch.
                auto child =
                    std::make_unique<TaskWithRestoreCallback>(callback);
                child->setObjectName("st1");
                child->setDefault(true);
                task->appendChild(std::move(child));
            }
            return task.release();
        }
        return gtObjectFactory->newObject(className, parent);
    }
};
} // namespace


namespace
{

GtPropertyConnection*
makePropertyConnection(GtProcessComponent& sourceComponent,
                       const QString& sourceProperty,
                       GtProcessComponent& targetComponent,
                       const QString& targetProperty)
{

    if (!sourceComponent.findProperty(sourceProperty) ||
        !targetComponent.findProperty(targetProperty))
    {
        QStringList msg;
        if (!sourceComponent.findProperty(sourceProperty))
        {
            msg << "Source property not found!";
        }
        if (!targetComponent.findProperty(targetProperty))
        {
            msg << "Target property not found!";
        }

        gtError() << msg.join("\n") << QStringLiteral("\n") + "sourceComponent:"
                  << &sourceComponent
                  << QStringLiteral("\n") + "sourceProperty:" << sourceProperty
                  << QStringLiteral("\n") + "targetComponent:"
                  << &targetComponent
                  << QStringLiteral("\n") + "targetProperty:" << targetProperty;
        return nullptr;
    }

    auto rootTaskSrc = gt::process::findRootTask(sourceComponent);
    auto rootTaskTgt = gt::process::findRootTask(targetComponent);

    if (!rootTaskSrc || !rootTaskTgt)
    {
        gtError() << "Highest parent not found";
        return nullptr;
    }

    if (rootTaskSrc != rootTaskTgt)
    {
        gtError()
            << "Selected process components not within the same root task!";
        return nullptr;
    }

    auto targetPropertyObj = targetComponent.findProperty(targetProperty);

    if (targetPropertyObj->isConnected())
    {
        gtError() << "Target property already connected:" << targetProperty
                  << ", target process component:" << &targetComponent;
        return nullptr;
    }

    GtPropertyConnection* c = new GtPropertyConnection;
    c->setSourceUuid(sourceComponent.uuid());
    c->setSourceProp(sourceComponent.findProperty(sourceProperty)->ident());
    c->setTargetUuid(targetComponent.uuid());
    c->setTargetProp(targetPropertyObj->ident());
    rootTaskSrc->appendChild(c);
    c->makeConnection();

    if (!c->isConnected())
    {
        gtError() << "Property connection created, but connection failed";
        delete c;
        return nullptr;
    }

    return c;
}

} // namespace


class TestGtTaskPropertyConnections : public ::testing::Test
{
protected:
    virtual void SetUp()
    {
        if (!gtObjectFactory->knownClass(GT_CLASSNAME(GtPropertyConnection)))
            gtObjectFactory->registerClass(
                GtPropertyConnection::staticMetaObject,
                QStringLiteral("UnitTest"));

        if (!gtObjectFactory->knownClass(GT_CLASSNAME(TestGtCalculator)))
            gtObjectFactory->registerClass(TestGtCalculator::staticMetaObject,
                                           QStringLiteral("UnitTest"));

        if (!gtObjectFactory->knownClass(GT_CLASSNAME(TestTaskWithProperty)))
            gtObjectFactory->registerClass(
                TestTaskWithProperty::staticMetaObject,
                QStringLiteral("UnitTest"));

        roottask = new TestTaskWithProperty;
        roottask->setObjectName("rt");

        subtask1 = new TestTaskWithProperty;
        subtask1->setObjectName("st1");

        subtask2 = new TestTaskWithProperty;
        subtask2->setObjectName("st2");


        calc1 = new TestGtCalculator;
        calc1->setObjectName("calc1");

        calc2 = new TestGtCalculator;
        calc2->setObjectName("calc2");

        calc3 = new TestGtCalculator;
        calc3->setObjectName("calc3");

        subtask1->appendChild(calc1);
        subtask1->appendChild(calc2);

        subtask2->appendChild(calc3);

        roottask->appendChild(subtask1);
        roottask->appendChild(subtask2);

        taskgroup = new GtTaskGroup;
        taskgroup->appendChild(roottask);

        con1 = makePropertyConnection(*roottask, "doubleProp1", *subtask1,
                                      "doubleProp1");
        con2 = makePropertyConnection(*roottask, "doubleProp1", *subtask2,
                                      "doubleProp1");

        con3 = makePropertyConnection(*subtask1, "doubleProp1", *calc1,
                                      "doubleProp1");
        con4 = makePropertyConnection(*calc1, "doubleProp2", *calc2,
                                      "doubleProp1");

        con5 = makePropertyConnection(*calc2, "doubleProp2", *calc3,
                                      "doubleProp1");
        con6 = makePropertyConnection(*subtask1, "doubleProp1", *subtask2,
                                      "doubleProp2");

        con7 = makePropertyConnection(*subtask2, "doubleProp1", *calc3,
                                      "doubleProp2");

        con_obsolete = new GtPropertyConnection;
        con_obsolete->setSourceUuid("no-real-calc");
        con_obsolete->setSourceProp("fakeprop");
        con_obsolete->setTargetUuid("other-not-real-calc");
        con_obsolete->setTargetProp("fakeprop");

        con_stale1 = new GtPropertyConnection;
        con_stale1->setSourceUuid(calc1->uuid());
        con_stale1->setSourceProp("doubleProp1");
        con_stale1->setTargetUuid("other-not-real-calc");
        con_stale1->setTargetProp("fakeprop");

        con_stale2 = new GtPropertyConnection;
        con_stale2->setSourceUuid("no-real-calc");
        con_stale2->setSourceProp("fakeprop");
        con_stale2->setTargetUuid(calc1->uuid());
        con_stale2->setTargetProp("doubleProp1");

        roottask->appendChild(con_obsolete);
        roottask->appendChild(con_stale1);
        roottask->appendChild(con_stale2);

        con1->setObjectName("con1");
        con2->setObjectName("con2");
        con3->setObjectName("con3");
        con4->setObjectName("con4");
        con5->setObjectName("con5");
        con6->setObjectName("con6");
        con7->setObjectName("con7");
        con_stale1->setObjectName("con_stale1");
        con_stale2->setObjectName("con_stale2");
        con_obsolete->setObjectName("con_obsolete");

        cons.append(con1);
        cons.append(con2);
        cons.append(con3);
        cons.append(con4);
        cons.append(con5);
        cons.append(con6);
        cons.append(con7);
        cons.append(con_obsolete);
        cons.append(con_stale1);
        cons.append(con_stale2);

        tasks.append(roottask);
        tasks.append(subtask1);
        tasks.append(subtask2);

        calcs.append(calc1);
        calcs.append(calc2);
        calcs.append(calc3);

        //setFactories();
    }

    virtual void TearDown()
    {
        gtDebug() << "---- END OF TEST ----";
        delete taskgroup;
    }

    // void setFactories()
    // {
    //     taskgroup->setFactory(gtObjectFactory);

    //     for(auto* x: cons)
    //     {
    //         x->setFactory(gtObjectFactory);
    //     }

    //     for(auto* x: tasks)
    //     {
    //         x->setFactory(gtTaskFactory);
    //     }

    //     for(auto* x: calcs)
    //     {
    //         x->setFactory(gtObjectFactory);
    //     }
    // }


    GtTaskGroup* taskgroup;


    QList<GtPropertyConnection*> cons;
    QList<TestTaskWithProperty*> tasks;
    QList<TestGtCalculator*> calcs;

    TestTaskWithProperty* roottask;
    TestTaskWithProperty* subtask1;
    TestGtCalculator* calc1;
    TestGtCalculator* calc2;
    TestTaskWithProperty* subtask2;
    TestGtCalculator* calc3;

    GtPropertyConnection* con1;
    GtPropertyConnection* con2;
    GtPropertyConnection* con3;
    GtPropertyConnection* con4;
    GtPropertyConnection* con5;
    GtPropertyConnection* con6;
    GtPropertyConnection* con7;

    GtPropertyConnection* con_obsolete;
    GtPropertyConnection* con_stale1;
    GtPropertyConnection* con_stale2;
};

TEST_F(TestGtTaskPropertyConnections, highestParent)
{
    using gt::process::findRootTask;

    ASSERT_EQ(findRootTask(*roottask), roottask);
    ASSERT_EQ(findRootTask(*subtask1), roottask);
    ASSERT_EQ(findRootTask(*calc1), roottask);
    ASSERT_EQ(findRootTask(std::as_const(*roottask)), roottask);
    ASSERT_EQ(findRootTask(std::as_const(*subtask1)), roottask);
    ASSERT_EQ(findRootTask(std::as_const(*calc1)), roottask);

    GtTask standaloneTask;
    ASSERT_EQ(findRootTask(standaloneTask), &standaloneTask);
    ASSERT_EQ(findRootTask(std::as_const(standaloneTask)), &standaloneTask);

    TestGtCalculator standaloneCalc;
    ASSERT_EQ(findRootTask(standaloneCalc), nullptr);
    ASSERT_EQ(findRootTask(std::as_const(standaloneCalc)), nullptr);
}


TEST_F(TestGtTaskPropertyConnections, analyzeConnectionsRoot)
{
    auto retvalOpt = gt::process::analyzePropertyConnections(*roottask);

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 7);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 2);
    ASSERT_EQ(retval.obsolete.size(), 1);

    ASSERT_TRUE(retval.internal.contains(con1));
    ASSERT_TRUE(retval.internal.contains(con2));
    ASSERT_TRUE(retval.internal.contains(con3));
    ASSERT_TRUE(retval.internal.contains(con4));
    ASSERT_TRUE(retval.internal.contains(con5));
    ASSERT_TRUE(retval.internal.contains(con6));
    ASSERT_TRUE(retval.internal.contains(con7));

    ASSERT_TRUE(retval.stale.contains(con_stale1));
    ASSERT_TRUE(retval.stale.contains(con_stale2));

    ASSERT_TRUE(retval.obsolete.contains(con_obsolete));
}

TEST_F(TestGtTaskPropertyConnections, analyzeConnectionsSubtask1)
{
    auto retvalOpt = gt::process::analyzePropertyConnections(*subtask1);

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 2);
    ASSERT_EQ(retval.external.size(), 3);
    ASSERT_EQ(retval.foreign.size(), 2);
    ASSERT_EQ(retval.stale.size(), 2);
    ASSERT_EQ(retval.obsolete.size(), 1);

    ASSERT_TRUE(retval.internal.contains(con3));
    ASSERT_TRUE(retval.internal.contains(con4));

    ASSERT_TRUE(retval.external.contains(con1));
    ASSERT_TRUE(retval.external.contains(con5));
    ASSERT_TRUE(retval.external.contains(con6));

    ASSERT_TRUE(retval.foreign.contains(con2));
    ASSERT_TRUE(retval.foreign.contains(con7));

    ASSERT_TRUE(retval.stale.contains(con_stale1));
    ASSERT_TRUE(retval.stale.contains(con_stale2));

    ASSERT_TRUE(retval.obsolete.contains(con_obsolete));
}


TEST_F(TestGtTaskPropertyConnections, analyzeConnectionsSubtask2)
{
    auto retvalOpt = gt::process::analyzePropertyConnections(*subtask2);

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 1);
    ASSERT_EQ(retval.external.size(), 3);
    ASSERT_EQ(retval.foreign.size(), 5);
    ASSERT_EQ(retval.stale.size(), 0);
    ASSERT_EQ(retval.obsolete.size(), 1);

    ASSERT_TRUE(retval.internal.contains(con7));

    ASSERT_TRUE(retval.external.contains(con2));
    ASSERT_TRUE(retval.external.contains(con5));
    ASSERT_TRUE(retval.external.contains(con6));

    ASSERT_TRUE(retval.foreign.contains(con1));
    ASSERT_TRUE(retval.foreign.contains(con3));
    ASSERT_TRUE(retval.foreign.contains(con4));
    ASSERT_TRUE(retval.foreign.contains(con_stale1));
    ASSERT_TRUE(retval.foreign.contains(con_stale2));

    ASSERT_TRUE(retval.obsolete.contains(con_obsolete));
}

TEST_F(TestGtTaskPropertyConnections, deepCopyRoottask)
{
    QStringList warnings;
    auto roottask_copied = gt::process::deepCopyTask(*roottask, &warnings);

    ASSERT_NE(roottask_copied.get(), nullptr);

    // get the copied sub components
    auto subtask1_copied = roottask_copied->findDirectChild<GtTask*>("st1");
    auto subtask2_copied = roottask_copied->findDirectChild<GtTask*>("st2");

    ASSERT_NE(subtask1_copied, nullptr);
    ASSERT_NE(subtask2_copied, nullptr);

    auto calc1_copied =
        subtask1_copied->findDirectChild<GtCalculator*>("calc1");
    auto calc2_copied =
        subtask1_copied->findDirectChild<GtCalculator*>("calc2");
    auto calc3_copied =
        subtask2_copied->findDirectChild<GtCalculator*>("calc3");

    ASSERT_NE(calc1_copied, nullptr);
    ASSERT_NE(calc2_copied, nullptr);
    ASSERT_NE(calc3_copied, nullptr);

    // test UUID has changed
    ASSERT_NE(roottask->uuid(), roottask_copied->uuid());
    ASSERT_NE(subtask1->uuid(), subtask1_copied->uuid());
    ASSERT_NE(subtask2->uuid(), subtask2_copied->uuid());
    ASSERT_NE(calc1->uuid(), calc1_copied->uuid());
    ASSERT_NE(calc2->uuid(), calc2_copied->uuid());
    ASSERT_NE(calc3->uuid(), calc3_copied->uuid());

    // anaylze the property connections
    auto retvalOpt =
        gt::process::analyzePropertyConnections(*roottask_copied.get());

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 7);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 2);
    ASSERT_EQ(retval.obsolete.size(), 1);

    // get the copied connections
    auto con1_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con1");
    auto con2_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con2");
    auto con3_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con3");
    auto con4_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con4");
    auto con5_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con5");
    auto con6_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con6");
    auto con7_copied =
        roottask_copied->findChild<GtPropertyConnection*>("con7");

    ASSERT_NE(con1_copied, nullptr);
    ASSERT_NE(con2_copied, nullptr);
    ASSERT_NE(con3_copied, nullptr);
    ASSERT_NE(con4_copied, nullptr);
    ASSERT_NE(con5_copied, nullptr);
    ASSERT_NE(con6_copied, nullptr);
    ASSERT_NE(con7_copied, nullptr);

    // check if connections have been transferred to new UUIDs
    ASSERT_EQ(con1_copied->sourceUuid(), roottask_copied->uuid());
    ASSERT_EQ(con1_copied->targetUuid(), subtask1_copied->uuid());

    ASSERT_EQ(con2_copied->sourceUuid(), roottask_copied->uuid());
    ASSERT_EQ(con2_copied->targetUuid(), subtask2_copied->uuid());

    ASSERT_EQ(con3_copied->sourceUuid(), subtask1_copied->uuid());
    ASSERT_EQ(con3_copied->targetUuid(), calc1_copied->uuid());

    ASSERT_EQ(con4_copied->sourceUuid(), calc1_copied->uuid());
    ASSERT_EQ(con4_copied->targetUuid(), calc2_copied->uuid());

    ASSERT_EQ(con5_copied->sourceUuid(), calc2_copied->uuid());
    ASSERT_EQ(con5_copied->targetUuid(), calc3_copied->uuid());

    ASSERT_EQ(con6_copied->sourceUuid(), subtask1_copied->uuid());
    ASSERT_EQ(con6_copied->targetUuid(), subtask2_copied->uuid());

    ASSERT_EQ(con7_copied->sourceUuid(), subtask2_copied->uuid());
    ASSERT_EQ(con7_copied->targetUuid(), calc3_copied->uuid());

    const auto* obsoleteCopy = retval.obsolete.front();
    EXPECT_EQ(obsoleteCopy->objectName(), con_obsolete->objectName());
    EXPECT_EQ(obsoleteCopy->sourceUuid(), con_obsolete->sourceUuid());
    EXPECT_EQ(obsoleteCopy->targetUuid(), con_obsolete->targetUuid());
    EXPECT_FALSE(obsoleteCopy->isConnected());

    ASSERT_EQ(warnings.size(), 4);
    EXPECT_EQ(warnings.front(), "Could not transfer all property connections.");
    EXPECT_TRUE(warnings.contains(
        "Failed to update connection: con_obsolete\n"
        "      |-> no-real-calc(fakeprop) -> other-not-real-calc(fakeprop)\n"
        "      |-> Source UUID not in original task to copy\n"
        "      |-> Target UUID not in original task to copy"));

    ASSERT_TRUE(gt::process::cleanupPropertyConnections(*roottask_copied));
    EXPECT_EQ(roottask_copied->findChildren<GtPropertyConnection*>().size(), 7);
    EXPECT_EQ(roottask->findChildren<GtPropertyConnection*>().size(), 10);
}


TEST_F(TestGtTaskPropertyConnections, deepCopyDeferralIsLocalToRestoredObjects)
{
    ASSERT_TRUE(gt::process::cleanupPropertyConnections(*roottask));
    const auto normalMemento = roottask->toMemento();
    ASSERT_TRUE(subtask1->appendChild(con4));

    TaskRestoreCallbackFactory factory;
    ASSERT_TRUE(factory.registerClass(TestTaskWithProperty::staticMetaObject,
                                      QStringLiteral("UnitTest")));
    bool nestedTaskRestored = false;
    factory.callback = [&](GtTask& task, bool deferred) {
        EXPECT_TRUE(deferred);
        if (task.objectName() != subtask1->objectName())
        {
            return;
        }

        nestedTaskRestored = true;
        task.setUserHidden(true);
        auto* pending = task.findDirectChild<GtPropertyConnection*>("con4");
        ASSERT_NE(pending, nullptr);
        EXPECT_FALSE(pending->isConnected());

        auto normalTask = normalMemento.toObject(*gtObjectFactory);
        ASSERT_NE(normalTask, nullptr);
        auto* connected =
            normalTask->findDirectChild<GtPropertyConnection*>("con4");
        ASSERT_NE(connected, nullptr);
        EXPECT_TRUE(connected->isConnected());
    };
    QStringList errors;
    auto& logger = gt::log::Logger::instance();
    auto captureErrors = gt::log::makeFunctorDestination(
        [&errors](const std::string& message, gt::log::Level level,
                  const gt::log::Details&) {
            if (level >= gt::log::ErrorLevel)
            {
                errors.append(QString::fromStdString(message));
            }
        });
    ASSERT_TRUE(
        logger.addDestination("task-copy-errors", std::move(captureErrors)));
    const auto previousLogLevel = logger.loggingLevel();
    const auto restoreLogging = gt::finally([&] {
        logger.removeDestination("task-copy-errors");
        logger.setLoggingLevel(previousLogLevel);
    });
    logger.setLoggingLevel(gt::log::ErrorLevel);

    roottask->setFactory(&factory);
    auto copy = gt::process::deepCopyTask(*roottask);
    roottask->setFactory(gtObjectFactory);

    ASSERT_NE(copy, nullptr);
    EXPECT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
    EXPECT_TRUE(nestedTaskRestored);
    auto* nestedCopy = copy->findDirectChild<GtTask*>(subtask1->objectName());
    ASSERT_NE(nestedCopy, nullptr);
    EXPECT_TRUE(nestedCopy->isUserHidden());
    EXPECT_FALSE(
        nestedCopy->objectFlags().testFlag(GtObject::DeferPropertyConnections));
    auto* connection = copy->findChild<GtPropertyConnection*>("con4");
    ASSERT_NE(connection, nullptr);
    EXPECT_TRUE(connection->isConnected());
}

TEST_F(TestGtTaskPropertyConnections, deepCopySubtask1)
{
    auto subtask1_copied = gt::process::deepCopyTask(*subtask1);

    // get the copied sub components
    ASSERT_NE(subtask1_copied, nullptr);

    auto calc1_copied =
        subtask1_copied->findDirectChild<GtCalculator*>("calc1");
    auto calc2_copied =
        subtask1_copied->findDirectChild<GtCalculator*>("calc2");

    ASSERT_NE(calc1_copied, nullptr);
    ASSERT_NE(calc2_copied, nullptr);

    // test UUID has changed
    ASSERT_NE(subtask1->uuid(), subtask1_copied->uuid());
    ASSERT_NE(calc1->uuid(), calc1_copied->uuid());
    ASSERT_NE(calc2->uuid(), calc2_copied->uuid());

    // anaylze the property connections
    auto retvalOpt =
        gt::process::analyzePropertyConnections(*subtask1_copied.get());

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 2);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 2);
    ASSERT_EQ(retval.obsolete.size(), 0);

    // get the copied connections
    auto con3_copied =
        subtask1_copied->findChild<GtPropertyConnection*>("con3");
    auto con4_copied =
        subtask1_copied->findChild<GtPropertyConnection*>("con4");

    ASSERT_NE(con3_copied, nullptr);
    ASSERT_NE(con4_copied, nullptr);
    EXPECT_TRUE(con3_copied->isConnected());
    EXPECT_TRUE(con4_copied->isConnected());

    // check if connections have been transferred to new UUIDs
    ASSERT_EQ(con3_copied->sourceUuid(), subtask1_copied->uuid());
    ASSERT_EQ(con3_copied->targetUuid(), calc1_copied->uuid());

    ASSERT_EQ(con4_copied->sourceUuid(), calc1_copied->uuid());
    ASSERT_EQ(con4_copied->targetUuid(), calc2_copied->uuid());
}


TEST_F(TestGtTaskPropertyConnections, copyFiltersConnectionsStoredOnSubtask)
{
    ASSERT_TRUE(subtask1->appendChild(con4));
    ASSERT_TRUE(subtask1->appendChild(con_stale1));
    ASSERT_TRUE(subtask1->appendChild(con_obsolete));

    auto copy = gt::process::deepCopyTask(*subtask1);
    ASSERT_TRUE(copy);
    EXPECT_EQ(copy->findChildren<GtPropertyConnection*>("con4").size(), 1);
    EXPECT_EQ(copy->findChildren<GtPropertyConnection*>("con_stale1").size(),
              1);
    EXPECT_EQ(copy->findChildren<GtPropertyConnection*>().size(), 4);
    EXPECT_EQ(copy->findChild<GtPropertyConnection*>("con_obsolete"), nullptr);
    EXPECT_EQ(con_obsolete->parent(), subtask1);
}

TEST_F(TestGtTaskPropertyConnections, deepCopySubtask2)
{
    QStringList warnings;
    auto subtask2_copied = gt::process::deepCopyTask(*subtask2, &warnings);
    EXPECT_TRUE(warnings.isEmpty());

    // get the copied sub components
    ASSERT_NE(subtask2_copied, nullptr);

    auto calc3_copied =
        subtask2_copied->findDirectChild<GtCalculator*>("calc3");

    ASSERT_NE(calc3_copied, nullptr);

    // test UUID has changed
    ASSERT_NE(subtask2->uuid(), subtask2_copied->uuid());
    ASSERT_NE(calc3->uuid(), calc3_copied->uuid());

    // anaylze the property connections
    auto retvalOpt =
        gt::process::analyzePropertyConnections(*subtask2_copied.get());

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 1);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 0);
    ASSERT_EQ(retval.obsolete.size(), 0);

    // get the copied connections
    auto con7_copied =
        subtask2_copied->findChild<GtPropertyConnection*>("con7");

    ASSERT_NE(con7_copied, nullptr);

    // check if connections have been transferred to new UUIDs
    ASSERT_EQ(con7_copied->sourceUuid(), subtask2_copied->uuid());
    ASSERT_EQ(con7_copied->targetUuid(), calc3_copied->uuid());
}


TEST_F(TestGtTaskPropertyConnections, cleanRoottask)
{
    gt::process::cleanupPropertyConnections(*roottask);

    auto retvalOpt = gt::process::analyzePropertyConnections(*roottask);

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 7);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 0);
    ASSERT_EQ(retval.obsolete.size(), 0);
}

TEST_F(TestGtTaskPropertyConnections, cleanSubtask1ShouldHaveNoEffect)
{
    ASSERT_FALSE(gt::process::cleanupPropertyConnections(*subtask1));

    auto retvalOpt = gt::process::analyzePropertyConnections(*roottask);

    ASSERT_TRUE(retvalOpt.has_value());
    auto retval = retvalOpt.value();

    ASSERT_EQ(retval.internal.size(), 7);
    ASSERT_EQ(retval.external.size(), 0);
    ASSERT_EQ(retval.foreign.size(), 0);
    ASSERT_EQ(retval.stale.size(), 2);
    ASSERT_EQ(retval.obsolete.size(), 1);

    auto retvalOpt2 = gt::process::analyzePropertyConnections(*subtask1);

    ASSERT_TRUE(retvalOpt2.has_value());
    auto retval2 = retvalOpt2.value();

    ASSERT_EQ(retval2.internal.size(), 2);
    ASSERT_EQ(retval2.external.size(), 3);
    ASSERT_EQ(retval2.foreign.size(), 2);
    ASSERT_EQ(retval2.stale.size(), 2);
    ASSERT_EQ(retval2.obsolete.size(), 1);
}

TEST_F(TestGtTaskPropertyConnections, deepCopySubtask1AndPaste)
{
    auto subtask1_copied = gt::process::deepCopyTask(*subtask1);

    // get the copied sub components
    ASSERT_TRUE(subtask1_copied);

    auto propCons =
        subtask1_copied->findDirectChildren<GtPropertyConnection*>();

    ASSERT_EQ(propCons.size(), 4);

    GtTaskGroup targetGroup;
    auto* newtask = new GtTask;
    targetGroup.appendChild(newtask);

    ASSERT_TRUE(gt::process::pasteProcessComponent(*newtask,
                                                   std::move(subtask1_copied)));

    // check if subtask connections have been transferred into the new roottask
    auto newtaskChildren = newtask->findDirectChildren();

    for (auto p : qAsConst(propCons))
    {
        ASSERT_TRUE(newtaskChildren.contains(p));
    }
}


TEST_F(TestGtTaskPropertyConnections, pasteKeepsConnectionsIfRootRejectsThem)
{
    class TaskRejectingConnections : public GtTask
    {
    protected:
        bool childAccepted(GtObject* child) override
        {
            return !qobject_cast<GtPropertyConnection*>(child);
        }
    } target;

    auto copy = gt::process::deepCopyTask(*subtask1);
    ASSERT_TRUE(copy);
    auto* pastedTask = copy.get();
    const auto connections =
        pastedTask->findDirectChildren<GtPropertyConnection*>();
    ASSERT_EQ(connections.size(), 4);

    ASSERT_TRUE(gt::process::pasteProcessComponent(target, std::move(copy)));
    EXPECT_EQ(pastedTask->parent(), &target);
    EXPECT_EQ(pastedTask->findDirectChildren<GtPropertyConnection*>(),
              connections);
}

class TestGtTaskRelativeObjectLinkProperty : public ::testing::Test
{
protected:
    virtual void SetUp()
    {
        if (!gtObjectFactory->knownClass(GT_CLASSNAME(TestGtCalculator)))
            gtObjectFactory->registerClass(TestGtCalculator::staticMetaObject,
                                           QStringLiteral("UnitTest"));

        if (!gtObjectFactory->knownClass(
                GT_CLASSNAME(TestTaskWithRelativeObjectLinkProperty)))
            gtObjectFactory->registerClass(
                TestTaskWithRelativeObjectLinkProperty::staticMetaObject,
                QStringLiteral("UnitTest"));

        roottask = new TestTaskWithRelativeObjectLinkProperty;
        roottask->setObjectName("rt");

        calc1 = new TestGtCalculator;
        calc1->setObjectName("c1");

        roottask->appendChild(calc1);
        roottask->propRelObjLink()->setVal(calc1->uuid());
    }

    virtual void TearDown()
    {
        delete roottask;
    }

    TestTaskWithRelativeObjectLinkProperty* roottask;
    TestGtCalculator* calc1;
};


TEST_F(TestGtTaskRelativeObjectLinkProperty,
       copyTaskWithRelativeObjectLinkProperty)
{
    auto copy = gt::process::deepCopyTask(*roottask);

    ASSERT_TRUE(copy);

    auto copyCasted =
        qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(copy.get());

    auto copiedRelObjLinkProp = copyCasted->propRelObjLink();
    auto copiedCalc = copyCasted->findDirectChild<TestGtCalculator*>("c1");

    ASSERT_EQ(copiedRelObjLinkProp->getVal(), copiedCalc->uuid());
}


TEST_F(TestGtTaskPropertyConnections,
       transferRemapsAvailableConnectionEndpoints)
{
    QStringList warnings;
    auto copy = gt::process::deepCopyTask(*subtask1, &warnings);
    ASSERT_TRUE(copy);
    const auto* copiedCalc = copy->findDirectChild<GtCalculator*>("calc1");
    ASSERT_NE(copiedCalc, nullptr);
    ASSERT_NE(copiedCalc->uuid(), calc1->uuid());

    const auto* missingTarget =
        copy->findDirectChild<GtPropertyConnection*>("con_stale1");
    const auto* missingSource =
        copy->findDirectChild<GtPropertyConnection*>("con_stale2");
    ASSERT_NE(missingTarget, nullptr);
    ASSERT_NE(missingSource, nullptr);

    EXPECT_EQ(missingTarget->sourceUuid(), copiedCalc->uuid());
    EXPECT_EQ(missingTarget->targetUuid(), "other-not-real-calc");
    EXPECT_EQ(missingSource->sourceUuid(), "no-real-calc");
    EXPECT_EQ(missingSource->targetUuid(), copiedCalc->uuid());
    EXPECT_FALSE(missingSource->isConnected());
    EXPECT_FALSE(missingTarget->isConnected());
    EXPECT_EQ(con_stale1->sourceUuid(), calc1->uuid());
    EXPECT_EQ(con_stale2->targetUuid(), calc1->uuid());

    ASSERT_EQ(warnings.size(), 3);
    EXPECT_EQ(warnings.front(), "Could not transfer all property connections.");
    EXPECT_TRUE(warnings.contains(
        QStringLiteral(
            "Failed to update connection: con_stale1\n"
            "      |-> %1(doubleProp1) -> other-not-real-calc(fakeprop)\n"
            "      |-> Target UUID not in original task to copy")
            .arg(calc1->uuid())));
    EXPECT_TRUE(warnings.contains(
        QStringLiteral("Failed to update connection: con_stale2\n"
                       "      |-> no-real-calc(fakeprop) -> %1(doubleProp1)\n"
                       "      |-> Source UUID not in original task to copy")
            .arg(calc1->uuid())));
}

TEST_F(TestGtTaskPropertyConnections, warnsWhenRemappedConnectionCannotConnect)
{
    auto* invalid = new GtPropertyConnection;
    invalid->setObjectName("invalidProperty");
    invalid->setSourceUuid(subtask2->uuid());
    invalid->setSourceProp("missingProp");
    invalid->setTargetUuid(calc3->uuid());
    invalid->setTargetProp("doubleProp3");
    ASSERT_TRUE(roottask->appendChild(invalid));

    QStringList warnings;
    auto copy = gt::process::deepCopyTask(*subtask2, &warnings);
    ASSERT_TRUE(copy);
    const auto* copiedCalc = copy->findDirectChild<GtCalculator*>("calc3");
    const auto* connection =
        copy->findDirectChild<GtPropertyConnection*>("invalidProperty");
    ASSERT_NE(copiedCalc, nullptr);
    ASSERT_NE(connection, nullptr);
    EXPECT_EQ(connection->sourceUuid(), copy->uuid());
    EXPECT_EQ(connection->targetUuid(), copiedCalc->uuid());
    EXPECT_FALSE(connection->isConnected());

    ASSERT_EQ(warnings.size(), 2);
    EXPECT_EQ(warnings.front(), "Could not transfer all property connections.");
    EXPECT_EQ(
        warnings.back(),
        QStringLiteral(
            "Failed to establish transferred connection: invalidProperty\n"
            "      |-> %1(missingProp) -> %2(doubleProp3)")
            .arg(subtask2->uuid(), calc3->uuid()));
}

TEST_F(TestGtTaskPropertyConnections, copyDistinguishesCalculatorsWithSameName)
{
    calc1->setObjectName("calculator");
    calc2->setObjectName("calculator");
    calc1->prop2()->setVal(17.0);
    calc2->prop2()->setVal(29.0);
    const double originalTargetValue = calc2->prop1()->getVal();
    std::unique_ptr<GtTask> copy(gt::process::deepCopyTask(*subtask1));
    ASSERT_NE(copy, nullptr);

    auto* connection = copy->findChild<GtPropertyConnection*>("con4");
    ASSERT_NE(connection, nullptr);
    auto* source = qobject_cast<TestGtCalculator*>(
        copy->getObjectByUuid(connection->sourceUuid()));
    auto* target = qobject_cast<TestGtCalculator*>(
        copy->getObjectByUuid(connection->targetUuid()));
    ASSERT_NE(source, nullptr);
    ASSERT_NE(target, nullptr);
    EXPECT_NE(source, target);
    EXPECT_EQ(source->objectName(), "calculator");
    EXPECT_EQ(target->objectName(), "calculator");
    EXPECT_NE(source->uuid(), calc1->uuid());
    EXPECT_NE(target->uuid(), calc2->uuid());
    EXPECT_TRUE(connection->isConnected());

    EXPECT_DOUBLE_EQ(source->prop2()->getVal(), 17.0);
    EXPECT_DOUBLE_EQ(target->prop2()->getVal(), 29.0);
    source->prop2()->setVal(42.0);
    EXPECT_DOUBLE_EQ(target->prop1()->getVal(), 42.0);
    EXPECT_DOUBLE_EQ(calc2->prop1()->getVal(), originalTargetValue);
}

TEST_F(TestGtTaskRelativeObjectLinkProperty, copyRemapsNestedRelativeLink)
{
    auto* nestedTask = new TestTaskWithRelativeObjectLinkProperty;
    roottask->appendChild(nestedTask);
    nestedTask->appendChild(calc1);
    auto* target = new TestGtCalculator;
    target->setObjectName("target");
    nestedTask->appendChild(target);
    calc1->relLink()->setVal(target->uuid());

    std::unique_ptr<GtTask> copy(gt::process::deepCopyTask(*roottask));
    ASSERT_NE(copy, nullptr);
    auto* copiedSource = copy->findChild<TestGtCalculator*>("c1");
    auto* copiedTarget = copy->findChild<TestGtCalculator*>("target");
    ASSERT_NE(copiedSource, nullptr);
    ASSERT_NE(copiedTarget, nullptr);
    EXPECT_EQ(copiedSource->relLink()->getVal(), copiedTarget->uuid());
    EXPECT_NE(copiedTarget->uuid(), target->uuid());
    EXPECT_EQ(calc1->relLink()->getVal(), target->uuid());
}

namespace
{
class TestObjectWithRelativeLinks : public GtObject
{
    Q_OBJECT

public:
    Q_INVOKABLE TestObjectWithRelativeLinks()
    {
        registerProperty(firstLink);
        registerProperty(secondLink);
    }

    GtRelativeObjectLinkProperty firstLink{"first", "First", "", ""};
    GtRelativeObjectLinkProperty secondLink{"second", "Second", "", ""};
};
} // namespace

TEST_F(TestGtTaskRelativeObjectLinkProperty,
       missingUuidDoesNotSkipRemainingPropertiesOrDescendants)
{
    if (!gtObjectFactory->knownClass(GT_CLASSNAME(TestObjectWithRelativeLinks)))
    {
        ASSERT_TRUE(gtObjectFactory->registerClass(
            TestObjectWithRelativeLinks::staticMetaObject,
            QStringLiteral("UnitTest")));
    }

    const QString missingRootTarget = "{162a1653-f69a-4102-9dc8-298beeb1b370}";
    const QString missingNestedTarget =
        "{ce9aee18-1bbb-4939-90f2-4c64e3da9973}";
    QStringList warnings{"Existing warning"};

    roottask->propRelObjLink()->setVal(missingRootTarget);
    auto* parent = new TestObjectWithRelativeLinks;
    parent->setObjectName("parent");
    parent->firstLink.setVal(missingNestedTarget);
    parent->secondLink.setVal(calc1->uuid());
    ASSERT_TRUE(roottask->appendChild(parent));

    // Traversal must cross objects that are not process components.
    auto* intermediate = new GtObjectGroup;
    intermediate->setObjectName("group");
    ASSERT_TRUE(parent->appendChild(intermediate));
    auto* child = new TestObjectWithRelativeLinks;
    child->setObjectName("child");
    child->firstLink.setVal(calc1->uuid());
    ASSERT_TRUE(intermediate->appendChild(child));

    auto copy = gt::process::deepCopyTask(*roottask, &warnings);
    auto* copiedRoot =
        qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(copy.get());
    ASSERT_NE(copiedRoot, nullptr);
    auto* copiedCalc = copy->findDirectChild<TestGtCalculator*>("c1");
    auto* copiedParent =
        copy->findDirectChild<TestObjectWithRelativeLinks*>("parent");
    ASSERT_NE(copiedCalc, nullptr);
    ASSERT_NE(copiedParent, nullptr);
    auto* copiedGroup = copiedParent->findDirectChild<GtObjectGroup*>("group");
    ASSERT_NE(copiedGroup, nullptr);
    auto* copiedChild =
        copiedGroup->findDirectChild<TestObjectWithRelativeLinks*>("child");
    ASSERT_NE(copiedChild, nullptr);

    EXPECT_NE(copiedCalc->uuid(), calc1->uuid());
    EXPECT_EQ(copiedRoot->propRelObjLink()->getVal(), missingRootTarget);
    EXPECT_EQ(copiedParent->firstLink.getVal(), missingNestedTarget);
    EXPECT_EQ(copiedParent->secondLink.getVal(), copiedCalc->uuid());
    EXPECT_EQ(copiedChild->firstLink.getVal(), copiedCalc->uuid());
    EXPECT_TRUE(copiedChild->secondLink.getVal().isEmpty());
    EXPECT_EQ(parent->secondLink.getVal(), calc1->uuid());
    EXPECT_EQ(child->firstLink.getVal(), calc1->uuid());

    const auto warningTemplate = QStringLiteral(
        "%1: Transfer of relative object link '%2': UUID %3 not possible "
        "(outside of copied sub-structure), retained the originally linked "
        "UUID");
    const QStringList expectedWarnings{
        "Existing warning",
        "Could not transfer all relative object link properties.",
        warningTemplate.arg("rt", "relObjLink", missingRootTarget),
        warningTemplate.arg("parent", "first", missingNestedTarget)};
    EXPECT_EQ(warnings, expectedWarnings);
}

TEST_F(TestGtTaskRelativeObjectLinkProperty,
       copyRemapsRelativeLinksToNonProcessObject)
{
    // GtObjectGroup is serializable but is not a GtProcessComponent.
    auto* target = new GtObjectGroup;
    target->setObjectName("nonProcessTarget");
    roottask->appendChild(target);
    ASSERT_EQ(qobject_cast<GtProcessComponent*>(target), nullptr);
    roottask->propRelObjLink()->setVal(target->uuid());
    calc1->relLink()->setVal(target->uuid());

    std::unique_ptr<GtTask> copy(gt::process::deepCopyTask(*roottask));
    ASSERT_NE(copy, nullptr);
    auto* copiedTask =
        qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(copy.get());
    auto* copiedTarget = copy->findChild<GtObjectGroup*>("nonProcessTarget");
    auto* copiedCalculator = copy->findChild<TestGtCalculator*>("c1");
    ASSERT_NE(copiedTask, nullptr);
    ASSERT_NE(copiedTarget, nullptr);
    ASSERT_NE(copiedCalculator, nullptr);
    EXPECT_EQ(qobject_cast<GtProcessComponent*>(copiedTarget), nullptr);
    EXPECT_NE(copiedTarget->uuid(), target->uuid());
    EXPECT_EQ(copiedTask->propRelObjLink()->getVal(), copiedTarget->uuid());
    EXPECT_EQ(copiedCalculator->relLink()->getVal(), copiedTarget->uuid());
    EXPECT_EQ(copy->getObjectByUuid(copiedTask->propRelObjLink()->getVal()),
              copiedTarget);

    EXPECT_EQ(roottask->propRelObjLink()->getVal(), target->uuid());
    EXPECT_EQ(calc1->relLink()->getVal(), target->uuid());
}

TEST_F(TestGtTaskRelativeObjectLinkProperty,
       copyRemapsRelativeLinksToNestedNonProcessObject)
{
    auto* container = new GtObjectGroup;
    container->setObjectName("container");
    roottask->appendChild(container);
    auto* target = new GtObjectGroup;
    target->setObjectName("nestedTarget");
    container->appendChild(target);
    roottask->propRelObjLink()->setVal(target->uuid());
    calc1->relLink()->setVal(target->uuid());

    std::unique_ptr<GtTask> copy(gt::process::deepCopyTask(*roottask));
    ASSERT_NE(copy, nullptr);
    auto* copiedTask =
        qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(copy.get());
    auto* copiedContainer = copy->findDirectChild<GtObjectGroup*>("container");
    ASSERT_NE(copiedTask, nullptr);
    ASSERT_NE(copiedContainer, nullptr);
    auto* copiedTarget =
        copiedContainer->findDirectChild<GtObjectGroup*>("nestedTarget");
    auto* copiedCalculator = copy->findChild<TestGtCalculator*>("c1");
    ASSERT_NE(copiedTarget, nullptr);
    ASSERT_NE(copiedCalculator, nullptr);
    EXPECT_EQ(copy->findDirectChild<GtObjectGroup*>("nestedTarget"), nullptr);
    EXPECT_EQ(copiedTarget->parent(), copiedContainer);
    EXPECT_EQ(qobject_cast<GtProcessComponent*>(copiedTarget), nullptr);
    EXPECT_NE(copiedTarget->uuid(), target->uuid());
    EXPECT_EQ(copiedTask->propRelObjLink()->getVal(), copiedTarget->uuid());
    EXPECT_EQ(copiedCalculator->relLink()->getVal(), copiedTarget->uuid());
    EXPECT_EQ(copy->getObjectByUuid(copiedTask->propRelObjLink()->getVal()),
              copiedTarget);

    EXPECT_EQ(target->parent(), container);
    EXPECT_EQ(roottask->propRelObjLink()->getVal(), target->uuid());
    EXPECT_EQ(calc1->relLink()->getVal(), target->uuid());
}

TEST_F(TestGtTaskRelativeObjectLinkProperty,
       staleConnectionDoesNotSkipRelativeLinkTransfer)
{
    auto* staleConnection = new GtPropertyConnection;
    staleConnection->setObjectName("staleConnection");
    staleConnection->setSourceUuid(calc1->uuid());
    staleConnection->setSourceProp("doubleProp2");
    staleConnection->setTargetUuid("missing-target");
    staleConnection->setTargetProp("doubleProp1");
    roottask->appendChild(staleConnection);

    auto copy = gt::process::deepCopyTask(*roottask);
    ASSERT_NE(copy, nullptr);
    auto* copiedTask =
        qobject_cast<TestTaskWithRelativeObjectLinkProperty*>(copy.get());
    auto* copiedCalculator = copy->findChild<TestGtCalculator*>("c1");
    ASSERT_NE(copiedTask, nullptr);
    ASSERT_NE(copiedCalculator, nullptr);
    EXPECT_NE(copiedCalculator->uuid(), calc1->uuid());
    EXPECT_EQ(copiedTask->propRelObjLink()->getVal(), copiedCalculator->uuid());
    const auto* copiedConnection =
        copy->findDirectChild<GtPropertyConnection*>("staleConnection");
    ASSERT_NE(copiedConnection, nullptr);
    EXPECT_EQ(copiedConnection->sourceUuid(), copiedCalculator->uuid());
    EXPECT_EQ(copiedConnection->targetUuid(), "missing-target");
    EXPECT_FALSE(copiedConnection->isConnected());

    EXPECT_EQ(roottask->propRelObjLink()->getVal(), calc1->uuid());
    EXPECT_EQ(staleConnection->parent(), roottask);
    EXPECT_EQ(staleConnection->sourceUuid(), calc1->uuid());
    EXPECT_EQ(staleConnection->targetUuid(), "missing-target");
}

#include "test_gt_deepcopytask.moc"
