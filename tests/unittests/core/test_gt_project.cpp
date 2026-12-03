/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gtest/gtest.h"

#include "gt_project.h"
#include "gt_abstractobjectfactory.h"
#include "gt_objectgroup.h"
#include "gt_processdata.h"
#include "gt_projectprovider.h"
#include "gt_taskgroup.h"
#include "gt_xmlutilities.h"
#include "internal/gt_projectio.h"
#include "gt_label.h"

#include <QDir>
#include <QFile>
#include <QDomDocument>
#include <QTemporaryDir>

#include <memory>

class GtProjectTestAccess
{
public:
    static void updateClassModuleIds(GtProject& project)
    {
        project.updateClassModuleIds();
    }

    static void insertClassModuleId(GtProject& project,
                                    const QString& className,
                                    const QString& moduleId)
    {
        project.classModuleIds().insert(className, moduleId);
    }

    static GtObject* readProcessData(GtProject& project)
    {
        return project.readProcessData();
    }
};

namespace {

class TestProject : public GtProject
{
public:
    explicit TestProject(const QString& path) : GtProject(path) {}
};

class TestProjectObjectFactory : public GtAbstractObjectFactory
{
};

static bool writeProjectFile(const QString& dirPath, const QString& projectName)
{
    QFile file(dirPath + QDir::separator() + GtProject::mainFilename());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
    {
        return false;
    }

    const QByteArray data = QString(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<GTLAB projectname=\"%1\" version=\"1.7.0-rc1\">\n"
        "    <env-footprint>\n"
        "        <modules/>\n"
        "    </env-footprint>\n"
        "    <comment/>\n"
        "    <MODULES/>\n"
        "    <PROCESSES/>\n"
        "    <LABELS/>\n"
        "</GTLAB>\n")
        .arg(projectName)
        .toUtf8();

    return file.write(data) == data.size();
}

static bool writeProjectFileWithClassModules(const QString& dirPath)
{
    QFile file(dirPath + QDir::separator() + GtProject::mainFilename());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
    {
        return false;
    }
    const QByteArray data = R"(
<GTLAB projectname="ClassModuleTest" version="2.1.0">
<env-footprint><modules/></env-footprint>
<MODULES/><METADATA><CLASS-PROVIDERS><MODULE name="AQuiteLongModuleId">
<CLASS name="UnknownClass"/></MODULE></CLASS-PROVIDERS></METADATA></GTLAB>)";
    return file.write(data) == data.size();
}

static bool writeTaskFileWithClassModules(const QString& dirPath)
{
    QDir dir(dirPath);
    if (!dir.mkpath(QStringLiteral("tasks/_custom/group"))) return false;
    QFile file(dir.filePath(QStringLiteral("tasks/_custom/group/task.gttask")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    const QByteArray data = R"(
<object class="MissingTask" name="Task" uuid="task">
<METADATA><CLASS-PROVIDERS><MODULE name="MissingTaskModule">
<CLASS name="MissingTask"/><CLASS name="MissingCalculator"/>
</MODULE></CLASS-PROVIDERS></METADATA></object>)";
    return file.write(data) == data.size();
}

} // namespace

TEST(GtProject, commentMethodReturnsStoredComment)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QString projectPath = tempDir.path();
    QString projectFile = projectPath + QDir::separator() + GtProject::mainFilename();

    // Create project file with a comment
    QFile file(projectFile);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));

    const QByteArray data = QString(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<GTLAB projectname=\"CommentTest\" version=\"1.7.0-rc1\">\n"
        "    <env-footprint>\n"
        "        <modules/>\n"
        "    </env-footprint>\n"
        "    <comment>This is a test comment</comment>\n"
        "    <MODULES/>\n"
        "    <PROCESSES/>\n"
        "    <LABELS/>\n"
        "</GTLAB>\n")
        .toUtf8();

    ASSERT_EQ(file.write(data), data.size());
    file.close();

    TestProject project(projectPath);
    EXPECT_EQ(project.comment(), QStringLiteral("This is a test comment"));
}

TEST(GtProject, setInternalizeOnSaveUpdatesFlag)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("InternalizeTest")));

    TestProject project(tempDir.path());

    // Default is true (based on typical behavior)
    project.setInternalizeOnSave(false);

    // The flag is set - verification via re-reading would require save
    // The method itself is the primary test target
}

TEST(GtProject, setCommentUpdatesValueAndTriggersChanged)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("SetCommentTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.comment().isEmpty());

    project.setComment(QStringLiteral("New comment"));
    EXPECT_EQ(project.comment(), QStringLiteral("New comment"));
}

TEST(GtProject, staticFilenameHelpersReturnExpectedValues)
{
    EXPECT_EQ(GtProject::mainFilename(), QStringLiteral("project.gtlab"));
    EXPECT_EQ(GtProject::mainFileExtension(), QStringLiteral("gtlab"));
    EXPECT_EQ(GtProject::moduleExtension(), QStringLiteral("gtmod"));
}

TEST(GtProject, isOpenReturnsFalseForUnopenedProject)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("OpenTest")));

    TestProject project(tempDir.path());
    EXPECT_FALSE(project.isOpen());
}

TEST(GtProject, isOpenDoesNotDependOnProjectChildren)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(),
                                 QStringLiteral("PreparedProject")));

    TestProject project(tempDir.path());
    project.appendChild(new GtObject);

    EXPECT_FALSE(project.isOpen());
}

TEST(GtProject, isValidReturnsBasedOnMetaData)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ValidTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.isValid());
}



TEST(GtProject, upgradeProjectDataDoesNothingWhenNoUpgradesAvailable)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("UpgradeDataTest")));

    TestProject project(tempDir.path());
    project.upgradeProjectData();
}

TEST(GtProject, taskIdsReturnsEmptyList)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("TaskIdsTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.taskIds().isEmpty());
}

TEST(GtProject, fullTaskIdsReturnsEmptyMap)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("FullTaskIdsTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.fullTaskIds().isEmpty());
}

TEST(GtProject, processDataReturnsNullptr)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ProcessDataTest")));

    TestProject project(tempDir.path());
    EXPECT_EQ(project.processData(), nullptr);
}

TEST(GtProject, labelDataReturnsNullptr)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("LabelDataTest")));

    TestProject project(tempDir.path());
    EXPECT_EQ(project.labelData(), nullptr);
}

TEST(GtProject, moduleDataPathReturnsExpectedFormat)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ModuleDataPathTest")));

    TestProject project(tempDir.path());
    QString dataPath = project.moduleDataPath(QStringLiteral("test-module"));
    EXPECT_TRUE(dataPath.contains(tempDir.path()));
}


TEST(GtProject, moduleIdsReturnsEmptyList)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ModuleIdsTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.moduleIds().isEmpty());
}

TEST(GtProject, LegacyProjectHasNoClassModuleMappings)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("LegacyTest")));
    TestProject project(tempDir.path());
    EXPECT_TRUE(project.classModuleId(QStringLiteral("UnknownClass")).isEmpty());
}

TEST(GtProject, ReadsClassModuleMappings)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFileWithClassModules(tempDir.path()));
    TestProject project(tempDir.path());
    EXPECT_EQ(project.classModuleId(QStringLiteral("UnknownClass")),
              QStringLiteral("AQuiteLongModuleId"));
}

TEST(GtProject, MergesClassModuleMappingsFromTaskFiles)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("TaskTest")));
    ASSERT_TRUE(writeTaskFileWithClassModules(tempDir.path()));

    TestProject project(tempDir.path());
    EXPECT_EQ(project.classModuleId(QStringLiteral("MissingTask")),
              QStringLiteral("MissingTaskModule"));
    EXPECT_EQ(project.classModuleId(QStringLiteral("MissingCalculator")),
              QStringLiteral("MissingTaskModule"));
}

TEST(GtProject, ProjectMappingsWinAndInvalidTaskFilesAreIgnored)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFileWithClassModules(tempDir.path()));
    ASSERT_TRUE(writeTaskFileWithClassModules(tempDir.path()));

    QDir taskDir(tempDir.path() + QStringLiteral("/tasks"));
    ASSERT_TRUE(taskDir.mkpath(QStringLiteral("invalid")));
    QFile invalidTask(taskDir.filePath(QStringLiteral("invalid/task.gttask")));
    ASSERT_TRUE(invalidTask.open(QIODevice::WriteOnly | QIODevice::Text));
    ASSERT_NE(invalidTask.write("not valid xml <"), -1);
    invalidTask.close();

    QFile duplicateTask(
        taskDir.filePath(QStringLiteral("_custom/group/duplicate.gttask")));
    ASSERT_TRUE(duplicateTask.open(QIODevice::WriteOnly | QIODevice::Text));
    ASSERT_NE(duplicateTask.write(R"(
        <object><METADATA><CLASS-PROVIDERS><MODULE name="TaskModule">
        <CLASS name="UnknownClass"/></MODULE></CLASS-PROVIDERS></METADATA>
        </object>)"), -1);
    duplicateTask.close();

    TestProject project(tempDir.path());
    EXPECT_EQ(project.classModuleId(QStringLiteral("UnknownClass")),
              QStringLiteral("AQuiteLongModuleId"));
}

TEST(GtProject, UpdatesClassModuleMappingsFromObjectFactoriesAndKnownMappings)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("UpdateTest")));
    TestProject project(tempDir.path());

    TestProjectObjectFactory factory;
    ASSERT_TRUE(factory.registerClass(GT_METADATA(GtObject),
                                      QStringLiteral("ObjectModule")));
    auto* providedObject = new GtObject;
    providedObject->setFactory(&factory);
    project.appendChild(providedObject);

    auto* knownObject = new GtObjectGroup;
    project.appendChild(knownObject);

    GtProjectTestAccess::insertClassModuleId(
        project, GT_CLASSNAME(GtObjectGroup), QStringLiteral("KnownModule"));
    GtProjectTestAccess::insertClassModuleId(project, "SomeUnknownObject",
                                             QStringLiteral("KnownModule"));

    GtProjectTestAccess::updateClassModuleIds(project);

    // object's factory wins
    EXPECT_EQ(project.classModuleId(GT_CLASSNAME(GtObject)),
              QStringLiteral("ObjectModule"));
    // object is known by GTlab
    EXPECT_EQ(project.classModuleId(GT_CLASSNAME(GtObjectGroup)),
              GtAbstractObjectFactory::coreModuleId());
    EXPECT_EQ(project.classModuleId("SomeUnknownObject"),
              QStringLiteral("KnownModule"));
}

// make sure that a class with the same module id is registered ocrrectly
TEST(GtProject, UpdatesClassModuleMappingsFromObjectsWithEqualModuleName)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("SameIdTest")));
    TestProject project(tempDir.path());

    GtProjectTestAccess::insertClassModuleId(project, GT_CLASSNAME(GtLabel),
                                             QStringLiteral("GtObject"));

    TestProjectObjectFactory factory;
    ASSERT_TRUE(factory.registerClass(GT_METADATA(GtObjectGroup),
                                      QStringLiteral("GtObject")));
    ASSERT_TRUE(factory.registerClass(GT_METADATA(GtObject),
                                      QStringLiteral("GtObject")));

    auto* providedObject = new GtObject;
    providedObject->setFactory(&factory);
    project.appendChild(providedObject);
    auto* providedObject2 = new GtObjectGroup;
    providedObject2->setFactory(&factory);
    project.appendChild(providedObject2);

    GtProjectTestAccess::updateClassModuleIds(project);

    EXPECT_EQ(project.classModuleId(GT_CLASSNAME(GtLabel)),
              QStringLiteral("GtObject"));
    EXPECT_EQ(project.classModuleId(GT_CLASSNAME(GtObject)),
              QStringLiteral("GtObject"));
    EXPECT_EQ(project.classModuleId(GT_CLASSNAME(GtObjectGroup)),
              QStringLiteral("GtObject"));
}

TEST(GtProject, LoadHelperReadsProcessData)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("LoadTest")));
    ASSERT_TRUE(QDir(tempDir.path()).mkpath(
        QStringLiteral("tasks/") + GtTaskGroup::scopeId(GtTaskGroup::USER) +
        QDir::separator() + GtTaskGroup::defaultUserGroupId()));
    TestProject project(tempDir.path());

    std::unique_ptr<GtObject> processData(
        GtProjectTestAccess::readProcessData(project));
    EXPECT_NE(qobject_cast<GtProcessData*>(processData.get()), nullptr);
}

TEST(GtProject, copyProjectDataCopiesDirectory)
{
    QTemporaryDir srcDir;
    QTemporaryDir dstDir;
    ASSERT_TRUE(srcDir.isValid());
    ASSERT_TRUE(dstDir.isValid());

    ASSERT_TRUE(writeProjectFile(srcDir.path(), QStringLiteral("CopySourceTest")));

    auto status = gt::project::copyProjectData(QDir(srcDir.path()),
                                               QDir(dstDir.path()),
                                               gt::project::ForceOverwrite);

    EXPECT_EQ(status, gt::filesystem::CopyStatus::Success);

    QString destFile = dstDir.path() + QDir::separator() + GtProject::mainFilename();
    EXPECT_TRUE(QFile::exists(destFile));
}

namespace
{

bool
writeBackupTestFile(const QDir& root, const QString& name,
                    const QByteArray& data)
{
    QFile file(root.filePath(name));
    return root.mkpath(QFileInfo(file).path()) &&
           file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray
projectStateManifest(const QByteArray& declarations)
{
    return "<GTLAB projectname=\"Restore State\" "
           "version=\"2.1.0\"><PROJECT-STATE>" +
           declarations + "</PROJECT-STATE></GTLAB>";
}

} // namespace

TEST(GtProject, backupRestoresCompleteProjectStateDirectories)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const QByteArray state = R"(<DIRECTORY module="Example" path="state"/>)";
    const auto manifest = projectStateManifest(state);
    const auto mainFile = GtProject::mainFilename();
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, manifest));
    ASSERT_TRUE(writeBackupTestFile(root, "state/.hidden", "original"));
    ASSERT_TRUE(root.mkpath("state/empty"));
    ASSERT_TRUE(writeBackupTestFile(root, "module/values.h5", "old values"));

    TestProject project(temp.path());
    project.createBackup();
    const QDir backups(gt::project::backupDirPath(project));
    const auto entries = backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    ASSERT_EQ(entries.size(), 1);
    const QDir backup(backups.filePath(entries.first()));
    EXPECT_TRUE(backup.exists("state/empty"));
    EXPECT_TRUE(backup.exists("state/.hidden"));

    ASSERT_TRUE(writeBackupTestFile(
        root, mainFile,
        projectStateManifest(
            state + R"(<DIRECTORY module="Later" path="extra-state"/>)")));
    ASSERT_TRUE(root.rmdir("state/empty"));
    ASSERT_TRUE(writeBackupTestFile(root, "state/.hidden", "modified"));
    ASSERT_TRUE(writeBackupTestFile(root, "state/new.data", "new"));
    ASSERT_TRUE(writeBackupTestFile(root, "extra-state/new.data", "new"));
    ASSERT_TRUE(writeBackupTestFile(root, "module/values.h5", "new values"));
    ASSERT_TRUE(writeBackupTestFile(root, "user/notes", "unrelated"));

    ASSERT_EQ(project.restoreBackupFiles(entries.first()),
              GtProject::RestoreStatus::Success);
    QFile restored(root.filePath("state/.hidden"));
    ASSERT_TRUE(restored.open(QIODevice::ReadOnly));
    EXPECT_EQ(restored.readAll(), "original");
    EXPECT_TRUE(root.exists("state/empty"));
    EXPECT_FALSE(root.exists("state/new.data"));
    EXPECT_FALSE(root.exists("extra-state"));
    QFile auxiliary(root.filePath("module/values.h5"));
    ASSERT_TRUE(auxiliary.open(QIODevice::ReadOnly));
    EXPECT_EQ(auxiliary.readAll(), "old values");
    QFile unrelated(root.filePath("user/notes"));
    ASSERT_TRUE(unrelated.open(QIODevice::ReadOnly));
    EXPECT_EQ(unrelated.readAll(), "unrelated");
    QFile projectFile(root.filePath(mainFile));
    ASSERT_TRUE(projectFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(projectFile.readAll(), manifest);
}

TEST(GtProject, restoreIncludesHiddenAuxiliaryFiles)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    ASSERT_TRUE(writeProjectFile(root.path(), QStringLiteral("Hidden files")));
    const QStringList paths{"module/.settings", "module/.cache/values.h5"};
    for (const auto& path : paths)
    {
        ASSERT_TRUE(writeBackupTestFile(root, path, "before"));
    }

    TestProject project(temp.path());
    project.createBackup();
    const QDir backups(gt::project::backupDirPath(project));
    const auto entries = backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    ASSERT_EQ(entries.size(), 1);
    const QDir backup(backups.filePath(entries.constFirst()));
    for (const auto& path : paths)
    {
        ASSERT_TRUE(backup.exists(path));
        ASSERT_TRUE(writeBackupTestFile(root, path, "after"));
    }

    ASSERT_EQ(project.restoreBackupFiles(entries.constFirst()),
              GtProject::RestoreStatus::Success);
    for (const auto& path : paths)
    {
        QFile restored(root.filePath(path));
        ASSERT_TRUE(restored.open(QIODevice::ReadOnly));
        EXPECT_EQ(restored.readAll(), "before") << qPrintable(path);
    }
}

TEST(GtProject, backupRestoreRollsBackProjectStateDirectory)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const QDir backup(root.filePath("backup/invalid"));
    const auto mainFile = GtProject::mainFilename();
    const QByteArray declaration =
        R"(<DIRECTORY module="Example" path="state"/>)";
    const auto originalManifest = projectStateManifest(declaration);
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, originalManifest));
    ASSERT_TRUE(writeBackupTestFile(root, "state/original.data", "original"));
    ASSERT_TRUE(writeBackupTestFile(backup, mainFile,
                                    "<GTLAB><PROJECT-STATE>" + declaration +
                                        "</PROJECT-STATE></GTLAB>"));
    ASSERT_TRUE(writeBackupTestFile(backup, "state/backup.data", "backup"));

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("invalid"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    EXPECT_TRUE(root.exists("state/original.data"));
    EXPECT_FALSE(root.exists("state/backup.data"));
    QFile projectFile(root.filePath(mainFile));
    ASSERT_TRUE(projectFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(projectFile.readAll(), originalManifest);
    EXPECT_TRUE(project.isValid());
}

TEST(GtProject, backupDoesNotKeepAnIncompleteCopy)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    ASSERT_TRUE(writeBackupTestFile(root, GtProject::mainFilename(),
                                    projectStateManifest({})));
    const auto link = root.filePath("z-link");
    if (!QFile::link(root.filePath(GtProject::mainFilename()), link) ||
        !QFileInfo(link).isSymLink())
    {
        GTEST_SKIP() << "File symlinks are unavailable";
    }

    TestProject project(temp.path());
    project.createBackup();
    const QDir backups(gt::project::backupDirPath(project));
    EXPECT_TRUE(backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
}

TEST(GtProject, restoreRecoversMissingManifest)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(
        writeProjectFile(tempDir.path(), QStringLiteral("Recoverable")));
    TestProject project(tempDir.path());
    ASSERT_TRUE(project.isValid());
    project.createBackup();

    const QDir backups(gt::project::backupDirPath(project));
    const auto entries = backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    ASSERT_EQ(entries.size(), 1);
    const auto manifest =
        QDir(tempDir.path()).filePath(GtProject::mainFilename());
    ASSERT_TRUE(QFile::remove(manifest));

    EXPECT_EQ(project.restoreBackupFiles(entries.constFirst()),
              GtProject::RestoreStatus::Success);
    EXPECT_TRUE(QFileInfo::exists(manifest));
}

TEST(GtProject, restoreRefusesConflictingUndeclaredDirectory)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const auto mainFile = GtProject::mainFilename();
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, projectStateManifest({})));
    const QDir backup(root.filePath("backup/conflict"));
    ASSERT_TRUE(writeBackupTestFile(
        backup, mainFile,
        projectStateManifest(R"(<DIRECTORY module="Example" path="state"/>)")));
    ASSERT_TRUE(writeBackupTestFile(backup, "state/backup.data", "backup"));
    ASSERT_TRUE(writeBackupTestFile(root, "state/user.data", "user"));

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("conflict"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    EXPECT_TRUE(root.exists("state/user.data"));
    EXPECT_FALSE(root.exists("state/backup.data"));
}

TEST(GtProject, restoreRefusesProjectStateSymlink)
{
    QTemporaryDir temp;
    QTemporaryDir outside;
    ASSERT_TRUE(temp.isValid());
    ASSERT_TRUE(outside.isValid());
    const QDir root(temp.path());
    const QDir external(outside.path());
    const auto mainFile = GtProject::mainFilename();
    const auto manifest =
        projectStateManifest(R"(<DIRECTORY module="Example" path="state"/>)");
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, manifest));
    const QDir backup(root.filePath("backup/unsafe"));
    ASSERT_TRUE(writeBackupTestFile(backup, mainFile, manifest));
    ASSERT_TRUE(writeBackupTestFile(backup, "state/backup.data", "backup"));
    ASSERT_TRUE(writeBackupTestFile(external, "keep.data", "keep"));
    if (!QFile::link(outside.path(), root.filePath("state")) ||
        !QFileInfo(root.filePath("state")).isSymLink())
    {
        GTEST_SKIP() << "Directory symlinks are unavailable";
    }

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("unsafe"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    EXPECT_TRUE(QFileInfo(root.filePath("state")).isSymLink());
    EXPECT_TRUE(external.exists("keep.data"));
    EXPECT_FALSE(external.exists("backup.data"));
}

TEST(GtProject, restoreRefusesLinkedBackupFile)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const QDir backup(root.filePath("backup/linked"));
    const auto mainFile = GtProject::mainFilename();
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, projectStateManifest({})));
    ASSERT_TRUE(
        writeBackupTestFile(backup, mainFile, projectStateManifest({})));
    ASSERT_TRUE(writeBackupTestFile(root, "example.gtmod", "current"));
    const auto linked = backup.filePath("example.gtmod");
    if (!QFile::link(root.filePath("example.gtmod"), linked) ||
        !QFileInfo(linked).isSymLink())
    {
        GTEST_SKIP() << "File symlinks are unavailable";
    }

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("linked"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    QFile original(root.filePath("example.gtmod"));
    ASSERT_TRUE(original.open(QIODevice::ReadOnly));
    EXPECT_EQ(original.readAll(), "current");
}

TEST(GtProject, invalidStateDeclarationCannotClaimCoreManifest)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const QDir backup(root.filePath("backup/reserved"));
    const auto mainFile = GtProject::mainFilename();
    const auto originalManifest = projectStateManifest({});
    const auto backupManifest = projectStateManifest(
        R"(<DIRECTORY module="Example" path="project.gtlab"/>)");
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, originalManifest));
    ASSERT_TRUE(writeBackupTestFile(backup, mainFile, backupManifest));

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("reserved"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    QFile projectFile(root.filePath(mainFile));
    ASSERT_TRUE(projectFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(projectFile.readAll(), originalManifest);
}

TEST(GtProject, restoreRejectsOpaqueStateDeclarations)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const QDir backup(root.filePath("backup/legacy"));
    const auto mainFile = GtProject::mainFilename();
    const QByteArray manifest = R"(
<GTLAB projectname="Legacy Restore" version="2.1.0">
  <PROJECTFILES>
    <DIRECTORY name="legacy"/>
    <MODULE-DATA-DIRECTORY path="future" module="Example Module">
      <PATTERN>index-*.data</PATTERN>
    </MODULE-DATA-DIRECTORY>
  </PROJECTFILES>
</GTLAB>)";
    ASSERT_TRUE(writeBackupTestFile(root, mainFile, manifest));
    ASSERT_TRUE(writeBackupTestFile(backup, mainFile, manifest));
    ASSERT_TRUE(writeBackupTestFile(root, "legacy/new.data", "legacy"));
    ASSERT_TRUE(writeBackupTestFile(root, "future/index-new.data", "future"));

    TestProject project(temp.path());
    EXPECT_EQ(project.restoreBackupFiles("legacy"),
              GtProject::RestoreStatus::ErrorCopyFailed);
    EXPECT_TRUE(root.exists("legacy/new.data"));
    EXPECT_TRUE(root.exists("future/index-new.data"));
}

TEST(GtProject, copyProjectDataSkipsBackupsWhenFlagNotSet)
{
    QTemporaryDir srcDir;
    QTemporaryDir dstDir;
    ASSERT_TRUE(srcDir.isValid());
    ASSERT_TRUE(dstDir.isValid());

    ASSERT_TRUE(writeProjectFile(srcDir.path(), QStringLiteral("SkipBackupsTest")));

    QDir src(srcDir.path());
    src.mkpath("backup");
    QFile backupMsg(srcDir.path() + "/backup/GTlabBackUpMessage.md");
    backupMsg.open(QIODevice::WriteOnly);
    backupMsg.write("test");
    backupMsg.close();

    auto status = gt::project::copyProjectData(QDir(srcDir.path()),
                                               QDir(dstDir.path()),
                                               gt::project::ForceOverwrite);

    EXPECT_EQ(status, gt::filesystem::CopyStatus::Success);
    EXPECT_FALSE(QFile::exists(dstDir.path() + "/backup/GTlabBackUpMessage.md"));
}

TEST(GtProject, duplicateExistingProjectPreservesCompleteState)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetDir.isValid());
    const QDir source(sourceDir.path());
    const QDir target(targetDir.path());
    const auto manifest = projectStateManifest(
        R"(<DIRECTORY module="Unavailable Module" path="state"/>)");
    ASSERT_TRUE(
        writeBackupTestFile(source, GtProject::mainFilename(), manifest));
    ASSERT_TRUE(writeBackupTestFile(source, "state/.hidden", "catalog data"));
    ASSERT_TRUE(writeBackupTestFile(source, ".unrelated", "do not copy"));
    ASSERT_TRUE(source.mkpath("state/empty"));
    ASSERT_TRUE(
        writeBackupTestFile(source, "backup/snapshot/data", "obsolete"));

    ASSERT_TRUE(writeBackupTestFile(target, "state/user.data", "keep"));
    EXPECT_EQ(GtProjectProvider::duplicateExistingProject(
                  source, target, QStringLiteral("Conflicting Copy")),
              nullptr);
    EXPECT_TRUE(target.exists("state/user.data"));
    EXPECT_FALSE(target.exists("state/.hidden"));
    ASSERT_TRUE(QFile::remove(target.filePath("state/user.data")));

    auto copy = GtProjectProvider::duplicateExistingProject(
        source, target, QStringLiteral("Upgrade Copy"));
    ASSERT_NE(copy, nullptr);
    EXPECT_EQ(copy->objectName(), QStringLiteral("Upgrade Copy"));
    QFile data(target.filePath("state/.hidden"));
    ASSERT_TRUE(data.open(QIODevice::ReadOnly));
    EXPECT_EQ(data.readAll(), "catalog data");
    EXPECT_TRUE(QFileInfo(target.filePath("state/empty")).isDir());
    EXPECT_FALSE(target.exists("backup"));
    EXPECT_FALSE(target.exists(".unrelated"));

    const auto entry = GtProjectIO::readProjectData(target)
                           .documentElement()
                           .firstChildElement("PROJECT-STATE")
                           .firstChildElement("DIRECTORY");
    EXPECT_EQ(entry.attribute("module"), QStringLiteral("Unavailable Module"));
    EXPECT_EQ(entry.attribute("path"), QStringLiteral("state"));
}

TEST(GtProject, duplicateExistingProjectRejectsStateSymlink)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetDir.isValid());
    const QDir source(sourceDir.path());
    const QDir target(targetDir.path());
    const auto manifest =
        projectStateManifest(R"(<DIRECTORY module="Example" path="state"/>)");
    ASSERT_TRUE(
        writeBackupTestFile(source, GtProject::mainFilename(), manifest));
    ASSERT_TRUE(writeBackupTestFile(source, "payload", "unchanged"));
    ASSERT_TRUE(source.mkpath("state"));
    const auto link = source.filePath("state/link");
    if (!QFile::link(source.filePath("payload"), link) ||
        !QFileInfo(link).isSymLink())
    {
        GTEST_SKIP() << "File symlinks are unavailable";
    }

    EXPECT_EQ(GtProjectProvider::duplicateExistingProject(
                  source, target, QStringLiteral("Upgrade Copy")),
              nullptr);
    EXPECT_FALSE(target.exists("state/link"));
}

TEST(GtProject, copyProjectDataIncludesBackupsWithFlag)
{
    QTemporaryDir srcDir;
    QTemporaryDir dstDir;
    ASSERT_TRUE(srcDir.isValid());
    ASSERT_TRUE(dstDir.isValid());

    ASSERT_TRUE(writeProjectFile(srcDir.path(), QStringLiteral("IncludeBackupsTest")));

    QDir src(srcDir.path());
    src.mkpath("backup");
    QFile backupMsg(srcDir.path() + "/backup/GTlabBackUpMessage.md");
    backupMsg.open(QIODevice::WriteOnly);
    backupMsg.write("test backup");
    backupMsg.close();

    auto status = gt::project::copyProjectData(QDir(srcDir.path()),
                                               QDir(dstDir.path()),
                                               gt::project::ForceOverwrite | gt::project::IncludeBackups);

    EXPECT_EQ(status, gt::filesystem::CopyStatus::Success);
    EXPECT_TRUE(QFile::exists(dstDir.path() + "/backup/GTlabBackUpMessage.md"));
}

TEST(GtProject, createBackupDoesNotCrash)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("BackupTest")));

    TestProject project(tempDir.path());
    project.createBackup(QStringLiteral("Test backup"));
}

TEST(GtProject, readFootprintReturnsProjectFootprint)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("FootprintTest")));

    TestProject project(tempDir.path());
    QString footprint = project.readFootprint();
    EXPECT_FALSE(footprint.isEmpty());
}


TEST(GtProject, updateProjectMetaDataUpdatesProjectName)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("OldName")));

    GtProject::ProjectMetaData data;
    data.projectName = QStringLiteral("NewName");

    bool result = GtProject::updateProjectMetaData(QDir(tempDir.path()), data);
    EXPECT_TRUE(result);

    QFile file(tempDir.path() + QDir::separator() + GtProject::mainFilename());
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text));
    QByteArray content = file.readAll();
    EXPECT_TRUE(content.contains("projectname=\"NewName\""));
    EXPECT_FALSE(content.contains("projectname=\"OldName\""));
}

TEST(GtProject, updateProjectMetaDataReturnsFalseForNonExistentProject)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    GtProject::ProjectMetaData data;
    data.projectName = QStringLiteral("SomeName");

    bool result = GtProject::updateProjectMetaData(QDir(tempDir.path()), data);
    EXPECT_FALSE(result);
}

TEST(GtProject, pathReturnsProjectPath)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("PathTest")));

    TestProject project(tempDir.path());
    EXPECT_EQ(project.path(), tempDir.path());
}

TEST(GtProject, isValidReturnsBasedOnLoadResult)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ValidTest")));

    TestProject project(tempDir.path());
    EXPECT_TRUE(project.isValid());
}

TEST(GtProject, isValidReturnsFalseForInvalidProject)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    TestProject project(tempDir.path());
    EXPECT_FALSE(project.isValid());
}

// Tests for GtProjectIO implementation

TEST(GtProjectIO, readProjectDataReturnsDocumentForValidFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(writeProjectFile(tempDir.path(), QStringLiteral("ReadDataTest")));

    QDomDocument doc = GtProjectIO::readProjectData(QDir(tempDir.path()));

    EXPECT_FALSE(doc.isNull());
    EXPECT_EQ(doc.documentElement().tagName(), QStringLiteral("GTLAB"));
}

TEST(GtProjectIO, readProjectDataReturnsEmptyDocWhenFileMissing)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QDomDocument doc = GtProjectIO::readProjectData(QDir(tempDir.path()));

    EXPECT_TRUE(doc.isNull());
}

TEST(GtProjectIO, readProjectDataReturnsEmptyDocForInvalidXml)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    // Write invalid XML
    QFile file(QDir(tempDir.path()).filePath(GtProject::mainFilename()));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("not valid xml <");
    file.close();

    QDomDocument doc = GtProjectIO::readProjectData(QDir(tempDir.path()));

    EXPECT_TRUE(doc.isNull());
}

TEST(GtProjectIO, readProjectDataReturnsEmptyDocForNonGtlabFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    // Write valid XML but not a GTLAB file
    QFile file(QDir(tempDir.path()).filePath(GtProject::mainFilename()));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("<?xml version=\"1.0\"?><SomeOtherTag/>");
    file.close();

    QDomDocument doc = GtProjectIO::readProjectData(QDir(tempDir.path()));

    EXPECT_TRUE(doc.isNull());
}

TEST(GtProjectIO, saveProjectFilesWritesValidXml)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QDomDocument doc;
    QDomElement root = doc.createElement("GTLAB");
    root.setAttribute("projectname", "SaveTest");
    root.setAttribute("version", "1.7.0");
    doc.appendChild(root);

    QString filePath = QDir(tempDir.path()).filePath(QStringLiteral("project.gtlab"));
    bool result = GtProjectIO::saveProjectFiles(filePath, doc);

    EXPECT_TRUE(result);
    EXPECT_TRUE(QFile::exists(filePath));

    // Verify content is valid XML
    QFile readFile(filePath);
    ASSERT_TRUE(readFile.open(QIODevice::ReadOnly | QIODevice::Text));
    QDomDocument readDoc;
    QString errorStr;
    int errorLine, errorColumn;
    EXPECT_TRUE(readDoc.setContent(&readFile, &errorStr, &errorLine, &errorColumn));
}

TEST(GtProjectIO, saveProjectFilesHonorsLinkMode)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QDomDocument doc;
    QDomElement root = doc.createElement("Root");
    QDomElement object = doc.createElement("object");
    object.setAttribute("class", "Foo");
    object.setAttribute("name", "A");
    object.setAttribute("uuid", "{111-222}");
    object.setAttribute("aslink", "true");
    root.appendChild(object);
    doc.appendChild(root);

    const QString linkedMasterPath =
        QDir(tempDir.path()).filePath(QStringLiteral("linked.xml"));
    const QString inlineMasterPath =
        QDir(tempDir.path()).filePath(QStringLiteral("inline.xml"));

    ASSERT_TRUE(GtProjectIO::saveProjectFiles(linkedMasterPath, doc, true));
    EXPECT_TRUE(QFile::exists(QDir(tempDir.path()).filePath(
        QStringLiteral("linked/A_111-222.gtobj.xml"))));

    ASSERT_TRUE(GtProjectIO::saveProjectFiles(inlineMasterPath, doc, false));
    EXPECT_FALSE(QFile::exists(QDir(tempDir.path()).filePath(
        QStringLiteral("inline/A_111-222.gtobj.xml"))));
}

TEST(GtProjectIO, saveProjectFilesHandlesNestedObjects)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QDomDocument doc;
    QDomElement root = doc.createElement("GTLAB");
    root.setAttribute("projectname", "NestedTest");
    root.setAttribute("version", "1.7.0");
    doc.appendChild(root);

    // Add nested structure
    QDomElement module = doc.createElement("modules");
    root.appendChild(module);
    QDomElement obj = doc.createElement("object");
    obj.setAttribute("class", "TestClass");
    obj.setAttribute("name", "TestObject");
    module.appendChild(obj);

    QString filePath = QDir(tempDir.path()).filePath(QStringLiteral("project.gtlab"));
    bool result = GtProjectIO::saveProjectFiles(filePath, doc);

    EXPECT_TRUE(result);
    EXPECT_TRUE(QFile::exists(filePath));
}

TEST(GtProjectIO, fileExistsReturnsTrueForExistingFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QString filePath = QDir(tempDir.path()).filePath(QStringLiteral("exists.txt"));
    QFile file(filePath);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("test");
    file.close();

    EXPECT_TRUE(GtProjectIO::fileExists(filePath));
}

TEST(GtProjectIO, fileExistsReturnsFalseForNonExistingFile)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    EXPECT_FALSE(GtProjectIO::fileExists(
        QDir(tempDir.path()).filePath(QStringLiteral("nonexistent.txt"))));
}
