/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: test_gt_coredatamodel
 *
 *  Created on: 02.09.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gtest/gtest.h"

#include "gt_coredatamodel.h"
#include "gt_coreapplication.h"
#include "gt_externalizationmanager.h"
#include "gt_object.h"
#include "gt_objectfactory.h"
#include "gt_project.h"
#include "gt_projectanalyzer.h"
#include "gt_projectstateio.h"
#include "internal/gt_projectstateio_p.h"
#include "gt_projectprovider.h"
#include "gt_saveprojecthelper.h"
#include "gt_label.h"
#include "gt_labeldata.h"
#include "gt_processdata.h"
#include "gt_propertyconnection.h"
#include "gt_objectlinkproperty.h"
#include "gt_intproperty.h"
#include "gt_task.h"
#include "gt_taskgroup.h"
#include "gt_processfactory.h"
#include "gt_testhelper.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUuid>
#include <QIdentityProxyModel>
#include <QPersistentModelIndex>
#include "gt_explorermodel.h"
#include "gt_objectgroup.h"
#include "gt_styledmodel.h"

#include <memory>
#include <stdexcept>
#include <utility>

class ProjectUuidLinkObject : public GtObject
{
    Q_OBJECT

public:
    Q_INVOKABLE ProjectUuidLinkObject() :
        m_link(QStringLiteral("link"), QStringLiteral("Link"),
               QStringLiteral("Object link"), this, {GT_CLASSNAME(GtObject)}),
        m_value(QStringLiteral("value"), QStringLiteral("Value"),
                QStringLiteral("Value for a property connection"), 0)
    {
        registerProperty(m_link);
        registerProperty(m_value);
    }

    GtObjectLinkProperty* link()
    {
        return &m_link;
    }
    GtIntProperty* value()
    {
        return &m_value;
    }

private:
    GtObjectLinkProperty m_link;
    GtIntProperty m_value;
};

class ProjectUuidTask : public GtTask
{
    Q_OBJECT

public:
    Q_INVOKABLE ProjectUuidTask() :
        m_link(QStringLiteral("link"), QStringLiteral("Link"),
               QStringLiteral("Object link"), this, {GT_CLASSNAME(GtObject)})
    {
        registerProperty(m_link);
    }

    GtObjectLinkProperty* link()
    {
        return &m_link;
    }

private:
    GtObjectLinkProperty m_link;
};

class ProjectStateCatalog : public GtObject
{
    Q_OBJECT

public:
    Q_INVOKABLE ProjectStateCatalog() = default;
};

class TestCoreDataModel : public GtCoreDatamodel
{
public:
    TestCoreDataModel() : GtCoreDatamodel()
    {
    }

    bool appendProjectDataForTest(GtProject* project,
                                  const QList<GtObject*>& projectData)
    {
        return appendProjectData(project, projectData);
    }
};

/// This is a test fixture that does a init for each test
class TestGtCoreDataModel : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model = new TestCoreDataModel;
    }

    void TearDown() override
    {
        delete m_model;
    }

    GtCoreDatamodel* m_model;

};

TEST_F(TestGtCoreDataModel, instance)
{
    ASSERT_TRUE(m_model != nullptr);

    GtCoreDatamodel* model = gtDataModel;

    ASSERT_TRUE(m_model == model);

    GtCoreDatamodel* model2 = GtCoreDatamodel::instance();

    ASSERT_TRUE(m_model == model2);
}

TEST_F(TestGtCoreDataModel, getUniqueName)
{
    using s = std::string;
    std::vector<s> l = {"aa", "bb", "bb[2]", "cc", "cc[2]", "cc[3]"};

    auto f = [](const s& str) { return QString(str.c_str()); };

    EXPECT_EQ(s("unique"), gt::makeUniqueName("unique", l, f).toStdString());
    EXPECT_EQ(s("aa[2]"), gt::makeUniqueName("aa", l, f).toStdString());
    EXPECT_EQ(s("bb[3]"), gt::makeUniqueName("bb", l, f).toStdString());
    EXPECT_EQ(s("cc[4]"), gt::makeUniqueName("cc", l, f).toStdString());

    std::vector<QString> l2 = {"aa", "bb", "bb[2]", "cc", "cc[2]", "cc[3]"};

    EXPECT_EQ(s("unique"), gt::makeUniqueName("unique", l2).toStdString());
    EXPECT_EQ(s("aa[2]"), gt::makeUniqueName("aa", l2).toStdString());
    EXPECT_EQ(s("bb[3]"), gt::makeUniqueName("bb", l2).toStdString());
    EXPECT_EQ(s("cc[4]"), gt::makeUniqueName("cc", l2).toStdString());
}

TEST_F(TestGtCoreDataModel, makeUnqiueName)
{
    GtObject parent;
    GtObject* child1 = new GtObject;
    child1->setObjectName("Test");
    parent.appendChild(child1);
    GtObject* child2 = new GtObject;
    child2->setObjectName("Test[3]");
    parent.appendChild(child2);

    auto newName = gt::makeUniqueName("Test", parent);
    EXPECT_EQ(newName.toStdString(), "Test[2]");

    GtObject* child3 = new GtObject;
    child3->setObjectName(newName);
    parent.appendChild(child3);

    EXPECT_EQ(gt::makeUniqueName("Test", parent).toStdString(), "Test[4]");

    // this overload should only check its siblings
    EXPECT_EQ(gt::makeUniqueName(*child3).toStdString(), "Test[2]");
    // check if custom name is provided
    EXPECT_EQ(gt::makeUniqueName(*child3, "Test[3]").toStdString(), "Test[3][2]");
}

TEST_F(TestGtCoreDataModel, makeUnqiueName_null_parent)
{
    auto newName = gt::makeUniqueName("Test", nullptr);
    EXPECT_EQ(newName.toStdString(), "Test");
}

TEST_F(TestGtCoreDataModel, appendProjectDataRejectsEmptyData)
{
    EXPECT_FALSE(static_cast<TestCoreDataModel*>(m_model)
                 ->appendProjectDataForTest(nullptr, {}));
}

class ProjectLifecycleTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_previousExternalizationDir = gtExternalizationManager->projectDir();
        m_previousConfigHome = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME",
                gtTestHelper->newTempDir().absolutePath().toUtf8());
        m_app = std::make_unique<GtCoreApplication>(
                    QCoreApplication::instance(),
                    GtCoreApplication::AppMode::Batch);
        m_app->init();

        QDir roamingPath(GtCoreApplication::roamingPath());
        ASSERT_TRUE(roamingPath.mkpath(QStringLiteral("session")));

        m_sessionId = QStringLiteral("project-lifecycle-") +
                      QUuid::createUuid().toString(QUuid::WithoutBraces);
        ASSERT_TRUE(m_app->newSession(m_sessionId));
        m_app->switchSession(m_sessionId);
        ASSERT_NE(m_app->session(), nullptr);
    }

    void TearDown() override
    {
        m_app->switchSession(QStringLiteral("default"));
        m_app->deleteSession(m_sessionId);
        m_app.reset();
        gtExternalizationManager->onProjectLoaded(
            m_previousExternalizationDir);

        if (m_previousConfigHome.isNull())
        {
            qunsetenv("XDG_CONFIG_HOME");
        }
        else
        {
            qputenv("XDG_CONFIG_HOME", m_previousConfigHome);
        }
    }

    GtProject* createProject(const QString& name)
    {
        GtProjectProvider provider;
        provider.setProjectName(name);
        provider.setProjectPath(gtTestHelper->newTempDir().absolutePath());
        return provider.project();
    }

    std::unique_ptr<GtCoreApplication> m_app;
    QString m_sessionId;
    QByteArray m_previousConfigHome;
    QString m_previousExternalizationDir;
};

TEST_F(ProjectLifecycleTest, opensClosesAndSwitchesProjects)
{
    GtProject* first = createProject(QStringLiteral("First Project"));
    GtProject* second = createProject(QStringLiteral("Second Project"));
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(first, false));
    ASSERT_TRUE(gtDataModel->newProject(second, false));

    EXPECT_TRUE(gtDataModel->openProject(first));
    EXPECT_TRUE(first->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), first);

    EXPECT_TRUE(gtDataModel->switchProject(second));
    EXPECT_FALSE(first->isOpen());
    EXPECT_EQ(first->childCount<GtObject*>(), 0);
    EXPECT_TRUE(second->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), second);

    EXPECT_TRUE(gtDataModel->switchProject(second));
    EXPECT_FALSE(gtDataModel->switchProject(nullptr));
    EXPECT_TRUE(gtDataModel->closeProject(second));
    EXPECT_FALSE(second->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), nullptr);
}

TEST_F(ProjectLifecycleTest, appendChildUniqueTransfersOwnership)
{
    GtProject* project = createProject(QStringLiteral("Unique Child"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    auto child = std::make_unique<GtObject>();
    QPointer<GtObject> observed(child.get());

    const QModelIndex index =
        gtDataModel->appendChild(std::move(child), project);
    ASSERT_TRUE(index.isValid());
    ASSERT_NE(observed.data(), nullptr);
    EXPECT_EQ(gtDataModel->objectFromIndex(index), observed.data());
    EXPECT_EQ(observed->parent(), project);

    EXPECT_TRUE(gtDataModel->deleteFromModel(observed.data()));
    EXPECT_TRUE(observed.isNull());
}

TEST_F(ProjectLifecycleTest, appendChildUniqueDeletesRejectedChild)
{
    class RejectingParent : public GtObject
    {
    protected:
        bool childAccepted(GtObject*) override
        {
            return false;
        }
    } parent;

    GtProject* project = createProject(QStringLiteral("Reject Child"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));
    ASSERT_TRUE(project->appendChild(&parent));

    const QModelIndex parentIndex = gtDataModel->indexFromObject(&parent);
    ASSERT_TRUE(parentIndex.isValid());
    EXPECT_EQ(gtDataModel->rowCount(parentIndex), 0);

    auto child = std::make_unique<GtObject>();
    QPointer<GtObject> observed(child.get());

    const QModelIndex index =
        gtDataModel->appendChild(std::move(child), &parent);
    EXPECT_FALSE(index.isValid());
    EXPECT_TRUE(observed.isNull());
    EXPECT_EQ(gtDataModel->rowCount(parentIndex), 0);
}

TEST_F(ProjectLifecycleTest, newProjectRollsBackWhenOpeningFails)
{
    GtProject* current = createProject(QStringLiteral("Current Project"));
    ASSERT_NE(current, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(current, true));

    GtProject* rejected = createProject(QStringLiteral("Rejected Project"));
    ASSERT_NE(rejected, nullptr);
    EXPECT_FALSE(gtDataModel->newProject(rejected, true));
    EXPECT_TRUE(current->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), current);
    EXPECT_EQ(gtDataModel->findProject(rejected->objectName()), nullptr);
    EXPECT_EQ(rejected->parent(), nullptr);
    delete rejected;
}

TEST_F(ProjectLifecycleTest, newProjectCanBeAddedWhileAnotherProjectIsOpen)
{
    GtProject* current = createProject(QStringLiteral("Current Project"));
    GtProject* added = createProject(QStringLiteral("Added Project"));
    ASSERT_NE(current, nullptr);
    ASSERT_NE(added, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(current, true));

    ASSERT_TRUE(gtDataModel->newProject(added, false));
    EXPECT_TRUE(current->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), current);
    EXPECT_FALSE(added->isOpen());
    EXPECT_EQ(gtDataModel->findProject(added->objectName()), added);

    EXPECT_TRUE(gtDataModel->switchProject(added));
    EXPECT_FALSE(current->isOpen());
    EXPECT_TRUE(added->isOpen());
    EXPECT_EQ(gtDataModel->currentProject(), added);
}

TEST_F(ProjectLifecycleTest, openProjectRejectsProjectOutsideSession)
{
    std::unique_ptr<GtProject> detached(
        createProject(QStringLiteral("Detached Project")));
    ASSERT_NE(detached, nullptr);

    EXPECT_FALSE(gtDataModel->openProject(detached.get()));
    EXPECT_FALSE(detached->isOpen());
    EXPECT_EQ(detached->childCount<GtObject*>(), 0);
    EXPECT_EQ(gtDataModel->currentProject(), nullptr);
}

TEST_F(ProjectLifecycleTest, duplicateIsPersistedAndReturnedClosed)
{
    GtProject* source = createProject(QStringLiteral("Source Project"));
    ASSERT_NE(source, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(source, true));

    GtProjectProvider provider(source);
    const QString duplicatePath = gtTestHelper->newTempDir().absolutePath();
    std::unique_ptr<GtProject> duplicate(provider.duplicateProject(
        QStringLiteral("Duplicate Project"), duplicatePath));

    ASSERT_NE(duplicate, nullptr);
    EXPECT_FALSE(duplicate->isOpen());
    EXPECT_EQ(duplicate->objectName(), QStringLiteral("Duplicate Project"));
    EXPECT_EQ(duplicate->path(), duplicatePath);
    EXPECT_EQ(duplicate->childCount<GtObject*>(), 0);
    EXPECT_TRUE(QFileInfo::exists(duplicatePath + QDir::separator() +
                                  GtProject::mainFilename()));
}

namespace
{
const auto stateModule = QStringLiteral("Example Module");
const auto stateDirectory = QStringLiteral("module-state");
const auto stateFile = QStringLiteral("catalog");

QByteArray
readStateFile(const QDir& dir, const QString& name)
{
    QFile file(dir.filePath(name));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool
writeStateFile(const QDir& dir, const QString& name, const QByteArray& data)
{
    QSaveFile file(dir.filePath(name));
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() &&
           file.commit();
}

gt::ProjectStateIO
catalogStateIO()
{
    return {
        stateDirectory,
        [](const GtProject&, const QDir& source) -> gt::ProjectStateLoadResult {
            auto catalog = std::make_unique<ProjectStateCatalog>();
            catalog->setObjectName(
                QString::fromUtf8(readStateFile(source, stateFile)));
            catalog->setFactory(gtObjectFactory);
            return {std::move(catalog), {}};
        },
        [](const GtProject& target, const QDir& destination) {
            const auto* catalog =
                target.findDirectChild<ProjectStateCatalog*>();
            return catalog && destination.mkpath(QStringLiteral(".")) &&
                   writeStateFile(destination, stateFile,
                                  catalog->objectName().toUtf8());
        }};
}
} // namespace

TEST_F(ProjectLifecycleTest, validatesProjectStateIORegistration)
{
    gt::detail::ScopedProjectStateIORegistry registry;

    auto registerPath = [](const QString& path) {
        auto io = catalogStateIO();
        io.relativeDirectory = path;
        return gt::registerProjectStateIO(stateModule, std::move(io));
    };

    auto missingLoader = catalogStateIO();
    missingLoader.load = {};
    EXPECT_FALSE(
        gt::registerProjectStateIO(stateModule, std::move(missingLoader)));
    auto missingSaver = catalogStateIO();
    missingSaver.save = {};
    EXPECT_FALSE(
        gt::registerProjectStateIO(stateModule, std::move(missingSaver)));
    EXPECT_FALSE(gt::registerProjectStateIO({}, catalogStateIO()));

    EXPECT_FALSE(registerPath(QStringLiteral("../outside")));
    EXPECT_FALSE(registerPath(QStringLiteral("tasks/catalog")));
    EXPECT_FALSE(registerPath(QStringLiteral("backup")));
    EXPECT_TRUE(registerPath(QStringLiteral("module-state/catalog")));
    EXPECT_FALSE(registerPath(QStringLiteral("MODULE-STATE")));
    EXPECT_FALSE(registerPath(QStringLiteral("module-state/CATALOG")));
    EXPECT_FALSE(registerPath(QStringLiteral("module-state/catalog/nested")));
    EXPECT_TRUE(registerPath(QStringLiteral("module-state/another-catalog")));
}

TEST_F(ProjectLifecycleTest, persistsAndRestoresModuleProjectState)
{
    auto* project = createProject(QStringLiteral("Module State Project"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    const QDir root(project->path());
    const QDir state(root.filePath(stateDirectory));
    const auto manifest = GtProject::mainFilename();
    QString backupName;

    {
        gt::detail::ScopedProjectStateIORegistry registry;
        if (!gtObjectFactory->knownClass(
                ProjectStateCatalog::staticMetaObject.className()))
        {
            ASSERT_TRUE(gtObjectFactory->registerClass(
                ProjectStateCatalog::staticMetaObject, QStringLiteral("Core")));
        }
        ASSERT_TRUE(gt::registerProjectStateIO(stateModule, catalogStateIO()));

        ASSERT_TRUE(gtDataModel->openProject(project));
        auto* catalog = project->findDirectChild<ProjectStateCatalog*>();
        ASSERT_NE(catalog, nullptr);
        EXPECT_TRUE(catalog->objectName().isEmpty());
        EXPECT_FALSE(state.exists());

        catalog->setObjectName(QStringLiteral("Saved catalog"));
        ASSERT_TRUE(gtDataModel->saveProject(project));
        EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Saved catalog"));
        EXPECT_TRUE(readStateFile(root, manifest).contains("PROJECT-STATE"));

        ASSERT_TRUE(gtDataModel->closeProject(project));
        ASSERT_TRUE(gtDataModel->openProject(project));
        catalog = project->findDirectChild<ProjectStateCatalog*>();
        ASSERT_NE(catalog, nullptr);
        EXPECT_EQ(catalog->objectName(), QStringLiteral("Saved catalog"));

        catalog->setObjectName(QStringLiteral("Unsaved catalog"));
        GtProjectProvider provider(project);
        std::unique_ptr<GtProject> duplicate(provider.duplicateProject(
            QStringLiteral("Cloned State"),
            gtTestHelper->newTempDir().absolutePath()));
        ASSERT_NE(duplicate, nullptr);
        const QDir copied(QDir(duplicate->path()).filePath(stateDirectory));
        EXPECT_EQ(readStateFile(copied, stateFile),
                  QByteArray("Unsaved catalog"));
        EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Saved catalog"));

        project->createBackup();
        const QDir backups(root.filePath(QStringLiteral("backup")));
        const auto entries =
            backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        ASSERT_EQ(entries.size(), 1);
        backupName = entries.constFirst();
        const QDir backup(backups.filePath(backupName));
        EXPECT_EQ(
            readStateFile(QDir(backup.filePath(stateDirectory)), stateFile),
            QByteArray("Saved catalog"));
        ASSERT_TRUE(gtDataModel->closeProject(project));
    }

    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_EQ(project->findDirectChild<ProjectStateCatalog*>(), nullptr);
    ASSERT_TRUE(gtDataModel->saveProject(project));

    GtProjectProvider provider(project);
    std::unique_ptr<GtProject> duplicate(
        provider.duplicateProject(QStringLiteral("Copied State"),
                                  gtTestHelper->newTempDir().absolutePath()));
    ASSERT_NE(duplicate, nullptr);
    const QDir copiedRoot(duplicate->path());
    EXPECT_EQ(
        readStateFile(QDir(copiedRoot.filePath(stateDirectory)), stateFile),
        QByteArray("Saved catalog"));
    EXPECT_TRUE(readStateFile(copiedRoot, manifest).contains("PROJECT-STATE"));

    ASSERT_TRUE(gtDataModel->closeProject(project));
    {
        gt::detail::ScopedProjectStateIORegistry registry;
        const auto otherModule = QStringLiteral("Other Module");
        ASSERT_TRUE(gt::registerProjectStateIO(otherModule, catalogStateIO()));
        ASSERT_TRUE(gtDataModel->openProject(project));
        EXPECT_EQ(project->findDirectChild<ProjectStateCatalog*>(), nullptr);
        const auto errors = GtProjectAnalyzer(project).projectStateErrors();
        ASSERT_EQ(errors.size(), 1);
        EXPECT_TRUE(errors.constFirst().contains(otherModule));
        ASSERT_TRUE(gtDataModel->saveProject(project));
        EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Saved catalog"));
        ASSERT_TRUE(gtDataModel->closeProject(project));
    }

    ASSERT_TRUE(writeStateFile(state, stateFile, "New catalog"));
    const auto extraFile = QStringLiteral("new-file");
    const auto unrelatedFile = QStringLiteral("notes.txt");
    ASSERT_TRUE(writeStateFile(state, extraFile, "Remove on restore"));
    ASSERT_TRUE(writeStateFile(root, unrelatedFile, "Keep on restore"));

    ASSERT_EQ(project->restoreBackupFiles(backupName),
              GtProject::RestoreStatus::Success);
    EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Saved catalog"));
    EXPECT_FALSE(QFileInfo::exists(state.filePath(extraFile)));
    EXPECT_EQ(readStateFile(root, unrelatedFile),
              QByteArray("Keep on restore"));
}

TEST_F(ProjectLifecycleTest, preservesProjectStateAfterLoaderFailure)
{
    gt::detail::ScopedProjectStateIORegistry registry;
    auto* project = createProject(QStringLiteral("Failed State Load"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    const QDir root(project->path());
    const QDir state(root.filePath(stateDirectory));
    const auto healthyDirectory = QStringLiteral("healthy-state");
    const QDir healthy(root.filePath(healthyDirectory));
    enum class Failure
    {
        None,
        Error,
        Exception
    };
    auto failure = Failure::None;
    int saverCalls = 0;
    ASSERT_TRUE(gt::registerProjectStateIO(
        stateModule,
        {stateDirectory,
         [&](const GtProject&, const QDir&) -> gt::ProjectStateLoadResult {
             if (failure == Failure::Exception)
             {
                 throw std::runtime_error("catalog loader threw");
             }
             if (failure == Failure::Error)
             {
                 auto rejected = std::make_unique<ProjectStateCatalog>();
                 rejected->setObjectName(QStringLiteral("Do not attach"));
                 return {std::move(rejected),
                         QStringLiteral("invalid catalog")};
             }
             return {};
         },
         [&](const GtProject&, const QDir& destination) {
             ++saverCalls;
             return destination.mkpath(QStringLiteral(".")) &&
                    writeStateFile(destination, stateFile, "Original catalog");
         }}));
    ASSERT_TRUE(gt::registerProjectStateIO(
        stateModule,
        {healthyDirectory,
         [](const GtProject&, const QDir&) -> gt::ProjectStateLoadResult {
             return {};
         },
         [](const GtProject&, const QDir& destination) {
             return destination.mkpath(QStringLiteral(".")) &&
                    writeStateFile(destination, stateFile, "Healthy state");
         }}));

    ASSERT_TRUE(gtDataModel->openProject(project));
    ASSERT_TRUE(gtDataModel->saveProject(project));
    ASSERT_EQ(saverCalls, 1);
    ASSERT_TRUE(gtDataModel->closeProject(project));
    ASSERT_TRUE(writeStateFile(state, stateFile, "Unreadable catalog"));

    for (auto mode : {Failure::Error, Failure::Exception})
    {
        failure = mode;
        ASSERT_TRUE(gtDataModel->openProject(project));
        EXPECT_EQ(project->findDirectChild<ProjectStateCatalog*>(), nullptr);
        GtProjectAnalyzer analyzer(project);
        EXPECT_TRUE(analyzer.hasIrregularities());
        const auto errors = analyzer.projectStateErrors();
        ASSERT_EQ(errors.size(), 1);
        EXPECT_TRUE(errors.constFirst().contains(stateModule));
        EXPECT_TRUE(errors.constFirst().contains(stateDirectory));

        ASSERT_TRUE(QFile::remove(healthy.filePath(stateFile)));
        ASSERT_TRUE(gtDataModel->saveProject(project));
        EXPECT_EQ(saverCalls, 1);
        EXPECT_EQ(readStateFile(state, stateFile),
                  QByteArray("Unreadable catalog"));
        EXPECT_EQ(readStateFile(healthy, stateFile),
                  QByteArray("Healthy state"));

        GtProjectProvider provider(project);
        std::unique_ptr<GtProject> duplicate(provider.duplicateProject(
            QStringLiteral("Preserved State"),
            gtTestHelper->newTempDir().absolutePath()));
        ASSERT_NE(duplicate, nullptr);
        const QDir copied(QDir(duplicate->path()).filePath(stateDirectory));
        EXPECT_EQ(readStateFile(copied, stateFile),
                  QByteArray("Unreadable catalog"));
        EXPECT_EQ(saverCalls, 1);
        ASSERT_TRUE(gtDataModel->closeProject(project));
    }

    failure = Failure::None;
    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_TRUE(GtProjectAnalyzer(project).projectStateErrors().isEmpty());
    ASSERT_TRUE(gtDataModel->saveProject(project));
    EXPECT_EQ(saverCalls, 2);
    EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Original catalog"));
}

TEST_F(ProjectLifecycleTest, rejectsUndeclaredDirectoryAndAbortsOnSaverFailure)
{
    gt::detail::ScopedProjectStateIORegistry registry;
    auto* project = createProject(QStringLiteral("State Save Failure"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    const QDir root(project->path());
    const QDir state(root.filePath(stateDirectory));
    ASSERT_TRUE(root.mkpath(stateDirectory));
    ASSERT_TRUE(writeStateFile(state, stateFile, "Unrelated contents"));

    int loaderCalls = 0;
    int saverCalls = 0;
    bool throwOnSave = false;
    bool finishSave = false;
    ASSERT_TRUE(gt::registerProjectStateIO(
        stateModule,
        {stateDirectory,
         [&](const GtProject&, const QDir&) -> gt::ProjectStateLoadResult {
             ++loaderCalls;
             return {};
         },
         [&](const GtProject&, const QDir& destination) {
             ++saverCalls;
             if (throwOnSave)
             {
                 throw std::runtime_error("no storage available");
             }
             const auto content =
                 finishSave ? "Complete state" : "Partial state";
             return writeStateFile(destination, stateFile, content) &&
                    finishSave;
         }}));

    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_EQ(loaderCalls, 0);
    EXPECT_FALSE(GtProjectAnalyzer(project).projectStateErrors().isEmpty());
    ASSERT_TRUE(gtDataModel->saveProject(project));
    EXPECT_EQ(saverCalls, 0);
    EXPECT_EQ(readStateFile(state, stateFile),
              QByteArray("Unrelated contents"));
    ASSERT_TRUE(gtDataModel->closeProject(project));

    // An empty unclaimed directory can be used after reopening.
    ASSERT_TRUE(QFile::remove(state.filePath(stateFile)));
    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_EQ(loaderCalls, 1);
    EXPECT_TRUE(GtProjectAnalyzer(project).projectStateErrors().isEmpty());

    const auto manifest = GtProject::mainFilename();
    const auto savedManifest = readStateFile(root, manifest);
    ASSERT_FALSE(savedManifest.isEmpty());
    GtSaveProjectHelper failedSave(project);
    failedSave.run();
    EXPECT_FALSE(failedSave.success());
    EXPECT_EQ(saverCalls, 1);
    EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Partial state"));
    EXPECT_EQ(readStateFile(root, manifest), savedManifest);

    throwOnSave = true;
    EXPECT_FALSE(gtDataModel->saveProject(project));
    EXPECT_EQ(saverCalls, 2);
    EXPECT_EQ(readStateFile(root, manifest), savedManifest);

    throwOnSave = false;
    finishSave = true;
    ASSERT_TRUE(gtDataModel->saveProject(project));
    EXPECT_EQ(saverCalls, 3);
    EXPECT_EQ(readStateFile(state, stateFile), QByteArray("Complete state"));
    EXPECT_TRUE(readStateFile(root, manifest).contains("PROJECT-STATE"));
}

TEST_F(ProjectLifecycleTest, saverWithoutDirectoryDoesNotClaimProjectState)
{
    gt::detail::ScopedProjectStateIORegistry registry;
    auto* project = createProject(QStringLiteral("Empty Project State"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    ASSERT_TRUE(gt::registerProjectStateIO(
        stateModule, {stateDirectory,
                      [](const GtProject&, const QDir&)
                          -> gt::ProjectStateLoadResult { return {}; },
                      [](const GtProject&, const QDir&) { return true; }}));

    ASSERT_TRUE(gtDataModel->openProject(project));
    ASSERT_TRUE(gtDataModel->saveProject(project));
    const QDir root(project->path());
    EXPECT_FALSE(root.exists(stateDirectory));
    EXPECT_FALSE(readStateFile(root, GtProject::mainFilename())
                     .contains("PROJECT-STATE"));

    ASSERT_TRUE(gtDataModel->closeProject(project));
    ASSERT_TRUE(root.mkpath(stateDirectory));
    ASSERT_TRUE(writeStateFile(QDir(root.filePath(stateDirectory)), stateFile,
                               "Unrelated contents"));
    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_FALSE(GtProjectAnalyzer(project).projectStateErrors().isEmpty());
}

TEST_F(ProjectLifecycleTest, preservesOpaqueProjectStateMetadata)
{
    gt::detail::ScopedProjectStateIORegistry registry;
    auto* project = createProject(QStringLiteral("Opaque Project State"));
    ASSERT_NE(project, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(project, false));

    const QDir root(project->path());
    const auto manifest = GtProject::mainFilename();
    auto saved = readStateFile(root, manifest);
    ASSERT_TRUE(saved.contains("</GTLAB>"));
    ASSERT_TRUE(writeStateFile(
        root, manifest,
        saved.replace("</GTLAB>",
                      "<PROJECTFILES><DIRECTORY name=\"module-state\"/>"
                      "</PROJECTFILES></GTLAB>")));
    ASSERT_TRUE(gt::registerProjectStateIO(stateModule, catalogStateIO()));

    ASSERT_TRUE(gtDataModel->openProject(project));
    EXPECT_EQ(project->findDirectChild<ProjectStateCatalog*>(), nullptr);
    EXPECT_FALSE(GtProjectAnalyzer(project).projectStateErrors().isEmpty());
    ASSERT_TRUE(gtDataModel->saveProject(project));
    saved = readStateFile(root, manifest);
    EXPECT_TRUE(saved.contains("<PROJECTFILES>"));
    EXPECT_TRUE(saved.contains("name=\"module-state\""));
    EXPECT_FALSE(saved.contains("PROJECT-STATE"));

    GtProjectProvider provider(project);
    std::unique_ptr<GtProject> duplicate(
        provider.duplicateProject(QStringLiteral("Opaque Copy"),
                                  gtTestHelper->newTempDir().absolutePath()));
    EXPECT_EQ(duplicate, nullptr);
}

TEST_F(ProjectLifecycleTest, duplicatePreservesTaskUuids)
{
    GtProject* source = createProject(QStringLiteral("Task Source Project"));
    ASSERT_NE(source, nullptr);
    ASSERT_TRUE(gtDataModel->newProject(source, true));

    auto* taskFactory = gtProcessFactory->taskFactory();
    ASSERT_TRUE(taskFactory->registerClass(ProjectUuidTask::staticMetaObject,
                                           QStringLiteral("Core")));
    ASSERT_TRUE(gtObjectFactory->registerClass(
        ProjectUuidTask::staticMetaObject, QStringLiteral("Core")));
    const bool registeredLinkObject = !gtObjectFactory->knownClass(
        ProjectUuidLinkObject::staticMetaObject.className());
    if (registeredLinkObject)
    {
        ASSERT_TRUE(gtObjectFactory->registerClass(
            ProjectUuidLinkObject::staticMetaObject, QStringLiteral("Core")));
    }

    auto* processData = source->processData();
    ASSERT_NE(processData, nullptr);
    auto* projectTarget = new GtLabel(QStringLiteral("Project Target"));
    ASSERT_TRUE(source->labelData()->addLabel(projectTarget));
    const QString projectTargetUuid = projectTarget->uuid();

    auto* taskGroup = processData->createNewTaskGroup(
        QStringLiteral("Uuid Test Group"), GtTaskGroup::USER);
    ASSERT_NE(taskGroup, nullptr);
    auto* task = new ProjectUuidTask;
    task->setFactory(taskFactory);
    task->setObjectName(QStringLiteral("Uuid Test Task"));
    task->link()->setVal(projectTargetUuid);
    auto* target = new ProjectUuidLinkObject;
    target->setObjectName(QStringLiteral("Task Target"));
    auto* linkedObject = new ProjectUuidLinkObject;
    linkedObject->setObjectName(QStringLiteral("Task Linked Object"));
    linkedObject->link()->setVal(target->uuid());
    linkedObject->value()->setVal(42);
    ASSERT_TRUE(task->appendChild(target));
    ASSERT_TRUE(task->appendChild(linkedObject));
    auto* connection = new GtPropertyConnection;
    connection->setSourceUuid(linkedObject->uuid());
    connection->setTargetUuid(target->uuid());
    connection->setSourceProp(QStringLiteral("value"));
    connection->setTargetProp(QStringLiteral("value"));
    ASSERT_TRUE(task->appendChild(connection));
    connection->makeConnection();
    ASSERT_TRUE(connection->isConnected());
    const QString targetUuid = target->uuid();
    const QString linkedObjectUuid = linkedObject->uuid();
    const QString connectionUuid = connection->uuid();
    ASSERT_TRUE(taskGroup->appendChild(task));
    const QString taskUuid = task->uuid();
    ASSERT_EQ(task->link()->linkedObject(), projectTarget);

    ASSERT_TRUE(gtDataModel->saveProject(source));

    GtProjectProvider provider(source);
    const QString duplicatePath = gtTestHelper->newTempDir().absolutePath();
    std::unique_ptr<GtProject> duplicate(provider.duplicateProject(
        QStringLiteral("Task Duplicate Project"), duplicatePath));
    ASSERT_NE(duplicate, nullptr);
    EXPECT_EQ(task->uuid(), taskUuid);
    EXPECT_EQ(taskGroup->findDirectChild<ProjectUuidTask*>(
                  QStringLiteral("Uuid Test Task")),
              task);
    EXPECT_EQ(linkedObject->link()->linkedObject(task), target);

    ASSERT_TRUE(gtDataModel->closeProject(source));
    GtProject* duplicateProject = duplicate.release();
    ASSERT_TRUE(gtDataModel->newProject(duplicateProject, false));
    ASSERT_TRUE(gtDataModel->openProject(duplicateProject));
    EXPECT_EQ(duplicateProject->objectName(),
              QStringLiteral("Task Duplicate Project"));
    EXPECT_EQ(duplicateProject->path(), duplicatePath);

    auto* reopenedGroup =
        duplicateProject->processData()->findChild<GtTaskGroup*>(
            QStringLiteral("Uuid Test Group"));
    ASSERT_NE(reopenedGroup, nullptr);
    auto* reopenedTask = reopenedGroup->findDirectChild<ProjectUuidTask*>(
        QStringLiteral("Uuid Test Task"));
    ASSERT_NE(reopenedTask, nullptr);
    EXPECT_EQ(reopenedTask->uuid(), taskUuid);
    auto* reopenedTarget =
        reopenedTask->findDirectChild<ProjectUuidLinkObject*>(
            QStringLiteral("Task Target"));
    auto* reopenedLinkedObject =
        reopenedTask->findDirectChild<ProjectUuidLinkObject*>(
            QStringLiteral("Task Linked Object"));
    ASSERT_NE(reopenedTarget, nullptr);
    ASSERT_NE(reopenedLinkedObject, nullptr);
    EXPECT_EQ(reopenedTarget->uuid(), targetUuid);
    EXPECT_EQ(reopenedLinkedObject->uuid(), linkedObjectUuid);
    EXPECT_EQ(reopenedLinkedObject->link()->linkedObject(reopenedTask),
              reopenedTarget);
    auto* reopenedProjectTarget =
        duplicateProject->labelData()->findDirectChild<GtLabel*>(
            QStringLiteral("Project Target"));
    ASSERT_NE(reopenedProjectTarget, nullptr);
    EXPECT_EQ(reopenedProjectTarget->uuid(), projectTargetUuid);
    EXPECT_EQ(reopenedTask->link()->linkedObject(), reopenedProjectTarget);
    EXPECT_EQ(reopenedProjectTarget->parent(), duplicateProject->labelData());

    auto* reopenedConnection = qobject_cast<GtPropertyConnection*>(
        reopenedTask->getObjectByUuid(connectionUuid));
    ASSERT_NE(reopenedConnection, nullptr);
    EXPECT_EQ(reopenedConnection->sourceUuid(), linkedObjectUuid);
    EXPECT_EQ(reopenedConnection->targetUuid(), targetUuid);
    reopenedConnection->makeConnection();
    EXPECT_TRUE(reopenedConnection->isConnected());

    ASSERT_TRUE(gtDataModel->closeProject(duplicateProject));
    ASSERT_TRUE(gtDataModel->openProject(source));
    EXPECT_EQ(source->objectName(), QStringLiteral("Task Source Project"));
    auto* reopenedSourceTask =
        source->processData()->findChild<ProjectUuidTask*>(
            QStringLiteral("Uuid Test Task"));
    ASSERT_NE(reopenedSourceTask, nullptr);
    auto* reopenedSourceTarget = source->labelData()->findDirectChild<GtLabel*>(
        QStringLiteral("Project Target"));
    ASSERT_NE(reopenedSourceTarget, nullptr);
    EXPECT_EQ(reopenedSourceTask->link()->linkedObject(), reopenedSourceTarget);
    auto* reopenedSourceConnection = qobject_cast<GtPropertyConnection*>(
        reopenedSourceTask->getObjectByUuid(connectionUuid));
    ASSERT_NE(reopenedSourceConnection, nullptr);
    reopenedSourceConnection->makeConnection();
    EXPECT_TRUE(reopenedSourceConnection->isConnected());

    EXPECT_TRUE(
        gtObjectFactory->unregisterClass(ProjectUuidTask::staticMetaObject));
    EXPECT_TRUE(
        taskFactory->unregisterClass(ProjectUuidTask::staticMetaObject));
    if (registeredLinkObject)
    {
        EXPECT_TRUE(gtObjectFactory->unregisterClass(
            ProjectUuidLinkObject::staticMetaObject));
    }
}

#include "test_gt_coredatamodel.moc"

// Keep the real identity proxy's notification handling while avoiding GUI
// decoration services in this QCoreApplication test runner.
class LifecycleStyledModel : public GtStyledModel
{
public:
    QVariant data(const QModelIndex& index, int role) const override
    {
        return QIdentityProxyModel::data(index, role);
    }
};

TEST_F(ProjectLifecycleTest, explorerRejectsDescendantsOfHiddenProcessData)
{
    auto* first = createProject(QStringLiteral("Hidden Process Project"));
    auto* second =
        createProject(QStringLiteral("Other Hidden Process Project"));
    ASSERT_TRUE(gtDataModel->newProject(first, false));
    ASSERT_TRUE(gtDataModel->newProject(second, false));
    ASSERT_TRUE(gtDataModel->openProject(first));
    ASSERT_NE(first->processData(), nullptr);
    ASSERT_TRUE(first->processData()->isUserHidden());
    auto* taskGroup = first->processData()->taskGroup();
    ASSERT_NE(taskGroup, nullptr);

    LifecycleStyledModel styled;
    styled.setSourceModel(gtDataModel);
    GtExplorerModel explorer;
    explorer.setSourceModel(&styled);
    EXPECT_FALSE(explorer.mapFromSource(QModelIndex{}).isValid());
    const auto projectIndex = gtDataModel->indexFromObject(first);
    ASSERT_TRUE(projectIndex.isValid());
    // Only indexes from the immediate source model may be mapped.
    EXPECT_FALSE(explorer.mapFromSource(projectIndex).isValid());
    const auto hiddenParent = styled.mapFromSource(
        gtDataModel->indexFromObject(first->processData()));
    ASSERT_FALSE(explorer.mapFromSource(hiddenParent).isValid());
    const auto descendant =
        styled.mapFromSource(gtDataModel->indexFromObject(taskGroup));
    // The process dock can select this object before a command resets all
    // views. Restoring that selection in the explorer must not create an
    // index with an invisible parent.
    ASSERT_FALSE(explorer.mapFromSource(descendant).isValid());

    auto* visible = new GtObjectGroup;
    ASSERT_TRUE(gtDataModel->appendChild(visible, first).isValid());
    QPersistentModelIndex visibleIndex(explorer.mapFromSource(
        styled.mapFromSource(gtDataModel->indexFromObject(visible))));
    ASSERT_TRUE(visibleIndex.isValid());
    EXPECT_EQ(explorer.objectFromIndex(visibleIndex), visible);
    for (int i = 0; i < 3; ++i)
    {
        ASSERT_TRUE(gtDataModel->switchProject(second));
        EXPECT_FALSE(visibleIndex.isValid());
        ASSERT_TRUE(gtDataModel->switchProject(first));
    }
}
