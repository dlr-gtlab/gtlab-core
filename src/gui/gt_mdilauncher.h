/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 11.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#ifndef GTMDILAUNCHER_H
#define GTMDILAUNCHER_H

#include "gt_gui_exports.h"
#include "gt_guifactory.h"
#include "gt_guilauncher.h"
#include "gt_collectionregistry.h"
#include "gt_abstractobjectfactory.h"

#include <QObject>
#include <QPointer>
#include <QMap>
#include <QIcon>

#define gtMdiLauncher (GtMdiLauncher::instance())

class QTabWidget;
class QMdiSubWindow;
class GtMdiItem;
class GtCollectionInterface;
class GtAbstractCollectionSettings;
class GtQmlAction;
class GtGuiLayoutAdapter;

/**
 * @brief The GtMdiLauncher class
 */
class GT_GUI_EXPORT GtMdiLauncher : public QObject,
                                    protected GtAbstractObjectFactory
{
    friend class GtGuiModuleLoader;

    Q_OBJECT

public:
    /**
     * @brief instance
     * @return
     */
    static GtMdiLauncher* instance();

    /**
     * @brief setMdiArea
     * @param area
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiLauncher::setAdapter` instead "
                             "(no longer public API)")
    void setMdiArea(QTabWidget* area);

    /**
     * @brief Closes all active MDI items.
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::closeAll`")
    // cppcheck-suppress functionStatic
    void closeAll()
    {
        GtGuiLauncher::instance().closeAll();
    }

    /**
     * @brief Checks if all mdiItems are invokable and registers their
     * initial name
     * @param mdiItems
     * @return true on success
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "No replacement. No longer registers names.")
    // cppcheck-suppress functionStatic
    bool registerMdiWidgets(const QList<QMetaObject>& mdiItems);

    /**
     * @brief Returns the "open with" menu entry name for the launcher
     * @param classname The name of the MDI class
     *
     * @return The name. Returns the class name, if the menu name is not known
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::openWithMenuName`")
    // cppcheck-suppress functionStatic
    QString mdiOpenWithName(const QString& classname) const
    {
        return GtGuiFactory::instance().openWithMenuName(classname);
    }

    /**
     * @brief dockWidgetIds
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::knownDockWidgets`")
    // cppcheck-suppress functionStatic
    QStringList dockWidgetIds()
    {
        return GtGuiFactory::instance().knownDockWidgets();
    }

    /**
     * @brief Returns meta object of dock widget.
     * @param dock widget identification string
     * @return dock widget meta object
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::dockWidget`")
    // cppcheck-suppress functionStatic
    QMetaObject dockWidget(const QString& id)
    {
        const QMetaObject* dock = GtGuiFactory::instance().dockWidget(id);
        return dock ? *dock : QMetaObject{};
    }

    /**
     * @brief collectionIds
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtCollectionRegistry::collectionIds`")
    // cppcheck-suppress functionStatic
    QStringList collectionIds()
    {
        return GtCollectionRegistry::instance().collectionIds();
    }

    /**
     * @brief collectionIcon
     * @param id
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtCollectionRegistry::collectionIcon`")
    // cppcheck-suppress functionStatic
    QIcon collectionIcon(const QString& id)
    {
        return GtCollectionRegistry::instance().collectionIcon(id);
    }

    /**
     * @brief collectionStructure
     * @param id
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtCollectionRegistry::collectionStructure`")
    // cppcheck-suppress functionStatic
    QMap<QString, QMetaType::Type> collectionStructure(const QString& id)
    {
        return GtCollectionRegistry::instance().collectionStructure(id);
    }

    /**
     * @brief collection
     * @param id
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtCollectionRegistry::collection`")
    // cppcheck-suppress functionStatic
    GtCollectionInterface* collection(const QString& id)
    {
        return GtCollectionRegistry::instance().collection(id);
    }

    /**
     * @brief Calls print routine of current mdi window.
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::printCurrentWindow`")
    // cppcheck-suppress functionStatic
    void printCurrentWindow()
    {
        return GtGuiLauncher::instance().printCurrentWindow();
    }

    /**
     * @brief print
     * @param subWindow
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::print`")
    // cppcheck-suppress functionStatic
    void print(QWidget* widget)
    {
        return GtGuiLauncher::instance().print(widget);
    }

    /**
     * @brief Returns true if current gui item is printable.
     * @return Is printable
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiLauncher::isCurrentWindowPrintable`")
    // cppcheck-suppress functionStatic
    bool isCurrentWindowPrintable() const
    {
        return GtGuiLauncher::instance().isCurrentWindowPrintable();
    }

    /**
     * @brief Returns true if mdi item for given subwindow is printable.
     * @param subWindow
     * @return Is printable
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::isPrintable`")
    // cppcheck-suppress functionStatic
    bool isPrintable(QWidget* widget) const
    {
        return GtGuiLauncher::instance().isPrintable(widget);
    }

    /**
     * @brief Returns the toolbar actions of the currently opened MDI window,
     *        which need to be placed into the editor context of the main toolbar
     *
     * @param subWindow The widget of the currently opened tab (from the MDIItem)
     *
     * @return The list of actions
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::toolbarActions`")
    // cppcheck-suppress functionStatic
    std::vector<GtQmlAction*> toolbarActions(QWidget* widget) const
    {
        return GtGuiLauncher::instance().toolbarActions(widget);
    }

    /**
     * @brief registerDockWidget
     * @param metaObj - meta object of dockwidget to add
     * @return true in case of success, else false
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::registerDockWidget` "
                             "(no longer public API)")
    // cppcheck-suppress functionStatic
    bool registerDockWidget(QMetaObject metaObj);

    /** DEPRECATED API **/

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::makeGuiItem`")
    GtObject* newObject(const QString& className,
                        GtObject* parent = nullptr) override;

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::isKnownGuiItem`")
    bool knownClass(const QString& className) const override
    {
        return GtGuiFactory::instance().isKnownGuiItem(className);
    }

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::knownGuiItems`")
    QStringList knownClasses() const override
    {
        return GtGuiFactory::instance().knownGuiItems();
    }

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::moduleId`")
    QString moduleId(const QString& className) const override
    {
        return GtGuiFactory::instance().moduleId(className);
    }

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::isKnownGuiItem`")
    bool containsDuplicates(const QList<QMetaObject>& metaData) const override;

    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `gt::isDefaultConstructible` "
                             "(gt_qtutilities.h)")
    bool invokable(const QMetaObject& metaObj) const override
    {
        return gt::isDefaultConstructible(metaObj);
    }

    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::guiItem`")
    const QMetaObject* metaObject(const QString& clzName) const override
    {
        return GtGuiFactory::instance().guiItem(clzName);
    }

    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::guiItem()"
                             "->superClass()->className()`")
    QString superClassName(const QString& className) const override;

    GT_DEPRECATED_REMOVED_IN(
        2, 2,
        "use `gt::classHierarchy(*GtGuiFactory::guiItem())` "
        "(include `gt_qtutilities.h`)")
    QStringList classHierarchy(const QString& className) override;

    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::registerGuiItem` "
                             "(no longer public API)")
    bool registerClass(QMetaObject metaObj,
                       const QString& moduleIdent) override;

    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::unregisterGuiItem` "
                             "(no longer public API)")
    bool unregisterClass(const QMetaObject& metaObj) override;

    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::registerGuiItems` "
                             "(no longer public API)")
    bool registerClasses(const QList<QMetaObject>& metaData,
                         const QString& moduleIdent) override;

public slots:
    /**
     * @brief Attempts to open the GUI Item associated with the given class
     * name. If the GUI Item does not allow multiple instances and an instance
     * is already open, a nullptr is returned instead.
     * @param className Class name of the GUI Item to open
     * @param data Data object to pass to the GUI Item. Not all GUI Items
     * require a valid data object.
     * @param customId A custom id, which overrides the gui items id naming
     * rules. Gui items of the same class type that disallow multiple instances
     * with the same custom id will cause GTlab to open only a single instance.
     * The custom id will be name-mangled to only affect gui items of the same
     * class type and thus cannot be used for querying a gui item. Use
     * `GtMdiItem::currentId` instead.
     * @return The new gui item. Null if opening failed or an gui item was
     * already.
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::open`")
    // cppcheck-suppress functionStatic
    GtMdiItem* open(const QString& className, GtObject* data = nullptr,
                    const QString& customId = QString())
    {
        return GtGuiLauncher::instance().legacyOpen(className, data, customId);
    }

    /**
     * @brief Attempts to open the GUI Item associated with the given class
     * name. If the GUI Item does not allow multiple instances and an instance
     * is already open, a nullptr is returned instead.
     * @param className Class name of the GUI Item to open
     * @param customId A custom id, which overrides the gui items id naming
     * rules. Gui items of the same class type that disallow multiple instances
     * with the same custom id will cause GTlab to open only a single instance.
     * The custom id will be name-mangled to only affect gui items of the same
     * class type and thus cannot be used for querying a gui item. Use
     * `GtMdiItem::currentId` instead.
     * @return The new gui item. Null if opening failed or an gui item was
     * already.
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiLauncher::open`")
    // cppcheck-suppress functionStatic
    GtMdiItem* open(const QString& className, const QString& customId)
    {
        return GtGuiLauncher::instance().legacyOpen(className, nullptr,
                                                    customId);
    }

protected:
    /**
     * @brief dockWidgetsExists
     * @param metaData
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2, "use `GtGuiFactory::isKnownDockWidget`")
    // cppcheck-suppress functionStatic
    bool dockWidgetsExist(const QList<QMetaObject>& metaData);

    /**
     * @brief registerDockWidgets
     * @param metaData
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtGuiFactory::registerDockWidgets` "
                             "(no longer public API)")
    // cppcheck-suppress functionStatic
    bool registerDockWidgets(const QList<QMetaObject>& metaData);

    /**
     * @brief registerCollection
     * @param str
     * @param meta
     * @return
     */
    GT_DEPRECATED_REMOVED_IN(2, 2,
                             "use `GtCollectionRegistry::registerCollection` "
                             "(no longer public API)")
    // cppcheck-suppress functionStatic
    bool registerCollection(const QString& str, GtCollectionInterface* coll);

private:
    /**
     * @brief GtMdiLauncher
     * @param parent
     */
    explicit GtMdiLauncher(QObject* parent = nullptr);
    ~GtMdiLauncher();

    struct Impl;
    std::unique_ptr<Impl> pimpl;
};

#endif // GTMDILAUNCHER_H
