/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 29.07.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#ifndef GTPROJECT_H
#define GTPROJECT_H

#include "gt_core_exports.h"

#include <QStringList>
#include <QMap>
#include <memory>
#include <vector>

#include "gt_object.h"
#include "gt_session.h"
#include "gt_stringproperty.h"
#include "gt_filesystem.h"
#include <gt_projectsettings.h>

class QDomDocument;
class QXmlStreamWriter;
class QDomElement;
class GtProcessData;
class GtTask;
class GtProjectProvider;
class GtPackage;
class GtLabelData;
class GtLabel;
class GtVersionNumber;
class GtFootprint;

/**
 * @brief The GtProject class
 */
class GT_CORE_EXPORT GtProject : public GtObject
{
    Q_OBJECT

    friend class GtSession;
    friend class GtProjectProvider;
    friend class GtCoreDatamodel;
    friend class GtLoadProjectHelper;
    friend class GtSaveProjectHelper;
    friend class GtProjectUI;
    friend class GtProjectTestAccess;
    friend class GtProjectAnalyzer;
    friend class GtProjectDependencyAnalyzer;

public:
    /**
     * @brief ~GtProject
     */
    ~GtProject() override;

    /**
     * @brief Returns path to project directory on hard drive
     * @return path to project directory
     */
    const QString& path() const;

    /**
     * @brief Returns dataset storage location for given module.
     * @param moduleId Module identification string.
     * @return Storage location, or an empty string if the path is unsafe.
     */
    QString moduleDataPath(const QString& moduleId) const;

    /**
     * @brief Returns whether project data is successfully loaded or not
     * @return validation indicator
     */
    bool isValid() const;

    /**
     * @brief isOpen
     * @return
     */
    bool isOpen() const;

    /**
     * @brief Indicates whether upgrades are available for project data.
     * @return True if upgrades are available.
     */
    bool upgradesAvailable() const;


    /**
     * @brief processData
     * @return
     */
    GtProcessData* processData();
    GtProcessData const* processData() const;

    /**
     * @brief Returns project specific label data.
     * @return Label data.
     */
    GtLabelData* labelData();
    GtLabelData const* labelData() const;

    /**
     * @brief findProcess
     * @param val
     * @return
     */
    GtTask* findProcess(const QString& name);
    GtTask const* findProcess(const QString& name) const;

    /**
     * @brief Returns the names of all root tasks in the current task
     * @return String list of root task names
     */
    QStringList taskIds() const;

    /**
     * @brief Returns the names of all root tasks in the current task
     * @return String list of root task names
     */
    QMap<QString, QStringList> fullTaskIds() const;

    /**
     * @brief Returns the package specified by the module id
     * @param mid Module id
     * @return Package
     */
    GtPackage* findPackage(const QString& mid);
    const GtPackage* findPackage(const QString& mid) const;

    /**
     * @brief moduleIds
     * @return
     */
    const QStringList& moduleIds() const;

    /**
     * @brief Returns the module associated with a class used by the project.
     * @param className Class name to query.
     * @return Module identification or an empty string if class is unknown.
     */
    QString classModuleId(const QString& className) const;

    /**
     * @brief Returns number of label usages. Returns -1 if given label is
     * coruppted.
     * @param Label.
     * @return Number of label usages.
     */
    int numberOfLabelUsages(GtLabel* label) const;

    /**
     * @brief Returns all label usages.
     * @param Label.
     * @return Label usages.
     */
    QList<GtLabel*> findLabelUsages(GtLabel* label);

    /**
     * @brief toProjectDataMemento
     * @return
     */
    GtObjectMemento toProjectDataMemento();

    /**
     * @brief fromProjectDataMemento
     * @param memento
     * @return
     */
    bool fromProjectDataMemento(GtObjectMemento& memento);

    /**
     * @brief Renames project identification string within application and
     * project save file. If other project with same id exists, renaming fails.
     * @param str New projcet identification string
     * @return Whether project was renamed or not.
     */
    bool renameProject(const QString& str);

    /**
     * @brief Reads footprint out of project file.
     * @return Footprint
     */
    QString readFootprint() const;

    /**
     * @brief Returns user defined comment string.
     * @return User defined comment string.
     */
    QString comment() const;

    /**
     * @brief Sets user defined comment string.
     * @param comment New user defined comment string.
     */
    void setComment(const QString& comment);

    /**
     * @brief sets whether externalized objects should be internalized on save
     * @param value true if data should be internalized on save
     */
    void setInternalizeOnSave(bool value);

    /**
     * @brief eturns the identification strings of all modules for which at
     * least one upgrade is available.
     * @return List of module identification strings
     */
    QStringList availableModuleUpgrades() const;

    /**
     * @brief Gives a list of version numbers of all available upgrades of a
     * specific module.
     * @param moduleId identifications string of the module for which upgrades
     * are to be checked.
     * @return List of version numbers of upgrad routines.
     */
    QList<GtVersionNumber> availableUpgrades(const QString& moduleId) const;

    /**
     * @brief Triggers upgrade routine of project data.
     */
    void upgradeProjectData();

    /**
     * @brief Performs a full project upgrade including
     *
     *  - Backup
     *  - Project duplication
     *  - Data upgrade
     *
     *  The project is added to the current session after upgrade
     *
     * @param newProjectFilePath The path to store the new project. If empty,
     *                           a backup is created and the project
     *                           will be overwritten.
     * @return True on success
     */
    bool upgradeProject(const QString &newProjectFilePath);

    /**
     * @brief Generates a backup of all relevant project data. the backup is
     * stored in the project directory in a separate folder (/backup). A current
     * timestamp is used for identification.
     */
    void createBackup(const QString& message = {}) const;

    enum class RestoreStatus
    {
        Success = 0,
        ErrorNoBackupFound,
        ErrorCopyFailed
    };

    /**
     * @brief Restores the files of the project by the given backup
     *
     * The project must be closed before calling. Missing backups, open
     * projects, copy failures, invalid metadata, and project-name conflicts
     * return an error status.
     *
     * @return Restore status indicating success or the reason for failure.
     */
    RestoreStatus restoreBackupFiles(const QString& timestamp);

    struct ProjectMetaData
    {
        QString projectName;
    };

    /**
     * @brief Updates the project's metadata such as the project name
     * @param projectPath The path to the project
     * @param data
     * @return
     */
    static bool updateProjectMetaData(const QDir& projectPath,
                                      const ProjectMetaData& data);

    /**
     * @brief Returns filename of main GTlab project file
     * @return
     */
    static const QString mainFilename();

    /**
     * @brief Returns the file extension of main GTlab project file without a period
     * @return
     */
    static const QString mainFileExtension();

    /**
     * @brief Returns default extension of module files.
     * @return
     */
    static const QString moduleExtension();

    /// Prepares a new package for insertion through the data model.
    /// Returns an empty pointer and a translated error on failure.
    std::unique_ptr<GtPackage> createPackage(const QString& moduleId,
                                             QString& error) const;

    enum class PackageRestoreStatus
    {
        Success,
        NeedsVersionConfirmation,
        Failed
    };

    /// Restores the saved module package through the data model.
    /// Returns a translated error on failure.
    PackageRestoreStatus restorePackage(const QString& moduleId, QString& error,
                                        bool allowUnversioned = false);

    /**
     * @brief Read-only getter to the project settings
     */
    const GtProjectSettings& getProjectSettings() const;

    /**
     * @brief Returns a modifiable reference to the project settings.
     *
     * Use this to change the current project settings.
     */
    GtProjectSettings& projectSettings();

protected:
    /**
     * @brief Constructor
     * @param path
     */
    explicit GtProject(const QString& path);

    /**
     * @brief Sets module identification strings loaded by application.
     * @param list module identification strings
     */
    void setModuleIds(const QStringList& list);

    bool childAccepted(GtObject* child) override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl;

    /// marks the project as open
    void markOpen();
    /// marks the project as closed
    void markClosed();
    /// returns a map that maps classes to module ids
    QMap<QString, QString>& classModuleIds();

    /**
     * @brief loadMetaData
     * @return success
     */
    bool loadMetaData();

    /**
     * @brief Checks for available project data upgrades provided by framework
     * modules.
     * @return True if upgrades are available.
     */
    bool checkForUpgrades() const;

    /**
     * @brief readModuleMetaData
     * @param root element to start the read function from
     */
    void readModuleMetaData(const QDomElement& root);

    /// Updates class-to-module mappings from the current object tree.
    void updateClassModuleIds();

    /// Reads the objects to attach when opening the project.
    GtObjectList readProjectObjects();

    /**
     * @brief readProcessData
     * @return
     */
    GtObject* readProcessData();

    /**
     * @brief readLabelData
     * @return
     */
    GtObject* readLabelData(const GtObjectList& moduleData);

    /**
     * @brief readModuleData
     * @return
     */
    GtObjectList readModuleData();

    /**
     * @brief Loads module project state and records errors while opening the project.
     * @return Objects returned by successful loaders, ready for attachment.
     */
    std::vector<std::unique_ptr<GtObject>> readProjectState();

    /**
     * @brief Saves module project state and writes its directory declarations.
     * @param source Project that supplies the saved declarations and files.
     * Pass this project for a regular save or the original project for Save As.
     * @param root Root element that receives the directory declarations.
     * @param doc Document used to create the elements.
     * @return true on success, including when there is no state to save.
     */
    bool saveProjectState(const GtProject& source, QDomElement& root,
                          QDomDocument& doc);

    /**
     * @brief Returns the state load errors recorded when opening the project.
     * @return Recorded errors, or an empty list if no load failed.
     */
    const QStringList& projectStateErrors() const;

    /**
     * @brief saveModuleData
     * @return success
     */
    bool saveModuleData();

    /**
     * @brief Runs the module save hooks and writes the project manifest.
     * @return true on success.
     */
    bool saveProjectOverallData();
    bool saveProjectOverallData(const GtProject* duplicateSource);

    /**
     * @brief externalize all objects. If internalizeOnSave flag is set to true
     * all objects will be internalized instead.
     * @return success
     */
    bool saveExternalizedObjectData();

    /**
     * @brief saveModuleMetaData
     * @param root
     * @param doc
     */
    void saveModuleMetaData(QDomElement& root, QDomDocument& doc);

    /**
     * @brief saveProcessData
     * @param root
     * @param doc
     * @return success
     */
    bool saveProcessData(QDomElement& root, QDomDocument& doc);

    /**
     * @brief saveLabelData
     * @param root
     * @param doc
     */
    void saveLabelData(QDomElement& root, QDomDocument& doc);

    /**
     * @brief readProjectData
     * @return
     */
    static QDomDocument readProjectData(const QDir& projectPath);

    /**
     * @brief findLabelUsagesHelper
     * @param obj
     * @param label
     * @return
     */
    static QList<GtLabel*> findLabelUsagesHelper(GtObject* obj, GtLabel* label);

    /**
     * @brief renameOldModuleFile
     * @param path
     * @param modId
     */
    void renameOldModuleFile(const QString& path, const QString& modId);

    /**
     * @brief save project files
     * @param filePath : file path
     * @param doc : document
     * @return success
     */
    bool saveProjectFiles(const QString& filePath, const QDomDocument& doc);

    /**
     * @brief Updates module footprint version stored in project file.
     * New version matches the current module version of the framework.
     * @param modIds Module identification strings.
     */
    void updateModuleFootprint(const QStringList &modIds);

    /**
     * @brief Creates the footprint from modules required by project data.
     * Unresolved dependencies preserve the previously stored footprint entries.
     * @return Project-specific footprint
     */
    GtFootprint createProjectFootprint(const QDomElement& manifest,
                                       const GtProject& source) const;
};

namespace gt {

namespace project {

/**
 * @brief backUpMessageFileName
 * @return name of the file to store the backup message to
 */
GT_CORE_EXPORT QString backUpMessageFileName();

/**
 * @brief backupDirPath
 * @param proj
 * @return
 */
GT_CORE_EXPORT QString backupDirPath(const GtProject& proj);

enum CopyProjectFlags
{
    ForceOverwrite = 1, /// Forces overwriting existing project files
    IncludeBackups = 2, /// Include Backups while copying
    IgnoreBackupMd = 4  /// Do not copy backup message file
};

GT_CORE_EXPORT
filesystem::CopyStatus copyProjectData(const QDir& srcPath,
                const QDir& targetPath,
                int copyProjectFlags);


} // namespace project

} // namespace gt


#endif // GTPROJECT_H
