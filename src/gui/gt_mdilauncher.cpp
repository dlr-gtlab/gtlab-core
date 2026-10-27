/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 11.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QCoreApplication>
#include "gt_mdilauncher.h"
#include "gt_mdiitem.h"
#include "gt_collectioninterface.h"
#include "gt_tabwidget.h"
#include "gt_collectionregistry.h"
#include "gt_guifactory.h"
#include "gt_guilayoutadapter.h"
#include "gt_guilauncher.h"
#include "gt_guitablayoutadapter.h"
#include "gt_logging.h"

struct GtMdiLauncher::Impl
{
};

GtMdiLauncher::GtMdiLauncher(QObject* parent) :
    QObject(parent),
    pimpl(nullptr)
{ }

GtMdiLauncher::~GtMdiLauncher() = default;

GtMdiLauncher*
GtMdiLauncher::instance()
{
    static GtMdiLauncher* retval = nullptr;
    if (!retval)
    {
        retval = new GtMdiLauncher(qApp);
    }
    return retval;
}

void
GtMdiLauncher::closeAll()
{
    GtGuiLauncher::instance().closeAll();
}

void
GtMdiLauncher::setMdiArea(QTabWidget* area)
{
    auto* tab = qobject_cast<GtTabWidget*>(area);
    if (!tab) return;

    GtGuiLauncher::instance().setAdapter(
        std::make_unique<GtGuiTabLayoutAdapter>(*tab));
}

QString
GtMdiLauncher::mdiOpenWithName(const QString& className) const
{
    return GtGuiFactory::instance().openWithMenuName(className);
}

QStringList
GtMdiLauncher::collectionIds()
{
    return GtCollectionRegistry::instance().collectionIds();
}

QIcon
GtMdiLauncher::collectionIcon(const QString& id)
{
    return GtCollectionRegistry::instance().collectionIcon(id);
}

QMap<QString, QMetaType::Type>
GtMdiLauncher::collectionStructure(const QString& id)
{
    return GtCollectionRegistry::instance().collectionStructure(id);
}

GtCollectionInterface*
GtMdiLauncher::collection(const QString& id)
{
    return GtCollectionRegistry::instance().collection(id);
}

bool
GtMdiLauncher::registerCollection(const QString& str,
                                  GtCollectionInterface* coll)
{
    return GtCollectionRegistry::instance().registerCollection(str, coll);
}

void
GtMdiLauncher::printCurrentWindow()
{
    return GtGuiLauncher::instance().printCurrentWindow();
}

void
GtMdiLauncher::print(QWidget* widget)
{
    return GtGuiLauncher::instance().print(widget);
}

bool
GtMdiLauncher::isCurrentWindowPrintable() const
{
    return GtGuiLauncher::instance().isCurrentWindowPrintable();
}

bool
GtMdiLauncher::registerMdiWidgets(const QList<QMetaObject> &mdiItems)
{
    // GuiFactory registers objects names previously registered here
    return gt::areDefaultConstructible(mdiItems);
}

bool
GtMdiLauncher::isPrintable(QWidget* widget) const
{
    return GtGuiLauncher::instance().isPrintable(widget);
}

std::vector<GtQmlAction*>
GtMdiLauncher::toolbarActions(QWidget* widget) const
{
    return GtGuiLauncher::instance().toolbarActions(widget);
}

GtMdiItem*
GtMdiLauncher::open(const QString& className, GtObject* data,
                    const QString& customId)
{
    return GtGuiLauncher::instance().legacyOpen(className, data, customId);
}

GtMdiItem*
GtMdiLauncher::open(const QString& className, const QString& customId)
{
    return open(className, nullptr, customId);
}


QStringList
GtMdiLauncher::dockWidgetIds()
{
    return GtGuiFactory::instance().knownDockWidgets();
}

QMetaObject
GtMdiLauncher::dockWidget(const QString& id)
{
    const QMetaObject* dock = GtGuiFactory::instance().dockWidget(id);
    return dock ? *dock : QMetaObject{};
}

bool
GtMdiLauncher::registerDockWidget(QMetaObject metaObj)
{
    return GtGuiFactory::instance().registerDockWidget(metaObj, coreModuleId());
}

bool
GtMdiLauncher::dockWidgetsExist(const QList<QMetaObject>& metaData)
{
    return std::any_of(
        metaData.begin(), metaData.end(), [](const QMetaObject& mobj) {
            QString className = mobj.className();
            return GtGuiFactory::instance().isKnownDockWidget(className);
        });
}

bool
GtMdiLauncher::registerDockWidgets(const QList<QMetaObject>& metaData)
{
    return GtGuiFactory::instance().registerDockWidgets(metaData,
                                                        coreModuleId());
}

GtObject*
GtMdiLauncher::newObject(const QString& className, GtObject* parent)
{
    auto item = GtGuiFactory::instance().makeGuiItem(className);
    if (item && parent) item->setParent(parent);
    return item.release();
}

QString
GtMdiLauncher::superClassName(const QString& className) const
{
    auto* itemMObj = GtGuiFactory::instance().guiItem(className);
    if (!itemMObj) return {};
    itemMObj = itemMObj->superClass();
    return itemMObj ? itemMObj->className() : QString{};
}

QStringList
GtMdiLauncher::classHierarchy(const QString& className)
{
    auto* itemMObj = GtGuiFactory::instance().guiItem(className);
    return itemMObj ? gt::classHierarchy(*itemMObj) : QStringList{};
}

bool
GtMdiLauncher::knownClass(const QString& className) const
{
    return GtGuiFactory::instance().isKnownGuiItem(className);
}

QStringList
GtMdiLauncher::knownClasses() const
{
    return GtGuiFactory::instance().knownGuiItems();
}

bool
GtMdiLauncher::registerClass(QMetaObject metaObj, const QString& moduleIdent)
{
    return GtGuiFactory::instance().registerGuiItem(metaObj, moduleIdent);
}

bool
GtMdiLauncher::unregisterClass(const QMetaObject& metaObj)
{
    return GtGuiFactory::instance().unregisterGuiItem(metaObj.className());
}

bool
GtMdiLauncher::registerClasses(const QList<QMetaObject>& metaData,
                               const QString& moduleIdent)
{
    return GtGuiFactory::instance().registerGuiItems(metaData, moduleIdent);
}

QString
GtMdiLauncher::moduleId(const QString& className) const
{
    return GtGuiFactory::instance().moduleId(className);
}

bool
GtMdiLauncher::containsDuplicates(const QList<QMetaObject>& metaData) const
{
    const auto& factory = GtGuiFactory::instance();
    QSet<QString> seen;
    for (const auto& metaObj : metaData)
    {
        const QString name = QString::fromLatin1(metaObj.className());
        if (factory.isKnownGuiItem(name) || seen.contains(name))
        {
            if (!isSilent())
            {
                gtWarning() << QObject::tr("Duplicate class '%1'").arg(name);
            }
            return true;
        }
        seen.insert(name);
    }
    return false;
}

bool
GtMdiLauncher::invokable(const QMetaObject& metaObj) const
{
    return gt::isDefaultConstructible(metaObj);
}

bool
GtMdiLauncher::allInvokable(const QList<QMetaObject>& metaData)
{
    return gt::areDefaultConstructible(metaData);
}

const QMetaObject*
GtMdiLauncher::metaObject(const QString& clzName) const
{
    return GtGuiFactory::instance().guiItem(clzName);
}
