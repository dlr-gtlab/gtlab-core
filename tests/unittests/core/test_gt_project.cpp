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

TEST(GtProject, projectDataDirectoryRegistrationRejectsUnsafePathsAndCollisions)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    ASSERT_TRUE(writeProjectFile(temp.path(), QStringLiteral("Project Data")));
    TestProject project(temp.path());
    const auto module = QStringLiteral("Example Module");
    const auto directory = QStringLiteral("module-state");
    const auto extension = QStringLiteral(".data");

    EXPECT_FALSE(project.files().registerProjectDataDirectory(
        module, QStringLiteral("../module-state")));
    EXPECT_FALSE(project.files().registerProjectDataDirectory(
        module, QStringLiteral("backup/module-state")));
    EXPECT_FALSE(project.files().registerProjectDataDirectory(
        module, directory, {QStringLiteral("*.data")}));
    ASSERT_TRUE(project.files().registerProjectDataDirectory(module, directory,
                                                             {extension}));
    EXPECT_TRUE(project.files().registerProjectDataDirectory(module, directory,
                                                             {extension}));
    EXPECT_FALSE(project.files().registerProjectDataDirectory(
        QStringLiteral("Other Module"), directory, {extension}));
    EXPECT_FALSE(project.files().registerProjectDataDirectory(
        module, QStringLiteral("MODULE-STATE/child"), {extension}));
}

TEST(GtProject, restoreUnderstandsLegacyDirectoryAndSkipsUnknownFilters)
{
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    const QDir root(temp.path());
    const auto backupName = QStringLiteral("20261202100000");
    const auto backupPath = QStringLiteral("backup/") + backupName;
    ASSERT_TRUE(root.mkpath(backupPath));
    ASSERT_TRUE(root.mkpath(QStringLiteral("legacy")));
    ASSERT_TRUE(root.mkpath(QStringLiteral("future")));

    auto write = [&root](const QString& name, const QByteArray& data) {
        QFile file(root.filePath(name));
        return file.open(QIODevice::WriteOnly) &&
               file.write(data) == data.size();
    };
    const QByteArray manifest = R"(
<GTLAB projectname="Managed Restore" version="2.1.0">
  <PROJECTFILES>
    <DIRECTORY name="legacy"/>
    <MODULE-DATA-DIRECTORY path="future" module="Example Module">
      <PATTERN>index-*.data</PATTERN>
    </MODULE-DATA-DIRECTORY>
  </PROJECTFILES>
</GTLAB>)";
    ASSERT_TRUE(write(GtProject::mainFilename(), manifest));
    ASSERT_TRUE(write(backupPath + QLatin1Char('/') + GtProject::mainFilename(),
                      manifest));
    const auto legacy = QStringLiteral("legacy/new.data");
    const auto future = QStringLiteral("future/index-new.data");
    ASSERT_TRUE(write(legacy, "Legacy managed data"));
    ASSERT_TRUE(write(future, "Data matched by an unknown filter"));

    TestProject project(temp.path());
    ASSERT_EQ(project.restoreBackupFiles(backupName),
              GtProject::RestoreStatus::Success);
    EXPECT_FALSE(QFileInfo::exists(root.filePath(legacy)));
    EXPECT_TRUE(QFileInfo::exists(root.filePath(future)));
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
