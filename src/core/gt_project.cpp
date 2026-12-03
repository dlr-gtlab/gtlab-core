/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 29.07.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_project.h"
#include "gt_coredatamodel.h"
#include "gt_abstractloadinghelper.h"
#include "gt_processdata.h"
#include "gt_projectprovider.h"
#include "gt_task.h"
#include "gt_footprint.h"
#include "gt_projectanalyzer.h"
#include "gt_projectdependencyanalyzer.h"
#include "gt_projectexecutionguard.h"
#include "internal/gt_projectio.h"
#include "internal/gt_projectstateio_p.h"
#include "internal/gt_projectlayout.h"
#include "internal/gt_moduleupgrader.h"

#include "gt_objectfactory.h"
#include "gt_objectmemento.h"
#include "gt_coreapplication.h"
#include "gt_package.h"
#include "gt_labeldata.h"
#include "gt_label.h"
#include "gt_xmlexpr.h"
#include "gt_xmlutilities.h"
#include "gt_versionnumber.h"
#include "gt_externalizedobject.h"
#include "gt_externalizationmanager.h"
#include "gt_qtutilities.h"
#include "gt_filesystem.h"
#include "internal/gt_filesystem_p.h"
#include "gt_finally.h"

#include "gt_logging.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QXmlStreamReader>

#include <algorithm>
#include <cassert>
#include <iterator>
#include <exception>

namespace
{

// Reject empty, relative, or path-like module IDs so "<moduleId>.gtmod"
// always refers to a single file inside the project directory.
bool
isSafeModuleFileName(const QString& moduleId)
{
    const QString trimmed = moduleId.trimmed();
    if (trimmed.isEmpty() || trimmed == QLatin1String(".") ||
        trimmed == QLatin1String(".."))
    {
        return false;
    }

    // Disallow path separators, Windows-invalid filename characters, and
    // ASCII control characters.
    static const QRegularExpression invalidChars(
        QStringLiteral(R"([/\\:<>"|?*\x00-\x1f])"));
    return !moduleId.contains(invalidChars);
}

// Resolve "<moduleId>.<extension>" inside projectDir and reject directories or
// symlinks that escape the project directory.
QString
moduleFilePath(const QDir& projectDir, const QString& moduleId,
               const QString& extension)
{
    if (!isSafeModuleFileName(moduleId)) return {};

    const QFileInfo file(
        projectDir.filePath(moduleId.toLower() + QLatin1Char('.') + extension));
    if (file.isDir()) return {};
    if (file.exists() || file.isSymLink())
    {
        const auto root = projectDir.canonicalPath();
        const auto target = file.canonicalFilePath();
        if (root.isEmpty() || target.isEmpty()) return {};
        const auto relative = QDir(root).relativeFilePath(target);
        if (QDir::isAbsolutePath(relative) ||
            relative == QStringLiteral("..") ||
            relative.startsWith(QStringLiteral("../")))
            return {};
    }
    return file.filePath();
}

// Return the owning module ID for a top-level GtPackage, or empty if the
// package class is not registered as that module's package type.
QString
packageModuleId(const GtPackage& package)
{
    const QString className =
        QString::fromLatin1(package.metaObject()->className());
    const QString id = gtObjectFactory->moduleId(className);
    return gtApp && gtApp->modulePackageId(id) == className ? id : QString{};
}

// Instantiate a fresh, empty GtPackage for `moduleId` via the object factory.
std::unique_ptr<GtPackage>
newPackage(const QString& moduleId)
{
    if (!gtApp) return {};
    return gtObjectFactory->makeObject<GtPackage>(
        gtApp->modulePackageId(moduleId));
}

// Validate a module package root against `moduleId` and its registered
// package class, then instantiate and populate the package from `projectDir`.
std::unique_ptr<GtPackage>
loadPackage(const QString& moduleId, const QDomElement& root,
            const QDir& projectDir)
{
    if (root.tagName() != QLatin1String(gt::xml::S_GTLABMODULE_TAG) ||
        root.attribute(QLatin1String(gt::xml::S_UUID_TAG)).isEmpty())
    {
        return {};
    }

    auto package = newPackage(moduleId);
    if (!package) return {};

    const QString recordedModule =
        root.attribute(QLatin1String(gt::xml::S_MODULE_ATTR));
    const QString recordedClass =
        root.attribute(QLatin1String(gt::xml::S_CLASS_TAG));
    if ((!recordedModule.isEmpty() && recordedModule != moduleId) ||
        (!recordedClass.isEmpty() &&
         recordedClass != QLatin1String(package->metaObject()->className())))
    {
        return {};
    }

    package->setUuid(root.attribute(QLatin1String(gt::xml::S_UUID_TAG)));
    if (!package->readData(root) || !package->readMiscData(projectDir))
        return {};
    return package;
}

// Collect class-to-module mappings stored in saved task files (*.gttask) so
// class provider metadata is preserved even for classes only referenced there.
gt::xml::ClassModuleMap
taskClassModuleIds(const QString& projectPath)
{
    gt::xml::ClassModuleMap result;
    QDirIterator files(
        QDir(projectPath)
            .filePath(QLatin1String(gt::project::detail::tasksDirectory)),
        {QLatin1Char('*') + QLatin1String(gt::project::detail::taskSuffix)},
        QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext())
    {
        QFile file(files.next());
        QDomDocument document;
        if (!gt::xml::readDomDocumentFromFile(file, document, true)) continue;

        const auto mappings =
            gt::xml::readClassModuleMap(document.documentElement());
        gt::insertMissingInto(result, mappings);
    }
    return result;
}

} // namespace

struct GtProject::Impl
{
    explicit Impl(const QString& projectPath) :
        path(projectPath),
        pathProp(QStringLiteral("path"), GtProject::tr("Path"),
                 GtProject::tr("Project path"), projectPath)
    {
    }

    /// Path to project directory on hard drive
    QString path;

    /// True if project data was successfully loaded
    bool valid{false};

    /// True if project data is currently loaded into the data model
    bool isOpen{false};

    /// True if project data upgrades are available
    bool upgradesAvailable{false};

    /// Whether to internalize all external data when saving
    bool internalizeOnSave{false};

    GtProjectSettings projectSettings;
    QList<gt::detail::ProjectStateDirectory> stateDirectories;
    QSet<QString> loadedStateDirectories;
    QSet<QString> startedStateSaves;
    QStringList stateErrors;

    /// Last serialized selection (also used while the project is closed).
    QStringList declaredModuleIds;
    QMap<QString, QList<QDomElement>> moduleDeclarations;

    /// Declarations for which the loader did not produce a package.
    QStringList unresolvedModuleIds;

    /// Backing storage for the reference returned by moduleIds() while open.
    mutable QStringList moduleIdsSnapshot;

    /// Module ids associated with classes used by this project
    QMap<QString, QString> classModuleIds;

    /// Project path property. Only used for visualization in the GUI.
    GtStringProperty pathProp;

    /// User definable comment
    QString comment;
};

GtProject::GtProject(const QString& path) : pimpl(std::make_unique<Impl>(path))
{
    pimpl->valid = loadMetaData();
    pimpl->upgradesAvailable = checkForUpgrades();

    pimpl->pathProp.setReadOnly(true);

    registerProperty(pimpl->pathProp);

    if (gtApp)
    {
        connect(&pimpl->projectSettings, &GtProjectSettings::changed, this,
                []() {
                    if (gtApp->session()) gtApp->session()->save();
                });
    }
}

void
GtProject::setModuleIds(const QStringList& list)
{
    if (!isOpen())
    {
        pimpl->declaredModuleIds = list;
    }
}

const QString
GtProject::mainFilename()
{
    return QStringLiteral("project.") + mainFileExtension();
}

const QString
GtProject::mainFileExtension()
{
    return QStringLiteral("gtlab");
}

const QString
GtProject::moduleExtension()
{
    return QStringLiteral("gtmod");
}

const GtProjectSettings &
GtProject::getProjectSettings() const
{
    return pimpl->projectSettings;
}

GtProjectSettings &
GtProject::projectSettings()
{
    return pimpl->projectSettings;
}

QString
GtProject::comment() const
{
    return pimpl->comment;
}

void
GtProject::setComment(const QString& comment)
{
    pimpl->comment = comment;
    changed();
}

void
GtProject::setInternalizeOnSave(bool value)
{
    pimpl->internalizeOnSave = value;
}

QStringList
GtProject::availableModuleUpgrades() const
{
    GtProjectAnalyzer analyzer(this);
    GtFootprint footprint = analyzer.footPrint();

    // collect footprints
    QMap<QString, GtVersionNumber> footprints = footprint.fullVersionInfo();

    return gt::detail::GtModuleUpgrader::instance()
        .availableModuleUpgrades(footprints);
}

QList<GtVersionNumber>
GtProject::availableUpgrades(const QString& moduleId) const
{
    GtProjectAnalyzer analyzer(this);
    GtFootprint footprint = analyzer.footPrint();

    QMap<QString, GtVersionNumber> verInfo = footprint.fullVersionInfo();

    if (verInfo.contains(moduleId))
    {
        GtVersionNumber savedVer = verInfo.value(moduleId);

        return gt::detail::GtModuleUpgrader::instance()
            .availableUpgrades(moduleId, savedVer);
    }

    return {};
}

void
GtProject::upgradeProjectData()
{
    if (!isValid())
    {
        return;
    }

    const QStringList availUpgrades = availableModuleUpgrades();

    if (availUpgrades.isEmpty())
    {
        return;
    }

    GtProjectAnalyzer analyzer(this);
    GtFootprint footprint = analyzer.footPrint();

    QDir pdir(pimpl->path);
    QStringList entryList;

    for (const auto& mid : pimpl->declaredModuleIds)
    {
        const auto filename = moduleDataPath(mid);
        if (filename.isEmpty()) continue;
        renameOldModuleFile(path(), mid);
        if (QFile::exists(filename)) entryList.append(filename);
    }

    entryList << pdir.absoluteFilePath(mainFilename());

    //exted list with task files
    const auto tasksPath =
        QDir(pimpl->path)
            .filePath(QLatin1String(gt::project::detail::tasksDirectory));
    QDirIterator it(
        tasksPath,
        {QLatin1Char('*') + QLatin1String(gt::project::detail::taskSuffix)},
        QDir::Files, QDirIterator::Subdirectories);

    while (it.hasNext())
    {
        entryList << it.next();
    }

    gtDebug() << "upgrading files: " << entryList;

    // collect all version information
    QMap<QString, GtVersionNumber> versInfo = footprint.fullVersionInfo();

    bool saveWithLinkFiles = getProjectSettings()
                                 .ownObjectFileSerializationEnabled();

    gt::detail::GtModuleUpgrader::instance()
        .upgrade(objectName(), saveWithLinkFiles, versInfo, entryList);

    // update project footprint for updated module
    updateModuleFootprint(availUpgrades);

    pimpl->valid = loadMetaData();
    pimpl->upgradesAvailable = checkForUpgrades();
}


namespace
{

QRegularExpression
backupContentsFilter(bool includeBackups, bool includeMessage)
{
    QStringList exclusions;
    if (!includeBackups)
    {
        exclusions.append(QRegularExpression::escape(QString::fromLatin1(
                              gt::project::detail::backupDirectory)) +
                          QLatin1Char('/'));
    }
    if (!includeMessage)
    {
        exclusions.append(
            QRegularExpression::escape(gt::project::backUpMessageFileName()) +
            QLatin1Char('$'));
    }
    if (exclusions.isEmpty()) return {};
    return QRegularExpression(
        QStringLiteral("^(?!%1).*$").arg(exclusions.join(QLatin1Char('|'))));
}

} // namespace

gt::filesystem::CopyStatus
gt::project::copyProjectData(const QDir& projectDir,
                             const QDir& targetDir,
                             int copyProjectFlags)
{

    int copyDirFlags = gt::filesystem::Recursive;
    if (copyProjectFlags & ForceOverwrite)
    {
        copyDirFlags |= gt::filesystem::OverwriteFiles;
    }

    const auto filter =
        backupContentsFilter(copyProjectFlags & IncludeBackups,
                             !(copyProjectFlags & IgnoreBackupMd));
    return filesystem::copyDir(projectDir, targetDir, copyDirFlags, filter);
}



bool
GtProject::updateProjectMetaData(const QDir& projectPath,
                          const GtProject::ProjectMetaData& data)
{
    auto projectDoc = GtProject::readProjectData(projectPath);

    if (projectDoc.isNull())
    {
        return false;
    }

    auto projectRoot = projectDoc.documentElement();

    // we assume to have a valid gtlab project

    // update project name
    projectRoot.setAttribute("projectname", data.projectName);

    // store the project
    QString filename = projectPath.path() + QDir::separator() + mainFilename();
    QFile pfile(filename);

    // we have read from it before so it still should be there
    assert(pfile.exists());

    return gt::xml::writeDomDocumentToFile(filename, projectDoc, true);
}

namespace
{

constexpr auto projectStateEntries =
    QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

bool
isLink(const QFileInfo& entry)
{
    return entry.isSymLink() || entry.isJunction();
}

bool
hasDifferentCaseEntry(const QDir& dir, const QString& name)
{
    const auto names = dir.entryList(projectStateEntries);
    return std::any_of(names.cbegin(), names.cend(),
                       [&name](const auto& entry) {
                           return entry != name &&
                                  entry.compare(name, Qt::CaseInsensitive) == 0;
                       });
}

bool
safeStateDirectoryPath(const QDir& root, const QString& relativeDirectory)
{
    if (isLink(QFileInfo(root.absolutePath())) ||
        !gt::filesystem::isSafeRelativeDirectory(root, relativeDirectory))
    {
        return false;
    }

    QDir current(root);
    for (const auto& name : relativeDirectory.split(QLatin1Char('/')))
    {
        if (hasDifferentCaseEntry(current, name)) return false;
        current.setPath(current.filePath(name));
    }
    return true;
}

bool
isSafeStateTree(const QDir& source)
{
    if (!source.exists()) return true;
    if (!source.isReadable()) return false;
    QSet<QString> seen;
    const auto entries = source.entryInfoList(projectStateEntries);
    for (const auto& entry : entries)
    {
        const auto name = entry.fileName();
        const auto key = name.toCaseFolded();
        if (isLink(entry) || seen.contains(key) ||
            !gt::filesystem::isValidRelativeDirectory(name))
        {
            return false;
        }
        seen.insert(key);

        if (entry.isDir())
        {
            if (!isSafeStateTree(QDir(entry.filePath()))) return false;
        }
        else if (!entry.isFile() || !entry.isReadable())
        {
            return false;
        }
    }
    return true;
}

bool
copyStateTree(const QDir& source, const QDir& target)
{
    if (!target.mkpath(QStringLiteral("."))) return false;
    const auto entries = source.entryInfoList(projectStateEntries);
    for (const auto& entry : entries)
    {
        const auto path = target.filePath(entry.fileName());
        if (isLink(entry)) return false;
        if (entry.isDir())
        {
            if (!copyStateTree(QDir(entry.filePath()), QDir(path)))
                return false;
        }
        else if (!entry.isFile() || !QFile::copy(entry.filePath(), path))
        {
            return false;
        }
    }
    return true;
}

bool
isWithinStateDirectory(const QString& file,
                       const QList<gt::detail::ProjectStateDirectory>& dirs)
{
    for (const auto& dir : dirs)
    {
        const auto& path = dir.relativeDirectory;
        if (file.compare(path, Qt::CaseInsensitive) == 0 ||
            file.startsWith(path + QLatin1Char('/'), Qt::CaseInsensitive))
        {
            return true;
        }
    }
    return false;
}

bool
hasOpaqueState(const QDir& root, const gt::detail::ProjectStateDirectory& dir)
{
    const auto& path = dir.relativeDirectory;
    return !dir.valid && gt::detail::isProjectStateDirectoryPath(path) &&
           (!safeStateDirectoryPath(root, path) ||
            QFileInfo::exists(root.filePath(path)));
}

bool
hasConflictingStateDirectories(
    const QList<gt::detail::ProjectStateDirectory>& dirs)
{
    for (auto current = dirs.cbegin(); current != dirs.cend(); ++current)
    {
        if (current->relativeDirectory.isEmpty()) continue;
        for (auto other = std::next(current); other != dirs.cend(); ++other)
        {
            if ((current->valid || other->valid) &&
                !other->relativeDirectory.isEmpty() &&
                gt::detail::projectStateDirectoriesOverlap(
                    current->relativeDirectory, other->relativeDirectory))
            {
                return true;
            }
        }
    }
    return false;
}

bool
isSafeProjectFile(const QDir& root, const QString& path)
{
    const QFileInfo file(root.filePath(path));
    const auto separator = path.lastIndexOf(QLatin1Char('/'));
    return !isLink(file) && (!file.exists() || file.isFile()) &&
           (separator < 0 || gt::filesystem::isSafeRelativeDirectory(
                                 root, path.left(separator)));
}

bool
isCoreProjectFile(const QString& path)
{
    using namespace gt::project::detail;
    if (path.startsWith(QLatin1String(tasksDirectory) + QLatin1Char('/')))
    {
        return path.endsWith(QLatin1String(taskSuffix));
    }
    return !path.contains(QLatin1Char('/')) &&
           (path == GtProject::mainFilename() ||
            path.endsWith(QLatin1Char('.') + GtProject::moduleExtension()));
}

bool
isReplaceableProjectFile(const QString& path)
{
    return isCoreProjectFile(path) ||
           path.endsWith(QLatin1String(".gtobj.xml")) ||
           path == QLatin1String("project.ini") ||
           (path.startsWith(QLatin1String("post/")) &&
            path.endsWith(QLatin1String(".post")));
}

} // namespace

bool
gt::detail::isSafeProjectStateTree(const QDir& root,
                                   const QString& relativeDirectory)
{
    return safeStateDirectoryPath(root, relativeDirectory) &&
           isSafeStateTree(QDir(root.filePath(relativeDirectory)));
}

bool
gt::detail::copyProjectStateTree(const QDir& source, const QDir& target,
                                 const QString& relativeDirectory)
{
    if (!isSafeProjectStateTree(source, relativeDirectory) ||
        !safeStateDirectoryPath(target, relativeDirectory))
    {
        return false;
    }
    const QDir from(source.filePath(relativeDirectory));
    const QDir to(target.filePath(relativeDirectory));
    return !from.exists() || (!to.exists() && copyStateTree(from, to));
}

void
GtProject::createBackup(const QString& message) const
{
    if (!isValid())
    {
        return;
    }

    QDir pdir(pimpl->path);

    assert(pdir.exists());

    QString timeStamp = QDateTime::currentDateTime().toString("yyyyMMddhhmmss");

    const auto backupPath =
        QLatin1String(gt::project::detail::backupDirectory) + QLatin1Char('/') +
        timeStamp;
    const QDir bdir(pdir.filePath(backupPath));
    if (bdir.exists() || !safeStateDirectoryPath(pdir, backupPath))
    {
        gtError() << tr("Cannot use backup directory '%1'.").arg(bdir.path());
        return;
    }

    if (!QFileInfo::exists(pdir.filePath(mainFilename())) ||
        !isSafeProjectFile(pdir, mainFilename()))
    {
        gtError() << tr("Cannot back up the project manifest.");
        return;
    }
    const auto manifest = readProjectData(pdir);
    if (manifest.isNull())
    {
        gtError() << tr("Cannot read the project manifest for backup.");
        return;
    }

    // Use whole trees for project state, including hidden files and empty
    // directories. The remaining files follow the existing backup policy.
    const auto stateDirectories =
        gt::detail::readProjectStateDirectories(manifest.documentElement());
    if (hasConflictingStateDirectories(stateDirectories))
    {
        gtError() << tr(
            "Cannot back up conflicting project state directories.");
        return;
    }
    for (const auto& dir : stateDirectories)
    {
        if (hasOpaqueState(pdir, dir))
        {
            gtError()
                << tr("Cannot back up unknown project state directory '%1'.")
                       .arg(dir.relativeDirectory);
            return;
        }
    }
    const auto files = gt::filesystem::directoryEntriesWithoutLinks(
        pdir, true, backupContentsFilter(false, true));
    if (!bdir.mkpath(QStringLiteral(".")))
    {
        gtError()
            << tr("Could not create backup directory '%1'.").arg(bdir.path());
        return;
    }
    auto cleanup = gt::finally([&] {
        if (!QDir(bdir).removeRecursively())
            gtError() << tr("Could not remove incomplete backup '%1'.")
                             .arg(bdir.path());
    });

    QList<gt::detail::ProjectStateDirectory> copiedDirectories;
    for (const auto& dir : stateDirectories)
    {
        if (!dir.valid) continue;
        if (!gt::detail::copyProjectStateTree(pdir, bdir,
                                              dir.relativeDirectory))
        {
            gtError() << tr("Could not back up project state directory '%1'.")
                             .arg(dir.relativeDirectory);
            return;
        }
        copiedDirectories.append(dir);
    }

    for (const auto& file : files)
    {
        if (isWithinStateDirectory(file, copiedDirectories)) continue;
        const QFileInfo target(bdir.filePath(file));
        if (!isSafeProjectFile(pdir, file) ||
            !bdir.mkpath(target.absolutePath()) ||
            !QFile::copy(pdir.filePath(file), target.filePath()))
        {
            gtError() << tr("Could not back up project file '%1'.").arg(file);
            return;
        }
    }

    cleanup.clear();

    if (!message.isEmpty())
    {
        QFile messageFile(
            bdir.absoluteFilePath(gt::project::backUpMessageFileName()));

        if (!messageFile.open(QIODevice::WriteOnly | QIODevice::Text))
        {
            gtWarning() << tr("Could not add message file to backup folder");
            return;
        }

        QTextStream stream(&messageFile);
        stream << message;

        messageFile.close();
    }

    return;
}

namespace
{

// Keep directory moves on the same filesystem as the project.
bool
moveRelativePath(const QDir& source, const QDir& target, const QString& path)
{
    const QFileInfo original(source.filePath(path));
    const QFileInfo destination(target.filePath(path));
    if (!target.mkpath(destination.absolutePath())) return false;
    return original.isDir()
               ? QDir(target).rename(original.filePath(),
                                     destination.filePath())
               : QFile::rename(original.filePath(), destination.filePath());
}

/**
 * Stashes the previous state before copying a backup, so a failed copy or
 * invalid restored manifest can be rolled back.
 */
struct BackupRestoreTransaction
{
    QDir projectDir;
    QTemporaryDir stashDir;
    QStringList stashedPaths;
    QStringList copiedFiles;
    QStringList copiedStateDirectories;
    QStringList createdParents;

    explicit BackupRestoreTransaction(const QDir& dir) :
        projectDir(dir),
        stashDir(dir.filePath(QStringLiteral(".restore-XXXXXX")))
    { }

    bool stash(const QString& path)
    {
        if (!QFileInfo::exists(projectDir.filePath(path))) return true;
        if (!moveRelativePath(projectDir, QDir(stashDir.path()), path))
        {
            gtError() << GtProject::tr("Could not stash '%1'.").arg(path);
            return false;
        }
        stashedPaths.append(path);
        return true;
    }

    bool prepareParent(const QString& path)
    {
        const auto parts = path.split(QLatin1Char('/'));
        QString name;
        for (int i = 0; i + 1 < parts.size(); ++i)
        {
            if (!name.isEmpty()) name += QLatin1Char('/');
            name += parts.at(i);
            if (projectDir.exists(name)) continue;
            if (!projectDir.mkdir(name)) return false;
            createdParents.prepend(name);
        }
        return true;
    }

    bool copyFile(const QDir& backupDir, const QString& path)
    {
        const auto target = projectDir.filePath(path);
        if (!isSafeProjectFile(projectDir, path) || QFileInfo::exists(target) ||
            !isSafeProjectFile(backupDir, path) || !prepareParent(path))
        {
            gtError() << GtProject::tr(
                             "Could not prepare restore for file '%1'.")
                             .arg(path);
            return false;
        }
        copiedFiles.append(path);
        if (QFile::copy(backupDir.filePath(path), target)) return true;
        gtError() << GtProject::tr("Could not restore file '%1'.").arg(path);
        return false;
    }

    bool copyStateDirectory(const QDir& backupDir, const QString& path)
    {
        if (!backupDir.exists(path)) return true;
        if (!safeStateDirectoryPath(projectDir, path) ||
            projectDir.exists(path) || !prepareParent(path))
        {
            return false;
        }
        // Keep track even if the copy fails after creating the destination.
        copiedStateDirectories.append(path);
        return gt::detail::copyProjectStateTree(backupDir, projectDir, path);
    }

    void rollback()
    {
        bool rollbackOk = true;
        for (const auto& file : copiedFiles)
        {
            const QFileInfo target(projectDir.filePath(file));
            if ((target.exists() || isLink(target)) &&
                !QFile::remove(target.filePath()))
            {
                gtError() << GtProject::tr(
                                 "Could not remove restored file '%1'.")
                                 .arg(file);
                rollbackOk = false;
            }
        }
        for (const auto& directory : copiedStateDirectories)
        {
            const QDir target(projectDir.filePath(directory));
            if (target.exists() && !QDir(target).removeRecursively())
            {
                gtError() << GtProject::tr(
                                 "Could not remove restored directory '%1'.")
                                 .arg(directory);
                rollbackOk = false;
            }
        }
        for (const auto& parent : createdParents)
        {
            if (!projectDir.rmdir(parent)) rollbackOk = false;
        }

        const QDir tempDir(stashDir.path());
        for (const auto& path : stashedPaths)
        {
            if (!moveRelativePath(tempDir, projectDir, path))
            {
                gtError() << GtProject::tr("Could not recover '%1'.").arg(path);
                rollbackOk = false;
            }
        }

        if (!rollbackOk)
        {
            stashDir.setAutoRemove(false);
            gtError() << GtProject::tr(
                             "Backup rollback incomplete. Recovery folder: %1")
                             .arg(stashDir.path());
        }
    }
};

} // namespace

GtProject::RestoreStatus
GtProject::restoreBackupFiles(const QString& timeStamp)
{
    using S = GtProject::RestoreStatus;

    assert(!isOpen());

    const QDir projectDir(path());
    assert(projectDir.exists());

    const auto backupPath =
        QLatin1String(gt::project::detail::backupDirectory) + QLatin1Char('/') +
        timeStamp;
    if (timeStamp.contains(QLatin1Char('/')) ||
        !safeStateDirectoryPath(projectDir, backupPath))
    {
        gtError() << tr("Invalid backup directory '%1'.").arg(timeStamp);
        return S::ErrorCopyFailed;
    }
    const QDir backupDir(projectDir.filePath(backupPath));
    if (!backupDir.exists())
    {
        gtError().nospace().noquote()
            << "Backup folder '" << timeStamp << "' not found";
        return S::ErrorNoBackupFound;
    }

    if (!isSafeProjectFile(projectDir, mainFilename()) ||
        !isSafeProjectFile(backupDir, mainFilename()))
    {
        gtError() << tr(
            "Cannot safely access a project manifest during restore.");
        return S::ErrorCopyFailed;
    }
    const auto saved = readProjectData(projectDir).documentElement();
    const auto restored = readProjectData(backupDir).documentElement();
    if (saved.isNull() || restored.isNull())
    {
        gtError() << tr("Cannot read a project manifest during restore.");
        return S::ErrorCopyFailed;
    }

    const auto currentDirs = gt::detail::readProjectStateDirectories(saved);
    const auto backupDirs = gt::detail::readProjectStateDirectories(restored);
    if (hasConflictingStateDirectories(currentDirs) ||
        hasConflictingStateDirectories(backupDirs))
    {
        gtError() << tr(
            "Cannot restore conflicting project state directories.");
        return S::ErrorCopyFailed;
    }
    QStringList directoriesToStash;
    QStringList directoriesToCopy;
    auto unsafeState = [this](const QString& path) {
        gtError() << tr("Cannot safely restore project state directory '%1'.")
                         .arg(path);
        return S::ErrorCopyFailed;
    };

    for (const auto& current : currentDirs)
    {
        if (!current.valid) continue;
        const auto& path = current.relativeDirectory;
        if (!gt::detail::isSafeProjectStateTree(projectDir, path))
            return unsafeState(path);

        for (const auto& backup : backupDirs)
        {
            if (backup.relativeDirectory.isEmpty() ||
                !gt::detail::projectStateDirectoriesOverlap(
                    path, backup.relativeDirectory))
                continue;

            // Changing the owner or directory scope cannot authorize replacing
            // the current state. Legacy declarations have no owner.
            if (!backup.valid || path != backup.relativeDirectory ||
                (!current.moduleId.isEmpty() && !backup.moduleId.isEmpty() &&
                 current.moduleId != backup.moduleId))
            {
                return unsafeState(path);
            }
        }
        directoriesToStash.append(path);
    }

    for (const auto& backup : backupDirs)
    {
        const auto& path = backup.relativeDirectory;
        if (!backup.valid)
        {
            // Leave unknown state untouched. Fail rather than silently omit
            // data that the backup actually contains.
            if (hasOpaqueState(backupDir, backup)) return unsafeState(path);
            continue;
        }
        if (!gt::detail::isSafeProjectStateTree(backupDir, path) ||
            !safeStateDirectoryPath(projectDir, path))
        {
            return unsafeState(path);
        }

        for (const auto& current : currentDirs)
        {
            if (!current.valid && !current.relativeDirectory.isEmpty() &&
                gt::detail::projectStateDirectoriesOverlap(
                    path, current.relativeDirectory))
            {
                return unsafeState(path);
            }
        }

        if (projectDir.exists(path) && !directoriesToStash.contains(path))
            return unsafeState(path);
        if (backupDir.exists(path)) directoriesToCopy.append(path);
    }

    auto stateDirs = currentDirs + backupDirs;
    stateDirs.erase(
        std::remove_if(stateDirs.begin(), stateDirs.end(),
                       [](const auto& dir) {
                           return !gt::detail::isProjectStateDirectoryPath(
                               dir.relativeDirectory);
                       }),
        stateDirs.end());
    const auto coreFiles = gt::filesystem::directoryEntriesWithoutLinks(
        projectDir, true, backupContentsFilter(false, false));
    QStringList filesToStash;
    for (const auto& file : coreFiles)
    {
        if (isCoreProjectFile(file) && !isWithinStateDirectory(file, stateDirs))
            filesToStash.append(file);
    }

    const auto backupFiles = gt::filesystem::directoryEntriesWithoutLinks(
        backupDir, true, backupContentsFilter(false, false));
    QStringList filesToCopy;
    for (const auto& file : backupFiles)
    {
        if (isWithinStateDirectory(file, stateDirs)) continue;
        const QFileInfo target(projectDir.filePath(file));
        // Preserve unrelated files that are already present.
        if (target.exists() || isLink(target))
        {
            if (!isReplaceableProjectFile(file)) continue;
            if (!isSafeProjectFile(projectDir, file)) return S::ErrorCopyFailed;
            if (!filesToStash.contains(file)) filesToStash.append(file);
        }
        filesToCopy.append(file);
    }

    BackupRestoreTransaction tx(projectDir);
    if (!tx.stashDir.isValid())
    {
        gtError() << tr("Failed to create a backup restore directory.");
        return S::ErrorCopyFailed;
    }

    // Roll back before destroying the stash directory.
    auto rollback = gt::finally([&] {
        tx.rollback();
        pimpl->valid = loadMetaData();
        pimpl->upgradesAvailable = checkForUpgrades();
        if (!pimpl->valid)
            gtError() << tr("Could not reload original project metadata.");
    });

    for (const auto& path : filesToStash)
    {
        if (!isSafeProjectFile(projectDir, path) || !tx.stash(path))
            return S::ErrorCopyFailed;
    }
    for (const auto& path : directoriesToStash)
    {
        if (!tx.stash(path)) return S::ErrorCopyFailed;
    }
    for (const auto& path : filesToCopy)
    {
        if (!tx.copyFile(backupDir, path)) return S::ErrorCopyFailed;
    }
    for (const auto& path : directoriesToCopy)
    {
        if (!tx.copyStateDirectory(backupDir, path)) return unsafeState(path);
    }

    // Refresh cached manifest metadata (declared module packages and available
    // upgrades) from the restored project.gtlab before the project is reopened.
    pimpl->valid = loadMetaData();
    if (!pimpl->valid) return S::ErrorCopyFailed;

    pimpl->upgradesAvailable = checkForUpgrades();
    rollback.clear();
    return S::Success;
}

bool
GtProject::loadMetaData()
{
    QDomElement root = readProjectData(path()).documentElement();

    if (root.isNull())
    {
        gtWarning() << tr("Root is null!");
        return false;
    }

    QString projectname = root.attribute(QStringLiteral("projectname"));
    if (projectname.isEmpty())
    {
        gtError() << tr("Invalid GTlab project file!");
        return false;
    }

    setObjectName(projectname);

    // read comment
    QDomElement cdata = root.firstChildElement(QStringLiteral("comment"));

    if (!cdata.isNull())
    {
        //gtDebug() << "(" << projectname << ") comment found!";
        pimpl->comment = cdata.text();
    }

    // module meta data
    readModuleMetaData(root);

    pimpl->classModuleIds = gt::xml::readClassModuleMap(root);
    gt::insertMissingInto(pimpl->classModuleIds, taskClassModuleIds(path()));

    return true;
}

bool
GtProject::checkForUpgrades() const
{
    if (!pimpl->valid)
    {
        return false;
    }

    GtProjectAnalyzer analyzer(this);
    GtFootprint footprint = analyzer.footPrint();

    // collect all version information
    QMap<QString, GtVersionNumber> versInfo = footprint.fullVersionInfo();

    return gt::detail::GtModuleUpgrader::instance()
        .upgradesAvailable(versInfo);
}

void
GtProject::readModuleMetaData(const QDomElement& root)
{
    pimpl->declaredModuleIds.clear();
    pimpl->moduleDeclarations.clear();

    /* module informations */
    QDomElement mdata = root.firstChildElement(QStringLiteral("MODULES"));

    if (mdata.isNull())
    {
        return;
    }

    QDomElement module = mdata.firstChildElement(QStringLiteral("MODULE"));
    while (!module.isNull())
    {
        QString mid = module.attribute(QStringLiteral("name"));

        if (!isSafeModuleFileName(mid))
        {
            gtWarning() << objectName() << tr("Invalid module ID:") << mid;
        }
        else
        {
            auto& declarations = pimpl->moduleDeclarations[mid.toCaseFolded()];
            if (declarations.isEmpty())
            {
                if (!gtApp || !gtApp->moduleIds().contains(mid))
                {
                    gtWarning().nospace() << objectName() << ": "
                                          << tr("Unknown module: ") << mid;
                }
                pimpl->declaredModuleIds.append(mid);
                declarations.append(module);
            }
            else
            {
                const auto name = QStringLiteral("name");
                const auto firstId = declarations.first().attribute(name);
                gtWarning() << objectName()
                            << tr("Module declarations '%1' and '%2' refer to "
                                  "the same package slot.")
                                   .arg(firstId, mid);
                // Module filenames are lowercased, so case variants share one
                // slot. Promote a variant matching a loaded module while
                // keeping the other XML declarations intact for saving.
                if (gtApp && gtApp->modulePackageId(firstId).isEmpty() &&
                    !gtApp->modulePackageId(mid).isEmpty())
                {
                    pimpl->declaredModuleIds[pimpl->declaredModuleIds.indexOf(
                        firstId)] = mid;
                    declarations.prepend(module);
                }
                else
                {
                    declarations.append(module);
                }
            }
        }

        module = module.nextSiblingElement(QStringLiteral("MODULE"));
    }
}

void
GtProject::updateClassModuleIds()
{
    gt::xml::ClassModuleMap updated;
    for (const GtObject* object : findChildren<GtObject*>())
    {
        const QString className = object->isDummy()
                                      ? object->toMemento().className()
                                      : object->metaObject()->className();
        // skip visited classes
        if (className.isEmpty() || updated.contains(className)) continue;
        QString moduleId;
        if (const auto* factory = object->factory())
        {
            moduleId = factory->moduleId(className);
        }
        if (moduleId.isEmpty())
        {
            moduleId = gtObjectFactory->moduleId(className);
        }
        if (moduleId.isEmpty())
        {
            moduleId = pimpl->classModuleIds.value(className);
        }
        if (!moduleId.isEmpty())
        {
            updated.insert(className, moduleId);
        }
    }

    // merge remaining classes not handled by loaded modules
    for (auto kv = pimpl->classModuleIds.cbegin();
         kv != pimpl->classModuleIds.cend(); ++kv)
    {
        // skip visited classes
        if (kv.value().isEmpty() || updated.contains(kv.key())) continue;
        updated.insert(kv.key(), kv.value());
    }

    pimpl->classModuleIds = std::move(updated);
}

GtObjectList
GtProject::readProjectObjects()
{
    const auto moduleData = readModuleData();
    auto objects = moduleData;
    objects.append(readProcessData());
    auto state = readProjectState();
    objects.append(readLabelData(moduleData));
    for (auto& object : state)
    {
        objects.append(object.get());
        object.release();
    }
    return objects;
}

GtObject*
GtProject::readProcessData()
{
    GtProcessData* data = new GtProcessData;
    data->setFactory(gtObjectFactory);
    data->setDefault(true);
    data->read(path());

    return data;
}

namespace
{

/** Returns whether a registration can use the directory in this project. */
bool
canUseStateDirectory(const gt::detail::ProjectStateRegistration& entry,
                     const QList<gt::detail::ProjectStateDirectory>& dirs,
                     const QDir& root, bool alreadyWriting = false)
{
    const auto& path = entry.io.relativeDirectory;
    if (!gt::detail::isSafeProjectStateTree(root, path)) return false;

    bool declared = false;
    for (const auto& dir : dirs)
    {
        if (dir.relativeDirectory.isEmpty() ||
            !gt::detail::projectStateDirectoriesOverlap(dir.relativeDirectory,
                                                        path))
            continue;

        if (declared || !dir.valid || dir.relativeDirectory != path ||
            (!dir.moduleId.isEmpty() && dir.moduleId != entry.moduleId))
            return false;
        declared = true;
    }

    const QDir target(root.filePath(path));
    return declared || alreadyWriting || !target.exists() ||
           target.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System |
                          QDir::NoDotAndDotDot);
}

} // namespace

std::vector<std::unique_ptr<GtObject>>
GtProject::readProjectState()
{
    pimpl->loadedStateDirectories.clear();
    pimpl->startedStateSaves.clear();
    pimpl->stateErrors.clear();
    pimpl->stateDirectories = gt::detail::readProjectStateDirectories(
        readProjectData(path()).documentElement());

    std::vector<std::unique_ptr<GtObject>> objects;
    const QDir root(path());
    for (const auto& entry : gt::detail::projectStateRegistrations())
    {
        const auto& relative = entry.io.relativeDirectory;
        gt::ProjectStateLoadResult result;
        if (!canUseStateDirectory(entry, pimpl->stateDirectories, root))
        {
            result.error =
                tr("Directory is unsafe, conflicts with a project "
                   "state declaration, or contains undeclared files.");
        }
        else
        {
            try
            {
                result = entry.io.load(*this, QDir(root.filePath(relative)));
            }
            catch (const std::exception& error)
            {
                result.error = tr("Loader threw an exception: %1")
                                   .arg(QString::fromUtf8(error.what()));
            }
            catch (...)
            {
                result.error = tr("Loader threw an unknown exception.");
            }

            if (result.object &&
                result.object->thread() != QThread::currentThread())
            {
                result.object.release()->deleteLater();
                if (result.error.isEmpty())
                    result.error =
                        tr("Loader returned an object from another thread.");
            }
            if (result.object && result.object->parent() &&
                result.error.isEmpty())
                result.error = tr("Loader returned an object with a parent.");
        }

        if (!result.error.isEmpty())
        {
            const auto message =
                tr("Could not load project state for '%1' (%2): %3")
                    .arg(entry.moduleId, relative, result.error);
            pimpl->stateErrors.append(message);
            gtWarning().noquote() << message;
        }
        else
        {
            pimpl->loadedStateDirectories.insert(relative);
            if (result.object) objects.push_back(std::move(result.object));
        }
    }

    return objects;
}

QStringList
GtProject::projectStateErrors() const
{
    return pimpl->stateErrors;
}

GtObject*
GtProject::readLabelData(const GtObjectList& moduleData)
{
    GtLabelData* data = new GtLabelData;
    data->setDefault(true);
    data->setFactory(gtObjectFactory);

    // read saved label data here
    QDomElement root = readProjectData(path()).documentElement();

    if (!root.isNull())
    {
        /* label informations */
        QDomElement ldata = root.firstChildElement(QStringLiteral("LABELS"));

        if (!ldata.isNull())
        {
            QDomElement le = ldata.firstChildElement(QStringLiteral("object"));
            while (!le.isNull())
            {
                QString fieldClass = le.attribute(QStringLiteral("class"));

                if (fieldClass ==
                        QLatin1String(GtLabel::staticMetaObject.className()))
                {
                    GtObjectMemento memento(le);
                    if (!memento.isNull())
                    {
                        auto label =
                            memento.restore_unique<GtLabel>(gtObjectFactory);

                        if (label)
                        {
                            if (data->addLabel(label.get()))
                            {
                                // data takes ownership of the label
                                auto* addedLabel = label.release();
                                Q_ASSERT(addedLabel);
                            }
                            else
                            {
                                gtWarning() << tr("could not add label") << " ("
                                            << tr("already exists") << ")";
                            }
                        }
                    }
                }

                le = le.nextSiblingElement(QStringLiteral("object"));
            }
        }
    }

    // read datamodel label entries
    foreach (GtObject* obj, moduleData)
    {
        QList<GtLabel*> labels = obj->findChildren<GtLabel*>();
        foreach (GtLabel* label, labels)
        {
            data->addLabel(label->objectName());
        }
    }

    // add default label
    data->addDefaultLabel();

    return data;
}

GtObjectList
GtProject::readModuleData()
{
    GtObjectList packages;
    for (const QString& mid : pimpl->declaredModuleIds)
    {
        if (!gtApp || gtApp->modulePackageId(mid).isEmpty()) continue;

        const auto filename = moduleDataPath(mid);
        if (filename.isEmpty())
        {
            gtWarning() << tr("Unsafe module package path for '%1'.").arg(mid);
            continue;
        }
        renameOldModuleFile(path(), mid);
        QStringList warnings;
        QDomDocument document =
            gt::xml::loadProjectXmlWithLinkedObjects(filename, &warnings);
        for (const auto& warning : warnings)
            gtWarning() << warning;

        QDomElement root = document.documentElement();
        gt::insertMissingInto(pimpl->classModuleIds,
                              gt::xml::takeClassModuleMap(root));

        auto package =
            warnings.isEmpty() ? loadPackage(mid, root, QDir(path())) : nullptr;
        if (!package)
        {
            gtWarning() << tr("Could not load the module package for '%1'. Its "
                              "data will be preserved.")
                               .arg(mid);
            continue;
        }

        gtExternalizationManager->initExternalizedObjects(*package);
        packages.append(package.release());
    }
    return packages;
}

namespace
{

// Return true if neither an active package nor an unresolved manifest
// declaration currently occupies `moduleId`'s slot (case-insensitively).
bool
hasFreePackageSlot(const GtProject& project, const QString& moduleId)
{
    return !moduleId.isEmpty() &&
           !project.moduleIds().contains(moduleId, Qt::CaseInsensitive);
}

// Validate preconditions shared by createPackage() and restorePackage()
// (active unlocked project, loaded package provider, and unoccupied slot).
// Returns an empty string on success or a user-facing error message.
QString
packagePreparationError(const GtProject& project, const QString& moduleId)
{
    if (!project.isOpen() || !gtApp || gtApp->currentProject() != &project ||
        GtProjectExecutionGuard::isLocked(&project))
    {
        return GtProject::tr("Module packages can only be edited in the active "
                             "project while no task is executing.");
    }

    const auto packageClass = gtApp->modulePackageId(moduleId);
    const auto* type =
        gtObjectFactory->GtAbstractObjectFactory::metaObject(packageClass);
    if (!type || !type->inherits(&GtPackage::staticMetaObject))
    {
        return GtProject::tr(
                   "No loaded module provides a module package for '%1'.")
            .arg(moduleId);
    }

    if (!hasFreePackageSlot(project, moduleId))
    {
        return GtProject::tr(
                   "The project already contains a module package or "
                   "an unresolved module package declaration for '%1'.")
            .arg(moduleId);
    }
    return {};
}

} // namespace

std::unique_ptr<GtPackage>
GtProject::createPackage(const QString& moduleId, QString& error) const
{
    error = packagePreparationError(*this, moduleId);
    if (!error.isEmpty()) return {};

    auto package = newPackage(moduleId);
    if (!package)
    {
        error = tr("Could not create a module package for '%1'.").arg(moduleId);
    }
    return package;
}

bool
GtProject::childAccepted(GtObject* child)
{
    const auto* package = qobject_cast<GtPackage*>(child);
    // Opening a project attaches the saved tree before marking it open.
    return !package || !isOpen() ||
           hasFreePackageSlot(*this, packageModuleId(*package));
}

GtProject::PackageRestoreStatus
GtProject::restorePackage(const QString& moduleId, QString& error,
                          bool allowUnversioned)
{
    error = packagePreparationError(*this, moduleId);
    if (!error.isEmpty()) return PackageRestoreStatus::Failed;

    const auto filename = moduleDataPath(moduleId);
    if (filename.isEmpty())
    {
        error = tr("Unsafe module package path for '%1'.").arg(moduleId);
        return PackageRestoreStatus::Failed;
    }
    // Ask for legacy-file confirmation before reading the body or its links.
    if (!allowUnversioned)
    {
        QFile file(filename);
        QXmlStreamReader header(&file);
        if (!file.open(QIODevice::ReadOnly) || !header.readNextStartElement() ||
            header.name() != QLatin1String(gt::xml::S_GTLABMODULE_TAG))
        {
            error = tr("Could not read the saved module package for '%1'.")
                        .arg(moduleId);
            return PackageRestoreStatus::Failed;
        }
        if (!header.attributes().hasAttribute(QStringLiteral("version")))
        {
            return PackageRestoreStatus::NeedsVersionConfirmation;
        }
    }

    const QDir projectDir(path());
    const auto installedVersion = gtApp->moduleVersion(moduleId);
    auto* const owningThread = thread();
    const QPointer<GtProject> target(this);

    std::unique_ptr<GtPackage> package;
    gt::xml::ClassModuleMap providers;
    auto failure = PackageRestoreStatus::Failed;
    error = tr("Could not restore the saved module package for '%1'.")
                .arg(moduleId);
    auto helper = gt::makeLoadingHelper([&] {
        QStringList warnings;
        auto document =
            gt::xml::loadProjectXmlWithLinkedObjects(filename, &warnings);
        auto root = document.documentElement();
        if (root.tagName() != QLatin1String(gt::xml::S_GTLABMODULE_TAG) ||
            !warnings.isEmpty())
        {
            error = tr("Could not read the saved module package for '%1' or "
                       "its linked objects.")
                        .arg(moduleId);
            return;
        }

        if (root.hasAttribute(QStringLiteral("version")))
        {
            const GtVersionNumber savedVersion(
                root.attribute(QStringLiteral("version")));
            if (savedVersion.isNull())
            {
                error = tr("The saved module package for '%1' has an invalid "
                           "module version.")
                            .arg(moduleId);
                return;
            }
            if (installedVersion < savedVersion)
            {
                error = tr("The module package for '%1' was saved with a newer "
                           "module version (%2).")
                            .arg(moduleId, savedVersion.toString());
                return;
            }
            if (!gt::detail::GtModuleUpgrader::instance()
                     .availableUpgrades(moduleId, savedVersion)
                     .isEmpty())
            {
                error = tr("The saved module package for '%1' requires a data "
                           "upgrade before it can be restored.")
                            .arg(moduleId);
                return;
            }
        }
        else if (!allowUnversioned)
        {
            error.clear();
            failure = PackageRestoreStatus::NeedsVersionConfirmation;
            return;
        }

        providers = gt::xml::takeClassModuleMap(root);
        package = loadPackage(moduleId, root, projectDir);
        if (!package) return;

        // Fetch retained package data from the current project storage rather
        // than the initial-open HDF5 backup.
        gtExternalizationManager->setFetchInitialVersion(*package, false);
        gt::moveToThread(*package, owningThread);
    });
    gtApp->loadingProcedure(std::move(helper));

    auto* project = target.data();
    if (!project || !package) return failure;

    if (!gtDataModel->appendChild(std::move(package), project).isValid())
    {
        error = tr("Could not add the module package to the project.");
        return PackageRestoreStatus::Failed;
    }
    gt::insertMissingInto(project->pimpl->classModuleIds, providers);
    error.clear();
    return PackageRestoreStatus::Success;
}

bool
GtProject::saveModuleData()
{
    if (!isOpen()) return false;

    QMap<QString, GtPackage*> packages;
    QSet<QString> savedSlots;
    for (auto* package : findDirectChildren<GtPackage*>())
    {
        const auto mid = packageModuleId(*package);
        if (mid.isEmpty() || savedSlots.contains(mid.toLower()) ||
            pimpl->unresolvedModuleIds.contains(mid, Qt::CaseInsensitive))
        {
            gtError() << tr("Cannot save a module package with an unknown "
                            "or duplicate module slot.");
            return false;
        }
        savedSlots.insert(mid.toLower());
        packages.insert(mid, package);
    }

    if (!saveExternalizedObjectData())
    {
        gtError() << tr("Could not save externalized project data.");
        return false;
    }

    updateClassModuleIds();
    for (auto it = packages.cbegin(); it != packages.cend(); ++it)
    {
        const auto& mid = it.key();
        auto* package = it.value();
        const auto filename = moduleDataPath(mid);
        if (filename.isEmpty())
        {
            gtError() << tr("Unsafe module package path for '%1'.").arg(mid);
            return false;
        }
        QDomDocument document;
        document.appendChild(document.createProcessingInstruction(
            QStringLiteral("xml"),
            QStringLiteral("version=\"1.0\" encoding=\"utf-8\"")));
        auto root =
            document.createElement(QLatin1String(gt::xml::S_GTLABMODULE_TAG));
        root.setAttribute(QLatin1String(gt::xml::S_UUID_TAG), package->uuid());
        root.setAttribute(QLatin1String(gt::xml::S_MODULE_ATTR), mid);
        const auto version = gtApp->moduleVersion(mid);
        if (!version.isNull())
            root.setAttribute(QStringLiteral("version"), version.toString());
        root.setAttribute(
            QLatin1String(gt::xml::S_CLASS_TAG),
            QString::fromLatin1(package->metaObject()->className()));
        document.appendChild(root);

        if (!package->saveData(root, document) ||
            !package->saveMiscData(QDir(path())))
        {
            gtError()
                << tr("Could not save the module package for '%1'.").arg(mid);
            return false;
        }

        const auto moduleMappings =
            gt::xml::classModuleMapForObjects(pimpl->classModuleIds, root);
        gt::xml::writeClassModuleMap(root, document, moduleMappings);
        if (!saveProjectFiles(filename, document)) return false;
    }

    return true;
}

bool
GtProject::saveProjectState(const GtProject& source, bool duplicate,
                            QDomElement& rootElement, QDomDocument& doc)
{
    const QDir target(path());
    const QDir original(source.path());
    auto directories = source.pimpl->stateDirectories;
    if (duplicate && !source.isOpen())
    {
        const auto manifest = readProjectData(original);
        if (manifest.isNull())
        {
            gtError() << tr(
                "Cannot read the source project state declarations.");
            return false;
        }
        directories =
            gt::detail::readProjectStateDirectories(manifest.documentElement());
    }

    if (duplicate)
    {
        QStringList paths;
        for (const auto& dir : directories)
        {
            const auto collision = std::any_of(
                paths.cbegin(), paths.cend(), [&dir](const auto& path) {
                    return gt::detail::projectStateDirectoriesOverlap(
                        path, dir.relativeDirectory);
                });
            if (!dir.valid || collision)
            {
                gtError().noquote()
                    << tr("Cannot copy an unknown or conflicting project state "
                          "declaration for '%1' (%2).")
                           .arg(dir.moduleId, dir.relativeDirectory);
                return false;
            }
            paths.append(dir.relativeDirectory);
        }
    }

    QSet<QString> saved;
    for (const auto& entry : gt::detail::projectStateRegistrations())
    {
        const auto& relative = entry.io.relativeDirectory;
        if (!source.pimpl->loadedStateDirectories.contains(relative)) continue;

        QString error;
        if (!canUseStateDirectory(
                entry, directories, original,
                source.pimpl->startedStateSaves.contains(relative)) ||
            (duplicate && !canUseStateDirectory(entry, {}, target)))
        {
            error = tr("Project state directory is unsafe or conflicts with "
                       "existing data.");
        }
        else
        {
            // Permit a retry if this saver created files before failing.
            pimpl->startedStateSaves.insert(relative);
            try
            {
                if (!entry.io.save(*this, QDir(target.filePath(relative))))
                    error = tr("Saver reported a failure.");
            }
            catch (const std::exception& exception)
            {
                error = tr("Saver threw an exception: %1")
                            .arg(QString::fromUtf8(exception.what()));
            }
            catch (...)
            {
                error = tr("Saver threw an unknown exception.");
            }

            if (error.isEmpty() &&
                !gt::detail::isSafeProjectStateTree(target, relative))
                error = tr("Saver produced an unsafe project state directory.");
        }

        if (!error.isEmpty())
        {
            gtError().noquote()
                << tr("Could not save project state for '%1' (%2): %3")
                       .arg(entry.moduleId, relative, error);
            return false;
        }

        saved.insert(relative);
        auto declaration =
            std::find_if(directories.begin(), directories.end(),
                         [&relative](const auto& dir) {
                             return dir.relativeDirectory == relative;
                         });
        if (declaration == directories.end())
            directories.append({entry.moduleId, relative, true, {}, {}});
        else
            declaration->moduleId = entry.moduleId;
    }

    if (duplicate)
    {
        for (const auto& dir : directories)
        {
            if (saved.contains(dir.relativeDirectory)) continue;

            if (!dir.valid || !gt::detail::copyProjectStateTree(
                                  original, target, dir.relativeDirectory))
            {
                gtError().noquote()
                    << tr("Could not copy project state for '%1' (%2).")
                           .arg(dir.moduleId, dir.relativeDirectory);
                return false;
            }
        }
    }

    gt::detail::writeProjectStateDirectories(rootElement, doc, directories);
    return true;
}

bool
GtProject::saveProjectOverallData()
{
    return saveProjectOverallData(nullptr);
}

bool
GtProject::saveProjectOverallData(const GtProject* duplicateSource)
{
    if (!isOpen())
    {
        return false;
    }

    gtDebug().noquote() << tr("Saving project '%1'...").arg(objectName());

    updateClassModuleIds();

    QDomDocument document;
    QDomProcessingInstruction header = document.createProcessingInstruction(
            QStringLiteral("xml"),
            QStringLiteral("version=\"1.0\" encoding=\"utf-8\""));
    document.appendChild(header);

    QDomElement rootElement =
            document.createElement(QStringLiteral("GTLAB"));

    rootElement.setAttribute(QStringLiteral("projectname"), objectName());
    rootElement.setAttribute(QStringLiteral("version"),
                             gtApp->version().toString());

    // footprint is derived from the modules that the project requires,
    // not from all modules loaded in the current GTlab environment
    QDomDocument footPrintDoc;
    GtFootprint footPrint = createProjectFootprint();
    footPrintDoc.setContent(footPrint.exportToXML(), true);

    rootElement.appendChild(footPrintDoc.documentElement());

    QDomElement commentElement =
            document.createElement(QStringLiteral("comment"));
    QDomText cTxt = document.createTextNode(pimpl->comment);
    commentElement.appendChild(cTxt);
    rootElement.appendChild(commentElement);

    saveModuleMetaData(rootElement, document);
    const auto& source = duplicateSource ? *duplicateSource : *this;
    if (!saveProjectState(source, duplicateSource != nullptr, rootElement,
                          document))
        return false;

    gt::xml::writeClassModuleMap(rootElement, document, pimpl->classModuleIds);

    if (!saveProcessData(rootElement, document))
    {
        return false;
    }

    saveLabelData(rootElement, document);

    document.appendChild(rootElement);

    QString filename = pimpl->path + QDir::separator() + mainFilename();

    if (!saveProjectFiles(filename, document)) return false;

    // Keep the closed-project selection at the last successful save, even
    // when subsequent edits are discarded on close.
    readModuleMetaData(rootElement);
    pimpl->stateDirectories =
        gt::detail::readProjectStateDirectories(rootElement);
    return true;
}

bool
GtProject::saveExternalizedObjectData()
{
    bool success{true};
    auto objects = findChildren<GtExternalizedObject*>();

    // force internalization of all objects
    if (pimpl->internalizeOnSave)
    {
        gtDebug() << "Internalizing object data...";

        int counter = 0;
        for (auto* obj : qAsConst(objects))
        {
            success &= obj->internalize();
            counter += obj->isFetched();
        }

        gtInfo() << tr("Successfully internalized") << counter
                 << tr("out of") << objects.count() << tr("objects!");

        return success;
    }

    if (!gtExternalizationManager->isExternalizationEnabled())
    {
        return true;
    }

    gtDebug() << "Saving externalized object data...";

    for (auto* obj : qAsConst(objects))
    {
        // only externalize the object if its not referenced as the data wont be
        // cleared otherwise and will be saved as memento
        if (obj->refCount() == 0)
        {
            success &= obj->externalize();
        }
    }

    return success;
}

void
GtProject::saveModuleMetaData(QDomElement& root, QDomDocument& doc)
{
    QDomElement modulesElement = doc.createElement(QStringLiteral("MODULES"));

    for (const QString& mid : moduleIds())
    {
        const auto originals =
            pimpl->moduleDeclarations.value(mid.toCaseFolded());
        const bool hasPackage = findPackage(mid);
        if (!hasPackage && !originals.isEmpty())
        {
            for (const auto& original : originals)
                modulesElement.appendChild(doc.importNode(original, true));
            continue;
        }

        QDomElement moduleElement = doc.createElement(QStringLiteral("MODULE"));
        moduleElement.setAttribute(QStringLiteral("name"), mid);
        if (hasPackage)
        {
            const auto version = gtApp->moduleVersion(mid);
            if (!version.isNull())
                moduleElement.setAttribute(QStringLiteral("version"),
                                           version.toString());
        }
        modulesElement.appendChild(moduleElement);
        // Alternate declarations share this slot but may carry unknown metadata.
        for (qsizetype i = 1; i < originals.size(); ++i)
            modulesElement.appendChild(doc.importNode(originals.at(i), true));
    }

    root.appendChild(modulesElement);
}

bool
GtProject::saveProcessData(QDomElement& /*root*/, QDomDocument& /*doc*/)
{
    const GtProcessData* pd = processData();

    if (pd)
    {
        return pd->save(path());
    }

    return true;
}

void
GtProject::saveLabelData(QDomElement& root, QDomDocument& doc)
{
    QDomElement ldElement = doc.createElement(QStringLiteral("LABELS"));

    GtLabelData* ld = labelData();

    if (ld)
    {
        foreach (const GtLabel* label, ld->findDirectChildren<GtLabel*>())
        {
            GtObjectMemento memento = label->toMemento();
            ldElement.appendChild(memento.documentElement());
        }
    }

    root.appendChild(ldElement);
}

QDomDocument
GtProject::readProjectData(const QDir& projectPath)
{
    return GtProjectIO::readProjectData(projectPath);
}

QList<GtLabel*>
GtProject::findLabelUsagesHelper(GtObject* obj, GtLabel* label)
{
    QList<GtLabel*> retval;

    QList<GtObject*> childs = obj->findDirectChildren<GtObject*>();

    foreach (GtObject* c, childs)
    {
        GtLabel* l = qobject_cast<GtLabel*>(c);

        if (l)
        {
            if (l->objectName() == label->objectName())
            {
                retval.append(l);
            }
        }
        else
        {
            retval.append(findLabelUsagesHelper(c, label));
        }
    }

    return retval;
}

void
GtProject::renameOldModuleFile(const QString& path, const QString& modId)
{
    const QDir dir(path);
    const auto current = moduleFilePath(dir, modId, moduleExtension());
    const auto legacy = moduleFilePath(dir, modId, mainFileExtension());
    if (legacy.isEmpty() || current.isEmpty() ||
        QFileInfo(legacy).fileName().compare(mainFilename(),
                                             Qt::CaseInsensitive) == 0)
        return;

    if (QFile::exists(legacy)) QFile::rename(legacy, current);
}


bool
GtProject::saveProjectFiles(const QString& filePath, const QDomDocument& doc)
{
    return GtProjectIO::saveProjectFiles(
        filePath,
        doc,
        projectSettings().ownObjectFileSerializationEnabled());
}

GtFootprint
GtProject::createProjectFootprint() const
{
    // determine the modules that the current project uses directly
    GtProjectDependencyAnalyzer analyzer(this);

    // resolve the complete set of modules that the project requires,
    // including transitive module dependencies
    const gt::Modules modules = gtApp ? gtApp->modules() : gt::Modules{};
    const auto requirements = modules.requirementsFor(
        QStringList(analyzer.directlyRequiredModuleIds().cbegin(),
                    analyzer.directlyRequiredModuleIds().cend()));

    QSet<QString> requiredModules{requirements.moduleIds.cbegin(),
                                  requirements.moduleIds.cend()};

    // entries that cannot be resolved must not lead to a pruning of the
    // previously stored footprint
    QSet<QString> unresolved{requirements.unresolved.cbegin(),
                             requirements.unresolved.cend()};
    unresolved.unite(analyzer.unknownUsedClassNames());

    // A declaration without an instantiated package may still have recoverable
    // data and dependencies, even if its package file is currently missing.
    const auto packageSelection = moduleIds();
    for (const QString& mid : packageSelection)
    {
        requiredModules.insert(mid);
        if (!findPackage(mid))
        {
            unresolved.insert(mid);
        }
    }

    // read the previously stored footprint to preserve version information
    QMap<QString, GtVersionNumber> oldModules;
    const QString oldFootprintData = readFootprint();
    if (!oldFootprintData.isEmpty())
    {
        oldModules = GtFootprint(oldFootprintData).modules();
    }

    QMap<QString, GtVersionNumber> moduleVersions;

    for (const QString& mid : requiredModules)
    {
        const bool unresolvedPackage =
            packageSelection.contains(mid) && !findPackage(mid);
        auto version =
            unresolvedPackage ? GtVersionNumber{} : modules.version(mid);
        if (version.isNull())
        {
            version = oldModules.value(mid, GtVersionNumber());
        }
        if (version.isNull() && unresolvedPackage)
        {
            version = GtVersionNumber(
                pimpl->moduleDeclarations.value(mid.toCaseFolded())
                    .value(0)
                    .attribute(QStringLiteral("version")));
        }
        moduleVersions.insert(mid, version);
    }

    // If the dependency metadata of a required module is unavailable, its
    // transitive dependency closure cannot be recomputed safely. In this
    // case, keep previously stored footprint entries that cannot be proven
    // unused because of the unresolved dependency. Once all required module
    // metadata is available again, a later save can fully recompute the
    // closure and remove stale entries.
    if (!unresolved.isEmpty())
    {
        gtDebug() << tr("Project footprint cannot be recalculated completely"
                        " (unresolved dependencies: %1).")
                         .arg(
                             QStringList(unresolved.cbegin(), unresolved.cend())
                                 .join(", "));

        for (auto it = oldModules.cbegin(); it != oldModules.cend(); ++it)
        {
            if (!moduleVersions.contains(it.key()))
            {
                moduleVersions.insert(it.key(), it.value());
            }
        }
    }

    return GtFootprint::fromProjectModules(moduleVersions);
}

void
GtProject::updateModuleFootprint(const QStringList& modIds)
{
    gtDebug() << "GtProject::updateModuleFootprint...";

    auto document = readProjectData(pimpl->path);
    if (document.isNull())
    {
        return;
    }

    QString filename = path() + QDir::separator() + mainFilename();

    QDomElement pdata = document.documentElement();
    QDomElement footprint = pdata.firstChildElement(
                QStringLiteral("env-footprint"));


    if (footprint.isNull())
    {
        return;
    }

    if (modIds.contains(GtFootprint::frameworkIdentificationString()))
    {
        QDomElement core_ver =
                footprint.firstChildElement(QStringLiteral("core-ver"));

        if (core_ver.isNull())
        {
            return;
        }

        QDomElement core_ver_new = document.createElement("core-ver");
        footprint.replaceChild(core_ver_new, core_ver);

        QDomText t = document.createTextNode(gtApp->version().toString());
        core_ver_new.appendChild(t);
    }

    QDomElement mods = footprint.firstChildElement(QStringLiteral("modules"));

    if (mods.isNull())
    {
        return;
    }

    QDomElement mod = mods.firstChildElement(QStringLiteral("module"));
    while (!mod.isNull())
    {
        QDomElement modIdEl = mod.firstChildElement(QStringLiteral("id"));
        QDomElement modVerEl = mod.firstChildElement(QStringLiteral("ver"));

        if (!modIdEl.isNull() && !modVerEl.isNull())
        {
            if (modIds.contains(modIdEl.text()))
            {
                gtDebug() << "updating footprint " << modIdEl.text() << "...";
                gtDebug() << "file " << filename << "...";
                gtDebug() << "  |-> old = " << modVerEl.text();
                gtDebug() << "  |-> new = "
                          << gtApp->moduleVersion(modIdEl.text()).toString();

                modVerEl.firstChild().setNodeValue(
                            gtApp->moduleVersion(modIdEl.text()).toString());
            }
        }

        mod = mod.nextSiblingElement(QStringLiteral("module"));
    }

    if (!gt::xml::writeDomDocumentToFile(filename, document, true))
    {
        gtError() << filename << QStringLiteral(": ")
                  << "Failed to save project data!";
    }
}

GtProject::~GtProject() = default;

void
GtProject::markOpen()
{
    pimpl->unresolvedModuleIds.clear();
    for (const auto& mid : pimpl->declaredModuleIds)
    {
        if (!findPackage(mid)) pimpl->unresolvedModuleIds.append(mid);
    }
    pimpl->isOpen = true;
}

void
GtProject::markClosed()
{
    pimpl->isOpen = false;
    pimpl->unresolvedModuleIds.clear();
    pimpl->loadedStateDirectories.clear();
    pimpl->startedStateSaves.clear();
    pimpl->stateErrors.clear();
    pimpl->stateDirectories.clear();
}

QMap<QString, QString>&
GtProject::classModuleIds()
{
    return pimpl->classModuleIds;
}

const QString&
GtProject::path() const
{
    return pimpl->path;
}

QString
GtProject::moduleDataPath(const QString &moduleId) const
{
    return moduleFilePath(QDir(path()), moduleId, moduleExtension());
}

bool
GtProject::isValid() const
{
    return pimpl->valid;
}

bool
GtProject::isOpen() const
{
    return pimpl->isOpen;
}

bool
GtProject::upgradesAvailable() const
{
    return pimpl->upgradesAvailable;
}

bool
GtProject::upgradeProject(const QString& newProjectFilePath)
{
    if (newProjectFilePath.isEmpty() || path() == newProjectFilePath)
    {
        gtDebug() << "backup and overwriting project data...";

        // upgrade project data in separate thread if possible
        gtApp->loadingProcedure(gt::makeLoadingHelper([this] {
            createBackup();
            upgradeProjectData();
        }));

        return true;
    }
    else
    {
        gtDebug() << "upgrading data as new project...";
        gtDebug() << "  |-> " << QFileInfo(newProjectFilePath).fileName();
        gtDebug() << "  |-> " << newProjectFilePath;

        auto newProject = GtProjectProvider::duplicateExistingProject(
            QDir(path()),
            QDir(newProjectFilePath),
            QFileInfo(newProjectFilePath).fileName()
            );

        if (!newProject)
        {
            gtError() << "Could not save project to new directory";
            return false;
        }

        gtApp->loadingProcedure(gt::makeLoadingHelper(
            [&newProject] { newProject->upgradeProjectData(); }));

        gtDataModel->newProject(newProject.release(), false);

        return true;
    }
}

GtProcessData*
GtProject::processData()
{
    return findDirectChild<GtProcessData*>(QStringLiteral("Process Data"));
}

GtProcessData const*
GtProject::processData() const
{
    return const_cast<GtProject*>(this)->processData();
}

GtLabelData*
GtProject::labelData()
{
    return findDirectChild<GtLabelData*>(QStringLiteral("Label Data"));
}

const GtLabelData*
GtProject::labelData() const
{
    return const_cast<GtProject*>(this)->labelData();
}

GtTask*
GtProject::findProcess(const QString& name)
{
    if (auto* pdata = processData())
    {
        return pdata->findProcess(name);
    }

    return nullptr;
}

const GtTask*
GtProject::findProcess(const QString& name) const
{
    return const_cast<GtProject*>(this)->findProcess(name);
}

QStringList
GtProject::taskIds() const
{
    auto const* pdata = processData();
    if (!pdata)
    {
        return {};
    }

    return gt::objectNames(pdata->currentProcessList());
}

QMap<QString, QStringList>
GtProject::fullTaskIds() const
{
    auto const* pdata = processData();
    if (!pdata)
    {
        return {};
    }

    QMap<QString, QStringList> retval;

    QStringList const groupIds = pdata->userGroupIds() +
                                 pdata->customGroupIds();

    for (QString const& group : groupIds)
    {
        retval.insert(group, gt::objectNames(pdata->processList(group)));
    }

    return retval;
}

GtPackage*
GtProject::findPackage(const QString& mid)
{
    // class name of package
    const QString pkgId = gtApp ? gtApp->modulePackageId(mid) : QString{};
    if (pkgId.isEmpty()) return nullptr;

    auto childs = findDirectChildren<GtPackage*>();
    auto iter = std::find_if(std::begin(childs), std::end(childs),
                 [&pkgId](const GtPackage* pkg) {
        return pkg->metaObject()->className() == pkgId;
    });

    return iter != std::end(childs) ? *iter : nullptr;
}

const GtPackage*
GtProject::findPackage(const QString& mid) const
{
    return const_cast<GtProject*>(this)->findPackage(mid);
}

const QStringList&
GtProject::moduleIds() const
{
    if (!isOpen()) return pimpl->declaredModuleIds;

    QStringList ids = pimpl->unresolvedModuleIds;
    for (const auto* package : findDirectChildren<GtPackage*>())
    {
        const auto mid = packageModuleId(*package);
        if (!mid.isEmpty() && !ids.contains(mid)) ids.append(mid);
    }
    if (pimpl->moduleIdsSnapshot != ids)
        pimpl->moduleIdsSnapshot = std::move(ids);
    return pimpl->moduleIdsSnapshot;
}

QString
GtProject::classModuleId(const QString& className) const
{
    return pimpl->classModuleIds.value(className);
}

int
GtProject::numberOfLabelUsages(GtLabel* label) const
{
    if (!label)
    {
        return -1;
    }

    return const_cast<GtProject*>(this)->findLabelUsages(label).size();
}

QList<GtLabel*>
GtProject::findLabelUsages(GtLabel* label)
{
    QList<GtLabel*> usages;

    if (!label)
    {
        return usages;
    }

    QList<GtPackage*> packages = findDirectChildren<GtPackage*>();

    foreach (GtPackage* package, packages)
    {
        usages.append(findLabelUsagesHelper(package, label));
    }

    return usages;
}

GtObjectMemento
GtProject::toProjectDataMemento()
{
    GtObjectGroup* group = new GtObjectGroup;
    group->setUuid(QStringLiteral("-"));

    QList<GtPackage*> packages = findDirectChildren<GtPackage*>();

    foreach (GtPackage* package, packages)
    {
        GtObject* obj = package->clone();

        if (obj)
        {
            group->appendChild(obj);
        }
    }

    GtObjectMemento memento = group->toMemento();

    delete group;

    return memento;
}

bool
GtProject::fromProjectDataMemento(GtObjectMemento& memento)
{
    if (memento.isNull())
    {
        return false;
    }

    auto group = memento.restore_unique<GtObjectGroup>(gtObjectFactory);

    if (!group)
    {
        return false;
    }

    QList<GtPackage*> packages = group->findDirectChildren<GtPackage*>();

    foreach (GtPackage* package, packages)
    {
        GtPackage* oldPkg = findDirectChild<GtPackage*>(package->objectName());

        if (!oldPkg)
        {
            return false;
        }

        oldPkg->fromMemento(package->toMemento());
    }

    return true;
}

bool
GtProject::renameProject(const QString& str)
{
    if (isOpen())
    {
        return false;
    }

    if (str.isEmpty())
    {
        return false;
    }

    if (str == objectName())
    {
        return false;
    }

    if (!gtApp->session())
    {
        return false;
    }

    if (gtApp->session()->projectIds().contains(str))
    {
        return false;
    }

    // rename project within project file
    QDomElement projectData = readProjectData(path()).documentElement();

    if (projectData.isNull())
    {
        return false;
    }

    projectData.setAttribute(QStringLiteral("projectname"), str);

    QDomDocument document;
    QDomProcessingInstruction header = document.createProcessingInstruction(
            QStringLiteral("xml"),
            QStringLiteral("version=\"1.0\" encoding=\"utf-8\""));
    document.appendChild(header);

    document.appendChild(projectData);

    QString filename = pimpl->path + QDir::separator() + mainFilename();

    QFile file(filename);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        gtWarning() << objectName() << QStringLiteral(": ")
                    << tr("Failed to save project data!");
        return false;
    }

    QTextStream stream(&file);
    stream << document.toString(5);

    file.close();

    setObjectName(str);

    acceptChanges();

    return true;
}

QString
GtProject::readFootprint() const
{
    QString filename = pimpl->path + QDir::separator() + mainFilename();

    QFile file(filename);

    if (!file.exists())
    {
        qWarning() << "WARNING: file does not exists!";
        qWarning() << " |-> " << filename;

        return QString();
    }

    QDomDocument document;

    QString errorStr;
    int errorLine;
    int errorColumn;

    if (!gt::xml::readDomDocumentFromFile(file, document, true, &errorStr,
                                          &errorLine, &errorColumn))
    {
        gtDebug() << tr("XML ERROR!") << " " << tr("line") << ": "
                  << errorLine << " " << tr("column") << ": "
                  << errorColumn << " -> " << errorStr;

        return QString();
    }

    QDomElement root = document.documentElement();

    if (root.isNull() || (root.tagName() != QLatin1String("GTLAB")))
    {
        gtDebug() << "ERROR: Invalid GTlab project file!";
        return QString();
    }

    QString retval;

    QDomElement ftprnt =
            root.firstChildElement(QStringLiteral("env-footprint"));

    if (ftprnt.isNull())
    {
        gtDebug() << "Footprint not found in project file!";
        return QString();
    }

    QTextStream stream(&retval);
    ftprnt.save(stream, 4);

    return retval;
}

QString
gt::project::backUpMessageFileName()
{
    return QStringLiteral("GTlabBackUpMessage.md");
}

QString
gt::project::backupDirPath(const GtProject& proj)
{
    return QDir(proj.path()).filePath(QLatin1String(detail::backupDirectory));
}
