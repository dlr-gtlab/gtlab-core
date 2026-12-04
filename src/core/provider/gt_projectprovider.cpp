/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 13.10.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_projectprovider.h"
#include "gt_project.h"
#include "gt_logging.h"
#include "gt_coredatamodel.h"
#include "gt_propertyconnection.h"
#include "gt_footprint.h"
#include "gt_algorithms.h"
#include "gt_xmlexpr.h"
#include "gt_xmlutilities.h"
#include "gt_processdata.h"
#include "internal/gt_filesystem_p.h"
#include "internal/gt_projectlayout.h"
#include "internal/gt_projectstateio_p.h"

#include <QFile>
#include <QDir>
#include <QUuid>
#include <QDomDocument>

#include <algorithm>

GtProjectProvider::GtProjectProvider(QObject* parent) : QObject(parent),
    m_project(nullptr)
{
    //    m_pName = QStringLiteral("Hello Project");
    //    m_pPath = QStringLiteral("D:/temp/test");
}

GtProjectProvider::GtProjectProvider(const QString& filename,
                                     QObject* parent) :
    QObject(parent),
    m_project(nullptr)
{
    QFile file(filename);

    QFileInfo info(file);

    setSource(new GtProject(info.absolutePath()));
}

GtProjectProvider::GtProjectProvider(GtProject* project, QObject* parent) :
    QObject(parent)
{
    setSource(project);
}

void
GtProjectProvider::setSource(GtProject* project)
{
    if (project)
    {
        m_project = project;
        mapFromSource();
    }
}

GtProject*
GtProjectProvider::project()
{
    mapToSource();
    return m_project;
}

GtProject*
GtProjectProvider::duplicateProject(const QString& newId,
                                    const QString& newPath)
{
    if (!m_project)
    {
        return nullptr;
    }

    QString tmpId = m_pName;
    QString tmpPath = m_pPath;
    GtProject* tmpProject = m_project;

    m_pName = newId;
    m_pPath = newPath;
    m_project = nullptr;

    GtProject* retval = project();

    // Task groups are stored outside the project memento. Load them before
    // cloning so their tasks are included in the duplicate.
    if (auto pd = tmpProject->processData())
    {
        pd->initAllTaskGroups(tmpProject->path());
    }

    // copy objects
    foreach (GtObject* obj, tmpProject->findDirectChildren<GtObject*>())
    {
        GtObject* copiedObj = obj->clone();

        if (!copiedObj)
        {
            gtError() << tr("Could not copy object!");
            continue;
        }

        retval->appendChild(copiedObj);
    }

    // Re-establish property connections against the cloned object tree. UUIDs
    // remain unchanged, so their endpoints do not need remapping.
    foreach (GtObject* obj, retval->findChildren<GtObject*>())
    {
        if (auto* connection = qobject_cast<GtPropertyConnection*>(obj))
        {
            connection->makeConnection();
        }
    }

    QDir oldDirectory(tmpPath);
    QDir newDirectory(newPath);

    // Copy the project configuration without rewriting object UUIDs.
    QFile iniFile(oldDirectory.absoluteFilePath(QStringLiteral("project.ini")));

    if (iniFile.exists())
    {
        if (iniFile.open(QFile::ReadOnly | QFile::Text))
        {
            QTextStream in(&iniFile);
            QString content = in.readAll();

            QFile newIniFile(
                newDirectory.absoluteFilePath(QStringLiteral("project.ini")));

            if (newIniFile.open(QFile::WriteOnly | QFile::Text))
            {
                QTextStream out(&newIniFile);
                out << content;
            }
        }
    }

    // copy template files
    QDir oldPostDir(oldDirectory.absoluteFilePath(QStringLiteral("post")));
    QDir newPostDir(newDirectory.absoluteFilePath(QStringLiteral("post")));

    if (oldPostDir.exists())
    {
        // create new post dir if not exists
        if (!newPostDir.exists())
        {
            if (!newPostDir.mkpath(newPostDir.absolutePath()))
            {
                gtError() << "could not create copy of post directory";
                delete retval;
                return nullptr;
            }
        }

        QStringList postEntries =
                oldPostDir.entryList(QStringList() << QStringLiteral("*.post"));

        foreach (const QString& str, postEntries)
        {
            QFile postFile(oldPostDir.absoluteFilePath(str));

            postFile.copy(newPostDir.absoluteFilePath(str));
        }
    }


    // TODO: modify uuids and copy sqlite file

    retval->acceptChangesRecursively();

    m_pName = tmpId;
    m_pPath = tmpPath;
    m_project = tmpProject;

    // save task groups of the new project to disk
    if (auto pd = retval->processData())
    {
        pd->read(retval->path());
        pd->save(retval->path());
    }

    // A duplicate is prepared in memory, but it must be returned as a closed
    // project so it can follow the regular data-model open path. Persist the
    // prepared data first, then release it from the project object.
    retval->markOpen();
    // Save module packages before publishing the updated project.gtlab manifest.
    const bool saved =
        retval->saveModuleData() && retval->saveProjectOverallData(tmpProject);
    retval->markClosed();

    if (!saved)
    {
        delete retval;
        return nullptr;
    }

    qDeleteAll(retval->findDirectChildren<GtObject*>());
    retval->acceptChangesRecursively();

    return retval;
}

std::unique_ptr<GtProject>
GtProjectProvider::duplicateExistingProject(const QDir& projectPath,
                                            const QDir& newProjectPath,
                                            const QString& newProjectName)
{
    using namespace gt::filesystem;
    constexpr auto entries =
        QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
    const auto relativeTarget =
        projectPath.relativeFilePath(newProjectPath.absolutePath());
    if (relativeTarget == QLatin1String(".") || relativeTarget.isEmpty())
    {
        gtError() << tr("Cannot copy a project onto itself.");
        return nullptr;
    }
    const QFileInfo originalManifest(
        projectPath.filePath(GtProject::mainFilename()));
    if (originalManifest.isSymLink() || originalManifest.isJunction())
    {
        gtError() << tr("Cannot copy a linked project manifest.");
        return nullptr;
    }
    const auto manifest = GtProject::readProjectData(projectPath);
    if (manifest.isNull())
    {
        gtError() << tr("Could not read the source project manifest.");
        return nullptr;
    }

    const auto declarations =
        gt::detail::readProjectStateDirectories(manifest.documentElement());
    QStringList statePaths;
    int flags = gt::project::ForceOverwrite;
    if (declarations)
    {
        for (const auto& state : *declarations)
        {
            const auto& path = state.relativeDirectory;
            const QDir target(newProjectPath.filePath(path));
            if (!isSafeRelativeDirectory(projectPath, path) ||
                !isSafeRelativeDirectory(newProjectPath, path) ||
                (target.exists() && !target.isEmpty(entries)))
            {
                gtError()
                    << tr("Cannot safely copy project state directory '%1'.")
                           .arg(path);
                return nullptr;
            }
            statePaths.append(path);
        }
        // Copy state separately so ordinary files keep their existing selection.
        for (const auto& path : statePaths)
        {
            const QDir from(projectPath.filePath(path));
            const QDir to(newProjectPath.filePath(path));
            if (from.exists() &&
                copyDir(from, to, Recursive | CompletePortableTree) !=
                    CopyStatus::Success)
            {
                gtError() << tr("Could not copy project state directory '%1'.")
                                 .arg(path);
                return nullptr;
            }
        }
    }
    else
    {
        // With unknown ownership, preserve all files in an empty destination.
        if (newProjectPath.exists() && !newProjectPath.isEmpty(entries))
        {
            gtError() << tr(
                "Cannot copy unknown project state to a nonempty directory.");
            return nullptr;
        }
        flags |= gt::project::detail::completeProjectCopy;
    }

    if (!QDir::isAbsolutePath(relativeTarget) &&
        relativeTarget != QLatin1String("..") &&
        !relativeTarget.startsWith(QLatin1String("../")))
        statePaths.append(relativeTarget);
    const auto status = gt::project::detail::copyProjectData(
        projectPath, newProjectPath, flags, statePaths);
    if (status != CopyStatus::Success)
    {
        gtError() << tr("Could not copy project from '%1' to '%2'.")
                         .arg(projectPath.path(), newProjectPath.path());
        return nullptr;
    }

    // update project meta data. and of backups?
    GtProject::ProjectMetaData md;
    md.projectName = newProjectName;

    if (!GtProject::updateProjectMetaData(newProjectPath, md))
    {
        return nullptr;
    }

    auto newProjectFile = newProjectPath.path() + QDir::separator() +
                          GtProject::mainFilename();

    GtProjectProvider provider(newProjectFile);
    return std::unique_ptr<GtProject>(provider.project());
}

bool
GtProjectProvider::apply()
{
    if (!m_project)
    {
        gtError() << tr("could not apply changes") << QStringLiteral("!")
                  << QStringLiteral("(project == NULL)");
        return false;
    }

    if (m_project->isOpen())
    {
        return false;
    }

    if (!modifyFiles())
    {
        return false;
    }

    m_project->setModuleIds(m_pModules);

    return true;
}

const QString&
GtProjectProvider::projectName()
{
    return m_pName;
}

void
GtProjectProvider::setProjectName(const QString& val)
{
    if (val.isEmpty())
    {
        return;
    }

    m_pName = val;
}

const QString&
GtProjectProvider::projectPath()
{
    return m_pPath;
}

void
GtProjectProvider::setProjectPath(const QString& path)
{
    if (path.isEmpty())
    {
        return;
    }

    m_pPath = path;
}

const QStringList&
GtProjectProvider::projectModules()
{
    return m_pModules;
}

void
GtProjectProvider::setProjectModules(const QStringList& val)
{
    m_pModules = val;
}

bool
GtProjectProvider::projectFileExists(const QString& path)
{
    const QString mainFilename = path + QDir::separator() +
                                 GtProject::mainFilename();

    QFile file(mainFilename);

    // check existing project file
    return file.exists();
}

bool
GtProjectProvider::projectExistsInSession(const QString& id)
{
    auto ids = gtDataModel->projectIds();
    return std::find(std::begin(ids), std::end(ids), id) != std::end(ids);
}

void GtProjectProvider::mapFromSource()
{
    if (m_project)
    {
        m_pName = m_project->objectName();
        m_pPath = m_project->path();
        m_pModules = m_project->moduleIds();
    }
}

void
GtProjectProvider::mapToSource()
{
    if (m_project)
    {
        if (m_project->isOpen())
        {
            return;
        }

        m_project->setObjectName(m_pName);
    }
    else
    {
        if (generateFiles())
        {
            m_project = new GtProject(m_pPath);
            m_project->setObjectName(m_pName);

            if (!m_project->isValid())
            {
                delete m_project;
            }
        }
    }
}

bool
GtProjectProvider::generateFiles()
{
    if (m_pName.isEmpty() || m_pPath.isEmpty())
    {
        gtError() << "project name or project path is empty!";
        return false;
    }

    if (!generateMainProjectFile())
    {
        return false;
    }

    if (!generateModuleFiles())
    {
        return false;
    }

    return true;
}

bool
GtProjectProvider::modifyFiles()
{
    if (!m_project)
    {
        return false;
    }

    if (m_project->isOpen())
    {
        return false;
    }

    if (!modifyMainProjectFile())
    {
        return false;
    }

    foreach (const QString& modStrItem, m_pModules)
    {
        const QString filename = moduleFilename(modStrItem.toLower());

        if (filename.isEmpty())
        {
            gtError() << tr("could not generate module file")
                      << QStringLiteral("! ") << tr("empty file name")
                      << QStringLiteral("!");
            return false;
        }

        if (!QFile(filename).exists())
        {
            generateModuleFile(modStrItem.toLower());
        }
    }

    return true;
}

bool
GtProjectProvider::generateMainProjectFile()
{
    if (m_pName.isEmpty() || m_pPath.isEmpty())
    {
        gtError() << "project name or project path is empty!";
        return false;
    }

    const QString mainFilename = m_pPath + QDir::separator() +
                                 GtProject::mainFilename();

    QFile file(mainFilename);

    // check existing project file
    if (projectFileExists(m_pPath))
    {
        gtError() << "project file already exists in directory!";
        return false;
    }

    if (!QDir(m_pPath).exists())
    {
        if (!QDir().mkpath(m_pPath))
        {
            gtError() << "could not create path!" << " (" << m_pPath << ")";
            return false;
        }
    }

    QFile templateFile(QStringLiteral(":/templates/empty_project.xml"));

    if (!templateFile.open(QFile::ReadOnly | QFile::Text))
    {
        gtError() << "could not open template file!";
        return false;
    }

    // converting file content to string
    QTextStream in(&templateFile);
    QString data = in.readAll();

    QString str = QStringLiteral("<MODULE name=\"$$module$$\"/>");

    data.replace(QStringLiteral("$$projectname$$"), m_pName);

    // footprint
    GtFootprint footprint;

    data.replace(QStringLiteral("$$footprint$$"), footprint.exportToXML());

    QString modStr;

    // converting module meta data
    foreach (const QString& modStrItem, m_pModules)
    {
        QString tmpStr = str;
        modStr.append(tmpStr.replace(QStringLiteral("$$module$$"), modStrItem));
    }

    data.replace(QStringLiteral("$$modules$$"), modStr);

    templateFile.close();

    // write filled template to file
    if (!file.open(QFile::WriteOnly | QFile::Text))
    {
        gtError() << "could not generate project file!";
        return false;
    }

    QTextStream out(&file);
    out << data;
    file.close();

    return true;
}

bool
GtProjectProvider::modifyMainProjectFile()
{
    if (!m_project)
    {
        return false;
    }

    const QString mainFilename = m_pPath + QDir::separator() +
                                 GtProject::mainFilename();

    QFile file(mainFilename);

    if (!file.exists())
    {
        gtError() << "project file does not exists in directory!";
        return false;
    }

    QDomDocument document;

    QString errorStr;
    int errorLine;
    int errorColumn;

    if (!gt::xml::readDomDocumentFromFile(file, document, true, &errorStr,
                                          &errorLine, &errorColumn))
    {
        gtError() << tr("XML ERROR!") << " " << tr("line") << ": "
                  << errorLine << " " << tr("column") << ": "
                  << errorColumn << " -> " << errorStr;
        return false;
    }

    file.close();

    QDomElement root = document.documentElement();

    if (root.isNull() ||
            (root.tagName() != QLatin1String(gt::xml::S_GTLAB_TAG)))
    {
        gtError() << "ERROR: Invalid GTlab project file!";
        return false;
    }

    QDomElement modElement = root.firstChildElement(QStringLiteral("MODULES"));

    if (modElement.isNull())
    {
        gtError() << "ERROR: Invalid GTlab project file!";
        return false;
    }

    QDomElement me = modElement.firstChildElement(QStringLiteral("MODULE"));

    while (!me.isNull())
    {
        QString id = me.attribute(QStringLiteral("name"));

        gtDebug().verbose() << tr("Checking module '%1'...").arg(id);

        if (!m_pModules.contains(id))
        {
            // remove entry
            gtDebug().verbose() << tr("Removing child '%1'...").arg(id);
            modElement.removeChild(me);
        }

        me = me.nextSiblingElement(QStringLiteral("MODULE"));
    }

    // write filled template to file
    if (!file.open(QFile::WriteOnly | QFile::Text))
    {
        gtError() << tr("could not open module file!");
        return false;
    }

    QTextStream stream(&file);
    stream << document.toString(5);
    file.close();

    return true;
}

bool
GtProjectProvider::generateModuleFiles()
{
    if (m_pModules.isEmpty())
    {
        return true;
    }

    return std::all_of(std::begin(m_pModules), std::end(m_pModules), [this](const QString& modStrItem) {
        return generateModuleFile(modStrItem);
    });
}

bool
GtProjectProvider::generateModuleFile(const QString& id)
{
    if (m_pName.isEmpty() || m_pPath.isEmpty())
    {
        gtError() << "project name or project path is empty!";
        return false;
    }

    if (!QDir(m_pPath).exists())
    {
        if (!QDir().mkpath(m_pPath))
        {
            gtError() << "could not create path!" << " (" << m_pPath << ")";
            return false;
        }
    }

    QFile templateFile(QStringLiteral(":/templates/empty_module.xml"));

    if (!templateFile.open(QFile::ReadOnly | QFile::Text))
    {
        gtError() << "could not open template file!";
        return false;
    }

    // converting file content to string
    QTextStream in(&templateFile);
    QString data = in.readAll();

    data.replace(QStringLiteral("MODULE_PACKAGE_ROOT"),
                 QLatin1String(gt::xml::S_GTLABMODULE_TAG));
    data.replace(QStringLiteral("$$uuid$$"),
                 QUuid::createUuid().toString());

    const QString filename = moduleFilename(id.toLower());

    if (filename.isEmpty())
    {
        gtError() << tr("could not generate module file")
                  << QStringLiteral("! ") << tr("empty file name")
                  << QStringLiteral("!");
        return false;
    }

    QFile file(filename);

    if (file.exists())
    {
        gtError() << tr("could not generate module file")
                  << QStringLiteral("! ") << tr("file already exists")
                  << QStringLiteral("!");
        return false;
    }

    // write filled template to file
    if (!file.open(QFile::WriteOnly | QFile::Text))
    {
        gtError() << "could not generate module file!";
        return false;
    }

    QTextStream out(&file);
    out << data;
    file.close();

    return true;
}

QString
GtProjectProvider::moduleFilename(const QString& id)
{
    if (m_pPath.isEmpty())
    {
        return QString();
    }

    if (id.isEmpty())
    {
        return QString();
    }

    return m_pPath + QDir::separator() + id.toLower() + "." +
           GtProject::moduleExtension();
}
