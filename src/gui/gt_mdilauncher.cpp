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
GtMdiLauncher::setMdiArea(QTabWidget* area)
{
    auto* tab = qobject_cast<GtTabWidget*>(area);
    if (!tab) return;

    GtGuiLauncher::instance().setAdapter(
        std::make_unique<GtGuiTabLayoutAdapter>(*tab));
}

bool
// cppcheck-suppress functionStatic
GtMdiLauncher::registerCollection(const QString& str,
                                  GtCollectionInterface* coll)
{
    return GtCollectionRegistry::instance().registerCollection(str, coll);
}

bool
// cppcheck-suppress functionStatic
GtMdiLauncher::registerMdiWidgets(const QList<QMetaObject>& mdiItems)
{
    // GuiFactory registers objects names previously registered here
    return gt::areDefaultConstructible(mdiItems);
}

bool
// cppcheck-suppress functionStatic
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
// cppcheck-suppress functionStatic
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
