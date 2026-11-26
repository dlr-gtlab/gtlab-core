/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gtest/gtest.h"

#include "gt_processdockextensions.h"
#include "internal/gt_processdockextensions_p.h"
#include "gt_application.h"
#include "gt_intproperty.h"
#include "gt_objectmodel.h"
#include "gt_processcomponentmodel.h"
#include "gt_processfiltermodel.h"
#include "gt_processwizard.h"
#include "gt_propertymodel.h"
#include "gt_task.h"
#include "gt_taskgroup.h"
#include "gt_taskprovider.h"

#include <QAbstractButton>
#include <QAction>
#include <QCoreApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMetaObject>
#include <QScopeGuard>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTreeView>
#include <QVBoxLayout>

#include <utility>

namespace
{

class TestProcessDockPage : public GtProcessDockPage
{
public:
    explicit TestProcessDockPage(
        QString id = QStringLiteral("test-process-dock-page"),
        QString pageTitle = QStringLiteral("Test page")) :
        m_id(std::move(id)),
        m_title(std::move(pageTitle))
    { }

    QString pageId() const override
    {
        return m_id;
    }

    QString title() const override
    {
        return m_title;
    }

private:
    QString m_id;
    QString m_title;
};

GtObjectUIAction
makeInvokableAction(const QString& name,
                    GtObjectUIAction::InvokableActionMethod method)
{
    return GtObjectUIAction(name, std::move(method));
}

} // namespace

TEST(ProcessDockExtensions, presentsManagedTasksAsLeavesWithTheirOwnProperties)
{
    class CalculatorTask : public GtTask
    {
    public:
        CalculatorTask()
        {
            registerProperty(publicValue);
            registerProperty(internalValue);
        }

        GtIntProperty publicValue{QStringLiteral("value"), QStringLiteral("Value")};
        GtIntProperty internalValue{QStringLiteral("internal"), QStringLiteral("Internal")};
    };

    GtTaskGroup group;
    auto* instance = new GtTask;
    auto* ordinary = new GtTask;
    auto* nested = new CalculatorTask;
    instance->setObjectName(QStringLiteral("Instance"));
    ordinary->setObjectName(QStringLiteral("Ordinary"));
    ASSERT_TRUE(group.appendChild(instance));
    ASSERT_TRUE(group.appendChild(ordinary));
    ASSERT_TRUE(instance->appendChild(nested));
    ASSERT_TRUE(ordinary->appendChild(new GtTask));

    bool configured = false;
    bool editable = true;
    QObject module;
    gt::gui::registerProcessTaskPresentation(&module, {
        QStringLiteral("Blueprint Instance"),
        [instance](const GtTask& task) { return &task == instance; },
        [nested, &editable](GtTask&) -> QList<GtPropertySelection> {
            return {{nested, &nested->publicValue, QStringLiteral("Public input"),
                     QStringLiteral("Public help"), QStringLiteral("Inputs"),
                     [&editable] { return editable; }}};
        },
        [&configured](GtTask&) { configured = true; }
    });

    GtObjectModel source(&group);
    GtProcessComponentModel components;
    components.setSourceModel(&source);
    GtProcessFilterModel filtered;
    filtered.setSourceModel(&components);
    auto indexFor = [&](GtObject* task) {
        return filtered.mapFromSource(components.mapFromSource(source.indexFromObject(task)));
    };

    const auto managedRow = indexFor(instance);
    const auto ordinaryRow = indexFor(ordinary);
    ASSERT_TRUE(managedRow.isValid());
    ASSERT_TRUE(ordinaryRow.isValid());
    EXPECT_EQ(filtered.rowCount(managedRow), 0);
    EXPECT_EQ(filtered.rowCount(ordinaryRow), 1);
    EXPECT_FALSE(filtered.flags(managedRow).testFlag(Qt::ItemIsDropEnabled));
    EXPECT_TRUE(managedRow.data().toString().contains(QStringLiteral("Blueprint Instance")));
    EXPECT_EQ(gt::gui::detail::processAddTarget(instance, ordinary, &group), &group);

    const auto presentation = gt::gui::processTaskPresentation(instance);
    ASSERT_TRUE(presentation);
    EXPECT_FALSE(gt::gui::processTaskPresentation(ordinary));
    GtPropertyModel properties(&group);
    properties.setProperties(instance, presentation->properties(*instance));
    ASSERT_EQ(properties.rowCount(), 1);
    const auto category = properties.index(0, 0);
    ASSERT_EQ(properties.rowCount(category), 1);
    const auto label = properties.index(0, 0, category);
    const auto value = properties.index(0, 2, category);
    EXPECT_EQ(label.data().toString(), QStringLiteral("Public input"));
    EXPECT_EQ(label.data(Qt::ToolTipRole).toString(), QStringLiteral("Public help"));
    EXPECT_TRUE(properties.setData(value, 21));
    EXPECT_EQ(nested->publicValue.getVal(), 21);
    EXPECT_EQ(nested->internalValue.getVal(), 0);
    editable = false;
    EXPECT_FALSE(properties.flags(value).testFlag(Qt::ItemIsEditable));
    EXPECT_FALSE(properties.setData(value, 22));
    EXPECT_EQ(nested->publicValue.getVal(), 21);

    presentation->configure(*instance);
    EXPECT_TRUE(configured);
}

TEST(ProcessDockExtensions, taskChoicesUseTheRequestedGroupAndExpireWithTheirOwner)
{
    GtTaskGroup group;
    auto owner = std::make_unique<QObject>();
    GtTaskGroup* chosen = nullptr;
    gt::gui::registerProcessTaskChoices(owner.get(), QStringLiteral("From Blueprint"),
        [&chosen](GtTaskGroup& target) {
            return QList<gt::gui::ProcessTaskChoice>{{QStringLiteral("Compressor"),
                [&chosen, &target] { chosen = &target; }}};
        }, QStringLiteral("Blueprints"));

    auto available = gt::gui::processTaskChoices(&group);
    ASSERT_EQ(available.size(), 1);
    EXPECT_EQ(available.front().title, QStringLiteral("From Blueprint"));
    EXPECT_EQ(available.front().category, QStringLiteral("Blueprints"));
    ASSERT_EQ(available.front().choices.size(), 1);
    EXPECT_EQ(available.front().choices.front().name, QStringLiteral("Compressor"));
    available.front().choices.front().create();
    EXPECT_EQ(chosen, &group);

    owner.reset();
    chosen = nullptr;
    available.front().choices.front().create();
    EXPECT_EQ(chosen, nullptr);
    EXPECT_TRUE(gt::gui::processTaskChoices(&group).isEmpty());
}

TEST(ProcessDockExtensions, selectsBlueprintsAlongsideBuiltInTasks)
{
    QTemporaryDir settingsDirectory;
    ASSERT_TRUE(settingsDirectory.isValid());
    const auto settingsFormat = QSettings::defaultFormat();
    QStandardPaths::setTestModeEnabled(true);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
    const auto restoreSettings = qScopeGuard([settingsFormat] {
        QSettings::setDefaultFormat(settingsFormat);
        QStandardPaths::setTestModeEnabled(false);
    });

    GtApplication application(QCoreApplication::instance());
    application.init();
    application.loadModules();
    GtTaskProvider provider;
    GtProcessWizard wizard(nullptr, &provider);
    bool blueprintCreated = false;
    wizard.addTaskChoices({{QStringLiteral("From Blueprint"),
                            {{QStringLiteral("Compressor"), [&] { blueprintCreated = true; }}},
                            QStringLiteral("Blueprints")}});
    wizard.show();

    auto* tree = wizard.currentPage()->findChild<QTreeView*>();
    ASSERT_NE(tree, nullptr);
    const auto* model = tree->model();
    const auto find = [&](const QString& label) {
        return model->match(model->index(0, 0), Qt::DisplayRole, label, 1,
                            Qt::MatchExactly | Qt::MatchRecursive).value(0);
    };
    const auto task = find(QStringLiteral("Simple Task"));
    const auto category = find(QStringLiteral("Blueprints"));
    ASSERT_TRUE(task.isValid());
    ASSERT_TRUE(category.isValid());
    const auto blueprint = model->index(0, 0, category);
    ASSERT_EQ(blueprint.data().toString(), QStringLiteral("Compressor"));

    tree->setCurrentIndex(task);
    EXPECT_TRUE(wizard.button(QWizard::NextButton)->isEnabled());
    EXPECT_FALSE(wizard.selectedTaskChoice());

    tree->setCurrentIndex(blueprint);
    auto* next = wizard.button(QWizard::NextButton);
    ASSERT_TRUE(next->isVisible());
    ASSERT_TRUE(next->isEnabled());
    next->click();
    EXPECT_EQ(wizard.result(), QDialog::Accepted);
    EXPECT_FALSE(provider.componentInitialized());
    EXPECT_FALSE(blueprintCreated);
    const auto create = wizard.selectedTaskChoice();
    ASSERT_TRUE(create);
    create();
    EXPECT_TRUE(blueprintCreated);
}

TEST(ProcessDockExtensions, createsAndActivatesRegisteredPage)
{
    QObject owner;
    gt::gui::registerProcessDockPage(&owner,
                                     [] { return new TestProcessDockPage; });

    QMainWindow window;
    auto* dock = new QDockWidget(&window);
    auto* otherDock = new QDockWidget(QStringLiteral("Other dock"), &window);
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    window.addDockWidget(Qt::RightDockWidgetArea, otherDock);
    window.tabifyDockWidget(dock, otherDock);

    auto* pageHost = new QWidget;
    auto* layout = new QVBoxLayout(pageHost);
    auto* selector = new QTabBar(pageHost);
    auto* stack = new QStackedWidget(pageHost);
    layout->addWidget(selector);
    layout->addWidget(stack);
    stack->addWidget(new QWidget);
    selector->addTab(QStringLiteral("Processes"));
    dock->setWidget(pageHost);

    window.show();
    otherDock->raise();
    dock->hide();

    ASSERT_TRUE(window.tabifiedDockWidgets(dock).contains(otherDock));
    gt::gui::detail::initializeProcessDockPages(stack, selector, dock);

    ASSERT_EQ(stack->count(), 2);
    ASSERT_EQ(selector->count(), 2);
    EXPECT_FALSE(selector->isHidden());
    EXPECT_EQ(selector->tabData(1).toString(),
              QStringLiteral("test-process-dock-page"));

    selector->setCurrentIndex(1);
    EXPECT_EQ(stack->currentIndex(), 1);

    auto* page = dynamic_cast<TestProcessDockPage*>(stack->widget(1));
    ASSERT_NE(page, nullptr);
    selector->setCurrentIndex(0);
    page->activationRequested();
    EXPECT_EQ(selector->currentIndex(), 1);
    EXPECT_TRUE(dock->isVisible());
}

TEST(ProcessDockExtensions, rejectsInvalidAndDuplicatePages)
{
    QObject owner;
    gt::gui::registerProcessDockPage(&owner, [] { return nullptr; });
    gt::gui::registerProcessDockPage(&owner, [] {
        return new TestProcessDockPage(QStringLiteral(" "),
                                       QStringLiteral("Blank ID"));
    });
    gt::gui::registerProcessDockPage(&owner, [] {
        return new TestProcessDockPage(QStringLiteral("no-title"),
                                       QStringLiteral(" "));
    });
    gt::gui::registerProcessDockPage(&owner, [] {
        return new TestProcessDockPage(QStringLiteral("processes"),
                                       QStringLiteral("Reserved"));
    });
    gt::gui::registerProcessDockPage(&owner, [] {
        return new TestProcessDockPage(QStringLiteral("unique-page"),
                                       QStringLiteral("First"));
    });
    gt::gui::registerProcessDockPage(&owner, [] {
        return new TestProcessDockPage(QStringLiteral("unique-page"),
                                       QStringLiteral("Duplicate"));
    });

    QStackedWidget stack;
    stack.addWidget(new QWidget);
    QTabBar selector;
    selector.addTab(QStringLiteral("Processes"));
    QDockWidget dock;

    gt::gui::detail::initializeProcessDockPages(&stack, &selector, &dock);

    EXPECT_EQ(stack.count(), 2);
    EXPECT_EQ(selector.count(), 2);
    EXPECT_EQ(selector.tabData(1).toString(), QStringLiteral("unique-page"));
}

TEST(ProcessDockExtensions, hidesSelectorWhenOnlyBuiltInPageExists)
{
    QStackedWidget stack;
    stack.addWidget(new QWidget);
    QTabBar selector;
    selector.addTab(QStringLiteral("Processes"));
    selector.show();
    QDockWidget dock;

    gt::gui::detail::initializeProcessDockPages(&stack, &selector, &dock);

    EXPECT_TRUE(selector.isHidden());
}

TEST(ProcessDockExtensions, addActionReceivesClickedTaskAndOwningModule)
{
    QObject owner;
    GtTask selectedTask;
    GtTask clickedTask;
    GtTaskGroup taskGroup;
    QObject* receivedOwner = nullptr;
    GtObject* receivedTarget = nullptr;
    int visibilityCalls = 0;

    auto action =
        makeInvokableAction(QStringLiteral("Add result"),
                            [&receivedOwner, &receivedTarget](
                                QObject* callbackOwner, GtObject* target) {
                                receivedOwner = callbackOwner;
                                receivedTarget = target;
                            });
    action.setVisibilityMethod([&visibilityCalls](QObject*, GtObject*) {
        ++visibilityCalls;
        return true;
    });

    gt::gui::registerProcessAddAction(&owner, action);

    GtObject* target = gt::gui::detail::processAddTarget(
        &clickedTask, &selectedTask, &taskGroup);
    EXPECT_EQ(target, &clickedTask);

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockAddActions(), menu, target);
    ASSERT_EQ(addedActions.size(), 1);
    EXPECT_EQ(visibilityCalls, 1);
    addedActions.first()->trigger();

    EXPECT_EQ(receivedOwner, &owner);
    EXPECT_EQ(receivedTarget, &clickedTask);
}

TEST(ProcessDockExtensions, contextActionReceivesClickedComponent)
{
    QObject owner;
    GtTask selectedComponent;
    GtTask clickedComponent;
    GtObject* receivedTarget = nullptr;

    gt::gui::registerProcessContextAction(
        &owner,
        makeInvokableAction(QStringLiteral("Inspect process"),
                            [&receivedTarget](QObject*, GtObject* target) {
                                receivedTarget = target;
                            }));

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockContextActions(), menu, &clickedComponent);
    ASSERT_EQ(addedActions.size(), 1);
    addedActions.first()->trigger();

    EXPECT_NE(receivedTarget, &selectedComponent);
    EXPECT_EQ(receivedTarget, &clickedComponent);
}

TEST(ProcessDockExtensions, taskGroupFallbackCanBeTriggered)
{
    QObject owner;
    GtTaskGroup taskGroup;
    GtObject* receivedTarget = nullptr;

    gt::gui::registerProcessAddAction(
        &owner,
        makeInvokableAction(QStringLiteral("Add result"),
                            [&receivedTarget](QObject*, GtObject* target) {
                                receivedTarget = target;
                            }));

    GtObject* target =
        gt::gui::detail::processAddTarget(nullptr, nullptr, &taskGroup);
    ASSERT_EQ(target, &taskGroup);

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockAddActions(), menu, target);
    ASSERT_EQ(addedActions.size(), 1);
    addedActions.first()->trigger();

    EXPECT_EQ(receivedTarget, &taskGroup);
}

TEST(ProcessDockExtensions, updatesVisibilityAndVerificationPredicatesOnce)
{
    QObject owner;
    GtTask target;
    bool visible = false;
    bool enabled = false;
    int visibilityCalls = 0;

    auto action = makeInvokableAction(QStringLiteral("Conditional action"),
                                      [](QObject*, GtObject*) { });
    action.setVisibilityMethod([&](QObject*, GtObject*) {
        ++visibilityCalls;
        return visible;
    });
    action.setVerificationMethod([&](QObject*, GtObject*) { return enabled; });
    gt::gui::registerProcessContextAction(&owner, action);

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockContextActions(), menu, &target);
    ASSERT_EQ(addedActions.size(), 1);
    QAction* contributedAction = addedActions.first();

    EXPECT_EQ(visibilityCalls, 1);
    EXPECT_FALSE(contributedAction->isVisible());
    EXPECT_FALSE(contributedAction->isEnabled());

    visible = true;
    enabled = true;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(&menu, "aboutToShow", Qt::DirectConnection));
    EXPECT_EQ(visibilityCalls, 2);
    EXPECT_TRUE(contributedAction->isVisible());
    EXPECT_TRUE(contributedAction->isEnabled());

    visible = false;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(&menu, "aboutToShow", Qt::DirectConnection));
    EXPECT_EQ(visibilityCalls, 3);
    EXPECT_FALSE(contributedAction->isVisible());
}

TEST(ProcessDockExtensions, disablesAndGuardsActionsAfterOwnerDestruction)
{
    int calls = 0;
    auto* owner = new QObject;
    auto* target = new GtTask;
    int predicateCalls = 0;
    auto registeredAction =
        makeInvokableAction(QStringLiteral("Temporary"),
                            [&calls](QObject*, GtObject*) { ++calls; });
    registeredAction.setVisibilityMethod(
        [&predicateCalls](QObject*, GtObject*) {
            ++predicateCalls;
            return true;
        });
    gt::gui::registerProcessAddAction(owner, registeredAction);

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockAddActions(), menu, target);
    ASSERT_EQ(addedActions.size(), 1);
    QAction* action = addedActions.first();

    delete owner;
    EXPECT_FALSE(action->isEnabled());
    EXPECT_FALSE(action->isVisible());
    ASSERT_TRUE(
        QMetaObject::invokeMethod(&menu, "aboutToShow", Qt::DirectConnection));
    EXPECT_EQ(predicateCalls, 1);

    // QAction::trigger() normally ignores disabled actions. Re-enable it to
    // verify that the callback itself also checks the lifetime guard.
    action->setEnabled(true);
    action->setVisible(true);
    action->trigger();
    EXPECT_EQ(calls, 0);

    delete target;
}

TEST(ProcessDockExtensions, disablesAndGuardsActionsAfterTargetDestruction)
{
    QObject owner;
    int calls = 0;
    auto* target = new GtTask;
    gt::gui::registerProcessContextAction(
        &owner,
        makeInvokableAction(QStringLiteral("Inspect"),
                            [&calls](QObject*, GtObject*) { ++calls; }));

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockContextActions(), menu, target);
    ASSERT_EQ(addedActions.size(), 1);
    QAction* action = addedActions.first();

    delete target;
    EXPECT_FALSE(action->isEnabled());
    EXPECT_FALSE(action->isVisible());

    action->setEnabled(true);
    action->setVisible(true);
    action->trigger();
    EXPECT_EQ(calls, 0);
}

TEST(ProcessDockExtensions, allowsContributedActionsWithNullTarget)
{
    QObject owner;
    int calls = 0;
    bool receivedNullTarget = false;
    gt::gui::registerProcessAddAction(
        &owner, makeInvokableAction(
                    QStringLiteral("Global action"),
                    [&calls, &receivedNullTarget](QObject*, GtObject* target) {
                        ++calls;
                        receivedNullTarget = target == nullptr;
                    }));

    QMenu menu;
    const auto addedActions = gt::gui::detail::addProcessDockActionsToMenu(
        gt::gui::detail::processDockAddActions(), menu, nullptr);
    ASSERT_EQ(addedActions.size(), 1);
    EXPECT_TRUE(addedActions.first()->isEnabled());
    EXPECT_TRUE(addedActions.first()->isVisible());
    addedActions.first()->trigger();

    EXPECT_EQ(calls, 1);
    EXPECT_TRUE(receivedNullTarget);
}
