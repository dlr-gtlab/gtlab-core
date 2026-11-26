/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 29.07.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QDomDocument>
#include <QXmlStreamWriter>
#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QSet>

#include "gt_project.h"
#include "gt_projectfileextensions_p.h"
#include "gt_coredatamodel.h"
#include "gt_processdata.h"
#include "gt_projectprovider.h"
#include "gt_task.h"
#include "gt_objectfactory.h"
#include "gt_objectmemento.h"
#include "gt_coreapplication.h"
#include "gt_package.h"
#include "gt_labeldata.h"
#include "gt_label.h"
#include "gt_xmlutilities.h"
#include "gt_footprint.h"
#include "gt_versionnumber.h"
#include "internal/gt_projectio.h"
#include "gt_logging.h"
#include "gt_externalizedobject.h"
#include "gt_externalizationmanager.h"
#include "gt_projectanalyzer.h"
#include "gt_xmlutilities.h"
#include "gt_qtutilities.h"
#include "gt_filesystem.h"
#include "gt_abstractloadinghelper.h"
#include "gt_batchsaver.h"
#include "gt_projectdependencyanalyzer.h"

#include "internal/gt_moduleupgrader.h"

#include <QTemporaryDir>

#include <cassert>

namespace
{

gt::xml::ClassModuleMap
taskClassModuleIds(const QString& projectPath)
{
    gt::xml::ClassModuleMap result;
    QDirIterator files(projectPath + QDir::separator() + QStringLiteral("tasks"),
                       {QStringLiteral("*.gttask")}, QDir::Files,
                       QDirIterator::Subdirectories);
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

    /// List of all project module ids
    QStringList moduleIds;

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
    if (isOpen())
    {
        // TODO: set ne module ids for opened project
    }
    else
    {
        pimpl->moduleIds = list;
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
    pdir.setNameFilters(QStringList() << QStringLiteral("*.gtmod"));

    QStringList entryList;

    for (auto const& modFiles : pdir.entryList(QDir::Files))
    {
        entryList << pdir.absoluteFilePath(modFiles);
    }

    entryList << pdir.absoluteFilePath(mainFilename());

    //exted list with task files
    QString tasksPath = pimpl->path + "/tasks";
    QDirIterator it(tasksPath,
                    QStringList() << "*.gttask",
                    QDir::Files,
                    QDirIterator::Subdirectories);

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

    QString reString;
    if (copyProjectFlags & IgnoreBackupMd)
    {
        reString += R"(^(?!GTlabBackUpMessage.md$).*)";
    }
    if (!(copyProjectFlags & IncludeBackups))
    {
        reString += R"(^(?!backup\/.*$).*)";
    }

    QRegularExpression regex(reString);
    return filesystem::copyDir(projectDir, targetDir, copyDirFlags, regex);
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

void
GtProject::createBackup(QString const& message) const
{
    if (!isValid())
    {
        return;
    }

    QDir pdir(pimpl->path);

    assert(pdir.exists());

    QString timeStamp = QDateTime::currentDateTime().toString(
                "yyyyMMddhhmmss");

    QDir bdir(gt::project::backupDirPath(*this) + QDir::separator() + timeStamp);

    if (bdir.exists())
    {
        gtError() << "backup folder already exists!";
        return;
    }

    if (!bdir.mkpath("."))
    {
        gtError() << "could not create backup path!";
        return;
    }

    // backup all project files,
    // do not force overwrite and don't include backup directories
    if (gt::project::copyProjectData(pdir, bdir, 0) !=
        gt::filesystem::CopyStatus::Success)
    {
        gtError() << "Error while copying project files";
    }

    // backup project file
    QFile file(pdir.absoluteFilePath(mainFilename()));
    file.copy(bdir.absoluteFilePath(mainFilename()));

    if (!message.isEmpty())
    {
        QFile messageFile(bdir.absoluteFilePath(
                              gt::project::backUpMessageFileName()));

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
QStringList
projectExtensionDirectories(const QDomElement& root)
{
    QStringList directories;
    const auto container = root.firstChildElement(QStringLiteral("PROJECTFILES"));
    for (auto entry = container.firstChildElement(QStringLiteral("DIRECTORY"));
         !entry.isNull();
         entry = entry.nextSiblingElement(QStringLiteral("DIRECTORY")))
    {
        const auto directory = entry.attribute(QStringLiteral("name"));
        if (gt::detail::validProjectExtensionDirectory(directory))
        {
            directories.append(directory);
        }
    }
    directories.removeDuplicates();
    return directories;
}

QString
extensionObjectName(const QString& directory)
{
    return QStringLiteral("Project files: ") + directory;
}
}

GtProject::RestoreStatus
GtProject::restoreBackupFiles(const QString& timeStamp)
{
    using S = GtProject::RestoreStatus;

    assert(!isOpen());

    QDir projectDir(path());
    assert(projectDir.exists());

    QDir backupDir(path() + QDir::separator() + "backup" + QDir::separator() +
                   timeStamp);

    if (!backupDir.exists())
    {
        gtError().nospace().noquote()
            << "Backup folder '" << timeStamp << "' not found";
        return S::ErrorNoBackupFound;
    }

    auto directories =
        projectExtensionDirectories(readProjectData(projectDir).documentElement());
    directories.append(
        projectExtensionDirectories(readProjectData(backupDir).documentElement()));
    directories.removeDuplicates();

    QString managedFiles = QStringLiteral(
        R"(^[\w\s\-{}]+\.(gtlab|gtmod)$|^tasks\/[\w\s\-{}\/]+\.gttask$)");
    for (const auto& directory : directories)
    {
        managedFiles += QStringLiteral("|^") +
            QRegularExpression::escape(directory) + QStringLiteral("/.+$");
    }
    const QRegularExpression projectModuleTasksRex(managedFiles);
    auto projectFiles = gt::filesystem::directoryEntries(projectDir, true,
                                                         projectModuleTasksRex);

    auto moveRelativePath = [](const QDir& srcDir,
                               const QDir& targetDir,
                               const QString& rel) -> bool
    {
        const QString dst = targetDir.filePath(rel);
        const QString src = srcDir.filePath(rel);

        QFileInfo dstInfo(dst);
        if (!QDir().mkpath(dstInfo.dir().absolutePath())) return false;
        return QFile::rename(src, dst);
    };

    auto isLocal = [](const QDir& base, const QString& relative) {
        QString path = base.absolutePath();
        for (const auto& part : relative.split(QLatin1Char('/')))
        {
            if (part.isEmpty() || part == QStringLiteral(".") ||
                part == QStringLiteral("..") || part.contains(QLatin1Char(':')))
            {
                return false;
            }
            path += QLatin1Char('/') + part;
            if (QFileInfo(path).isSymLink()) return false;
        }
        return true;
    };

    QTemporaryDir temp(projectDir.filePath(QStringLiteral(".restore-XXXXXX")));
    if (!temp.isValid())
    {
        gtError() << "Failed to create temporary directory";
        return S::ErrorCopyFailed;
    }

    const QDir incoming(temp.filePath(QStringLiteral("incoming")));
    const QDir originals(temp.filePath(QStringLiteral("originals")));
    if (gt::project::copyProjectData(backupDir, incoming,
                                     gt::project::IgnoreBackupMd) !=
        gt::filesystem::CopyStatus::Success)
    {
        return S::ErrorCopyFailed;
    }

    const auto incomingFiles = gt::filesystem::directoryEntries(incoming, true);
    for (const auto& file : incomingFiles)
    {
        const QFileInfo destination(projectDir.filePath(file));
        if (!isLocal(projectDir, file) || destination.isDir())
        {
            return S::ErrorCopyFailed;
        }
        if (destination.exists()) projectFiles.append(file);
    }
    projectFiles.removeDuplicates();

    QStringList stashed;
    QStringList installed;
    auto rollback = [&]() {
        bool restored = true;
        for (const auto& file : installed)
        {
            if (!QFile::remove(projectDir.filePath(file))) restored = false;
        }
        for (const auto& file : stashed)
        {
            if (!moveRelativePath(originals, projectDir, file)) restored = false;
        }
        if (!restored)
        {
            temp.setAutoRemove(false);
            gtError() << tr("Could not restore original files from %1.").arg(temp.path());
        }
        return S::ErrorCopyFailed;
    };

    for (const auto& file : projectFiles)
    {
        if (!isLocal(projectDir, file) || !moveRelativePath(projectDir, originals, file))
        {
            return rollback();
        }
        stashed.append(file);
    }
    for (const auto& file : incomingFiles)
    {
        if (!moveRelativePath(incoming, projectDir, file)) return rollback();
        installed.append(file);
    }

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
    pimpl->moduleIds.clear();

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

        if (mid.isEmpty())
        {
            gtWarning() << objectName() << ": " <<  tr("Invalid module found!");
        }
        else if (pimpl->moduleIds.contains(mid))
        {
            gtWarning() << objectName() << ": "
                        <<  tr("Multiple module definition!")
                        << " (" << mid << ")";
        }
        else
        {
            if (!gtApp->moduleIds().contains(mid))
            {
                gtWarning().nospace() << objectName() << ": "
                                      << tr("Unknown module: ") << mid;
            }
            pimpl->moduleIds << mid;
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

GtObject*
GtProject::readProcessData()
{
    GtProcessData* data = new GtProcessData;
    data->setFactory(gtObjectFactory);
    data->setDefault(true);
    data->read(path());

    return data;
}

GtObjectList
GtProject::readFileExtensionData()
{
    GtObjectList data;
    for (const auto& extension : gt::detail::projectFileExtensions())
    {
        const QDir directory{QDir(path()).filePath(extension.directory)};
        if (QFileInfo(directory.path()).isSymLink())
        {
            gtWarning() << tr("Ignoring symbolic link in project data")
                        << directory.absolutePath();
            continue;
        }
        auto object = extension.load(directory);
        if (object)
        {
            object->setObjectName(extensionObjectName(extension.directory));
            object->setDefault(true);
            object->setUserHidden(true);
            object->setFactory(gtObjectFactory);
            data.append(object.release());
        }
    }
    return data;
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
    GtObjectList retval;

    foreach (const QString& mid, pimpl->moduleIds)
    {
        if (!gtApp->moduleIds().contains(mid))
        {
            continue;
        }

        QString packageId = gtApp->modulePackageId(mid);
        if (packageId.isEmpty())
        {
            gtWarning() << objectName() << ": "
                        << tr("Module has no datamodel interface!")
                        << " (" << mid << ")";
            continue;
        }

        // check for old module file and rename it
        renameOldModuleFile(pimpl->path, mid);

        QString filename = pimpl->path + QDir::separator() + mid.toLower() +
                           "." + moduleExtension();

        QFile file(filename);

        if (!file.exists())
        {
            gtWarning() << objectName() << ": "
                      << tr("GTlab module file not found!") << "(" << mid
                      << ")";
            continue;
        }

        QStringList warnings;
        QDomDocument document = gt::xml::loadProjectXmlWithLinkedObjects(
            filename, &warnings
            );

        if (!warnings.isEmpty())
        {
            for (auto&& warn : warnings) gtWarning() << warn;
        }

        if (document.isNull() || document.documentElement().isNull())
        {
            continue;
        }

        QDomElement root = document.documentElement();

        if (root.isNull() || (root.tagName() != QLatin1String("GTLABMODULE")))
        {
            gtWarning() << tr("Invalid GTlab module file!");
            continue;
        }

        const QString uuid = root.attribute(QStringLiteral("uuid"));

        if (uuid.isEmpty())
        {
            gtWarning() << tr("Invalid GTlab module file!");
            continue;
        }

        // update class module id map
        gt::insertMissingInto(pimpl->classModuleIds,
                              gt::xml::takeClassModuleMap(root));

        GtObject* obj = gtObjectFactory->newObject(packageId);

        if (!obj)
        {
            gtWarning() << objectName() << ": "
                        << tr("Failed to create module package!")
                        << " (" << mid << ")";
            continue;
        }

        GtPackage* package = qobject_cast<GtPackage*>(obj);

        if (!package)
        {
            gtWarning() << objectName() << ": "
                        << tr("Failed to create module package!")
                        << " (" << mid << ")";
            continue;
        }

        package->setUuid(uuid);

        if (!package->readData(root) ||
            !package->readMiscData(QDir(pimpl->path)))
        {
            gtWarning() << objectName() << ": "
                        << tr("Failed to read module data!")
                        << " (" << mid << ")";
            continue;
        }

        // externalized object must be initialized
        gtExternalizationManager->initExternalizedObjects(*package);

        retval.append(obj);
    }

    return retval;
}

bool
GtProject::saveModuleData()
{
    if (!isOpen())
    {
        return false;
    }

    // externalize or internalize objects accordingly
    if (!saveExternalizedObjectData())
    {
        gtWarning() << tr("Failed to save all externalized object data!");
        // saving may continue
    }

    foreach (const QString& mid, pimpl->moduleIds)
    {
        gtDebug().noquote() << tr("saving module data")
                           << QStringLiteral("\"") + mid +
                              QStringLiteral("\" ...");

        GtPackage* package = findPackage(mid);

        if (!package)
        {
            gtWarning().noquote()
                    << tr("Failed to save module data!")
                    << QStringLiteral("(\"") + mid + QStringLiteral("\")");
            continue;
        }

        QDomDocument document;
        QDomProcessingInstruction header = document.createProcessingInstruction(
                QStringLiteral("xml"),
                QStringLiteral("version=\"1.0\" encoding=\"utf-8\""));
        document.appendChild(header);

        QDomElement rootElement =
                document.createElement(QStringLiteral("GTLABMODULE"));

        rootElement.setAttribute(QStringLiteral("uuid"), package->uuid());

        document.appendChild(rootElement);

        if (!package->saveData(rootElement, document) ||
            !package->saveMiscData(QDir(pimpl->path)))
        {
            gtWarning().noquote()
                    << tr("Failed to save module data!")
                    << QStringLiteral("(\"") + mid + QStringLiteral("\")");
            continue;
        }

        const auto moduleMappings = gt::xml::classModuleMapForObjects(
            pimpl->classModuleIds, rootElement);
        gt::xml::writeClassModuleMap(rootElement, document, moduleMappings);

        QString filename = pimpl->path + QDir::separator() + mid.toLower() +
                           "." + moduleExtension();

        if (!saveProjectFiles(filename, document))
        {
            gtWarning() << "\t |->" << mid;
            continue;
        }
    }

    return true;
}

bool
GtProject::saveProjectOverallData()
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

    auto directories = projectExtensionDirectories(
        readProjectData(pimpl->path).documentElement());
    const auto extensions = gt::detail::projectFileExtensions();
    for (const auto& extension : extensions)
    {
        if (findDirectChild<GtObject*>(extensionObjectName(extension.directory)))
        {
            directories.append(extension.directory);
        }
    }
    directories.removeDuplicates();
    if (!directories.isEmpty())
    {
        auto files = document.createElement(QStringLiteral("PROJECTFILES"));
        for (const auto& directory : directories)
        {
            auto entry = document.createElement(QStringLiteral("DIRECTORY"));
            entry.setAttribute(QStringLiteral("name"), directory);
            files.appendChild(entry);
        }
        rootElement.appendChild(files);
    }

    gt::xml::writeClassModuleMap(rootElement, document, pimpl->classModuleIds);

    if (!saveProcessData(rootElement, document))
    {
        return false;
    }

    saveLabelData(rootElement, document);

    document.appendChild(rootElement);

    QString filename = pimpl->path + QDir::separator() + mainFilename();

    if (!saveProjectFiles(filename, document)) return false;

    // Record managed directories before an extension creates or replaces files.
    for (const auto& extension : extensions)
    {
        const auto* object =
            findDirectChild<GtObject*>(extensionObjectName(extension.directory));
        if (!object) continue;

        const QDir directory{QDir(path()).filePath(extension.directory)};
        if (QFileInfo(directory.path()).isSymLink() ||
            !extension.save(*object, directory))
        {
            gtError() << tr("Could not save project directory")
                      << directory.absolutePath();
            return false;
        }
    }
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

    foreach (const QString& mid, pimpl->moduleIds)
    {
        QDomElement moduleElement = doc.createElement(QStringLiteral("MODULE"));
        moduleElement.setAttribute(QStringLiteral("name"), mid);
        moduleElement.setAttribute(QStringLiteral("version"),
                                   gtApp->moduleVersion(mid).toString());
        modulesElement.appendChild(moduleElement);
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
    QString filename = path + QDir::separator() + modId.toLower() +
                       + "." + mainFileExtension();

    QFile file(filename);

    if (!file.exists())
    {
        // no old module files found - everything ok
        return;
    }

    file.rename(path + QDir::separator() + modId.toLower() + "." +
                moduleExtension());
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

    // Data of a selected module that is not materialized in memory (e.g.
    // because the module is currently not available) cannot be scanned for
    // used classes. As long as the module data file exists on disk, treat
    // the module as required and unresolved, so that its footprint entry
    // is preserved instead of being silently dropped.
    for (const QString& mid : moduleIds())
    {
        if (requiredModules.contains(mid))
        {
            continue;
        }

        const QString moduleFile = path() + QDir::separator() + mid.toLower() +
                                   QStringLiteral(".") + moduleExtension();

        if (QFile::exists(moduleFile) && !findPackage(mid))
        {
            requiredModules.insert(mid);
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
        // prefer the version known to the current environment
        GtVersionNumber version = modules.version(mid);

        // a required but currently unavailable module keeps its previously
        // stored version (if known). A module version is never invented.
        if (version.isNull())
        {
            version = oldModules.value(mid, GtVersionNumber());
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
    pimpl->isOpen = true;
}

void
GtProject::markClosed()
{
    pimpl->isOpen = false;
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
    return path() + QDir::separator() + moduleId.toLower() + "." +
            GtProject::moduleExtension();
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
            gtApp->loadingProcedure(gt::makeLoadingHelper([this]() {
                                        createBackup();
                                        upgradeProjectData();
                                    }).get());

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

        gtApp->loadingProcedure(gt::makeLoadingHelper([&newProject]() {
                                    newProject->upgradeProjectData();
                                }).get());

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
    QString pkgId{ gtApp->modulePackageId(mid) };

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
    return pimpl->moduleIds;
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
    return {proj.path() + QDir::separator() + "backup"};
}
