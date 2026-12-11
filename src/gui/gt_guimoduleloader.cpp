/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 12.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QString>
#include <QApplication>

#include "gt_guimoduleloader.h"
#include "gt_moduleinterface.h"
#include "gt_mdiinterface.h"
#include "gt_importerinterface.h"
#include "gt_exporterinterface.h"
#include "gt_guifactory.h"
#include "gt_collectionregistry.h"
#include "gt_posttemplatefactory.h"
#include "gt_importhandler.h"
#include "gt_exporthandler.h"
#include "gt_logging.h"
#include "gt_propertyinterface.h"
#include "gt_propertyitemfactory.h"
#include "gt_collectioninterface.h"
#include "gt_collectionsettings.h"
#include "gt_application.h"
#include "gt_dockwidget.h"
#include "gt_mdiitem.h"

// default ui object includes
#include "gt_project.h"
#include "gt_projectui.h"
#include "gt_task.h"
#include "gt_processui.h"
#include "gt_objectgroup.h"
#include "gt_objectgroupui.h"
#include "gt_calculator.h"
#include "gt_calculatorui.h"
#include "gt_label.h"
#include "gt_tasklink.h"
#include "gt_processlinkui.h"
#include "gt_label.h"
#include "gt_labelui.h"
#include "gt_loop.h"
#include "gt_residualloop.h"
#include "gt_parameterloop.h"
#include "gt_loopui.h"
#include "gt_algorithms.h"
#include "gt_qtutilities.h"

#include <cassert>

GtGuiModuleLoader::GtGuiModuleLoader()
{
    registerObjectUI(GT_CLASSNAME(GtProject),
                     GT_METADATA(GtProjectUI));
    registerObjectUI(GT_CLASSNAME(GtTask),
                     GT_METADATA(GtProcessUI));
    registerObjectUI(GT_CLASSNAME(GtTaskLink),
                     GT_METADATA(GtProcessLinkUI));
    registerObjectUI(GT_CLASSNAME(GtObjectGroup),
                     GT_METADATA(GtObjectGroupUI));
    registerObjectUI(GT_CLASSNAME(GtCalculator),
                     GT_METADATA(GtCalculatorUI));
    registerObjectUI(GT_CLASSNAME(GtLabel),
                     GT_METADATA(GtLabelUI));
    registerObjectUI(GT_CLASSNAME(GtLoop),
                     GT_METADATA(GtLoopUI));
    registerObjectUI(GT_CLASSNAME(GtResidualLoop),
                     GT_METADATA(GtLoopUI));
    registerObjectUI(GT_CLASSNAME(GtParameterLoop),
                     GT_METADATA(GtLoopUI));
}

GtGuiModuleLoader::~GtGuiModuleLoader()
{
    gt::for_each_key(m_uiObjs, [this](const QString& key)
    {
        qDeleteAll(m_uiObjs.value(key));
    });
}

GtObjectUIList
GtGuiModuleLoader::objectUI(GtObject* obj) const
{
    assert(obj);
    assert(obj->metaObject());
    return objectUI(obj->metaObject()->className());
}

GtObjectUIList
GtGuiModuleLoader::objectUI(const QString& classname) const
{
    if (!m_uiObjs.contains(classname))
    {
        return GtObjectUIList();
    }

    return m_uiObjs.value(classname);
}

QStringList
GtGuiModuleLoader::knownUIObjects() const
{
    QStringList retval;

    gt::for_each_key(m_uiObjs, [&retval](const QString& key)
    {
        retval << key;
    });

    return retval;
}

bool
GtGuiModuleLoader::check(GtModuleInterface* plugin) const
{
    QApplication::processEvents();
    const auto errorString = [=](){
        return QObject::tr("Loading module '%1' failed:").arg(plugin->ident());
    };

    if (!GtCoreModuleLoader::check(plugin))
    {
        return false;
    }

    if (gtApp->batchMode())
    {
        return true;
    }

    GtMdiInterface* mdip = checkInterface<GtMdiInterface>(
        plugin->ident(), plugin);

    // contains dynamic linked mdi classes
    if (mdip)
    {
        auto isKnownClass = [=](const QString& clzName) {
            return GtGuiFactory::instance().isKnownClass(clzName);
        };

        auto getClassName = [](const QMetaObject& m) {
            return QString::fromLatin1(m.className());
        };

        auto guiItemObjs = mdip->mdiItems();
        QStringList guiItems;
        guiItems.reserve(guiItemObjs.size());
        std::transform(guiItemObjs.begin(), guiItemObjs.end(),
                       std::back_inserter(guiItems), getClassName);

        auto dockWidgetObjs = mdip->dockWidgets();
        QStringList dockWidgets;
        dockWidgets.reserve(dockWidgetObjs.size());
        std::transform(dockWidgetObjs.begin(), dockWidgetObjs.end(),
                       std::back_inserter(dockWidgets), getClassName);

        std::sort(guiItems.begin(), guiItems.end());
        std::sort(dockWidgets.begin(), dockWidgets.end());

        // check for internal duplicates (no erase needed)
        auto duplicate = std::unique(guiItems.begin(), guiItems.end());
        if (duplicate != guiItems.end())
        {
            gtWarning() << errorString()
                        << QObject::tr(
                               "The gui item (mdi item) '%1' is listed twice!")
                               .arg(*duplicate);
            return false;
        }

        // (no erase needed)
        duplicate = std::unique(dockWidgets.begin(), dockWidgets.end());
        if (duplicate != dockWidgets.end())
        {
            gtWarning() << errorString()
                        << QObject::tr("The dock widget '%1' is listed twice!")
                               .arg(*duplicate);
            return false;
        }

        // check for cross duplicates
        QStringList intersection;
        std::set_intersection(guiItems.begin(), guiItems.end(),
                              dockWidgets.begin(), dockWidgets.end(),
                              std::back_inserter(intersection));
        if (!intersection.empty())
        {
            gtWarning() << errorString()
                        << QObject::tr("Some classes are listed as gui item "
                                       "and as dock widget!")
                        << intersection;
            return false;
        }

        // check for inter module duplicates
        duplicate =
            std::find_if(guiItems.begin(), guiItems.end(), isKnownClass);
        if (duplicate != guiItems.end())
        {
            gtWarning()
                << errorString()
                << QObject::tr(
                       "The gui item (mdi item) '%1' is already defined!")
                       .arg(*duplicate);
            return false;
        }

        duplicate =
            std::find_if(dockWidgets.begin(), dockWidgets.end(), isKnownClass);
        if (duplicate != dockWidgets.end())
        {
            gtWarning() << errorString()
                        << QObject::tr(
                               "The dock widget '%1' is already defined!")
                               .arg(*duplicate);
            return false;
        }

        // check if constructible
        if (!gt::areDefaultConstructible(guiItemObjs))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all gui items (mdi items) are "
                                       "invokable!");
            return false;
        }

        if (!gt::areDefaultConstructible(dockWidgetObjs))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all dock widgets are invokable!");
            return false;
        }

        // check if meta objects are compatible
        if (!gt::areDerivedOf<GtMdiItem>(guiItemObjs))
        {
            gtWarning() << errorString()
                        << QObject::tr("Some gui items (mdi items) are not "
                                       "derived of `GtMdiItem`!");
            return false;
        }

        if (!gt::areDerivedOf<GtDockWidget>(dockWidgetObjs))
        {
            gtWarning() << errorString()
                        << QObject::tr("Some dock widgets are not derived "
                                       "of `GtDockWidget`!");
            return false;
        }

        // UI Items
        const auto uiItems = mdip->uiItems();
        if (!gt::areDefaultConstructible(uiItems))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all Object UIs are invokable!");
            return false;
        }

        if (!gt::areDerivedOf<GtObjectUI>(uiItems))
        {
            gtWarning() << errorString()
                        << QObject::tr("Some Object UIs are not derived "
                                       "of `GtObjectUI`!");
            return false;
        }

        // post interface
        if (gtPostTemplateFactory->containsDuplicates(mdip->postItems()))
        {
            gtWarning() << errorString()
                        << QObject::tr("A post item is already defined!");
            return false;
        }

        if (!gtPostTemplateFactory->allInvokable(mdip->postItems()))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all post items are invokable!");
            return false;
        }

    }

    // importer interface
    const GtImporterInterface* impp =
        checkInterface<GtImporterInterface>(plugin->ident(), plugin);

    if (impp)
    {
        if (gtImportHandler->containsDuplicates(impp->importer()))
        {
            gtWarning() << errorString()
                        << QObject::tr("An importer is already defined!");
            return false;
        }

        if (!gtImportHandler->allInvokable(impp->importer()))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all importers are invokable!");
            return false;
        }
    }

    // exporter interface
    const GtExporterInterface* expp =
        checkInterface<GtExporterInterface>(plugin->ident(), plugin);

    if (expp)
    {
        if (gtExportHandler->containsDuplicates(expp->exporter()))
        {
            gtWarning() << errorString()
                        << QObject::tr("An exporter is already defined!");
            return false;
        }

        if (!gtExportHandler->allInvokable(expp->exporter()))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all exporters are invokable!");
            return false;
        }
    }

    // property interface
    GtPropertyInterface* prop = checkInterface<GtPropertyInterface>(
        plugin->ident(), plugin);

    if (prop)
    {
        if (gtPropertyItemFactory->propertyItemsExists(
                prop->propertyItems()))
        {
            gtWarning() << errorString()
                        << QObject::tr("A property item is already defined!");
            return false;
        }

        if (!gtPropertyItemFactory->propertyItemsInvokable(
                prop->propertyItems()))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all propety items are invokable!");
            return false;
        }
    }

    // collection interface
    const GtCollectionInterface* coll =
        checkInterface<GtCollectionInterface>(plugin->ident(), plugin);

    if (coll)
    {
        QMetaObject meta = coll->collectionSettings();

        std::unique_ptr<QObject> obj(meta.newInstance());

        if (!gt::unique_qobject_cast<GtAbstractCollectionSettings>(
                std::move(obj)))
        {
            gtWarning() << errorString()
                        << QObject::tr("Invalid collection settings!");
            return false;
        }

        if (GtCollectionRegistry::instance().collection(coll->collectionId()))
        {
            gtWarning() << errorString()
                        << QObject::tr("Duplicate collection id: '%1'!")
                               .arg(coll->collectionId());
            return false;
        }
    }

    return true;
}

bool
GtGuiModuleLoader::insert(GtModuleInterface* plugin)
{
    if (!plugin) return false;

    QApplication::processEvents();
    if (!GtCoreModuleLoader::insert(plugin)) return false;

    GtMdiInterface* mdip = checkInterface<GtMdiInterface>(plugin->ident(),
                                                          plugin);

    // contains dynamic linked mdi classes
    if (mdip && !gtApp->batchMode())
    {
        gtPostTemplateFactory->registerClasses(mdip->postItems(),
                                               plugin->ident());

        gtPostTemplateFactory->registerPlots(mdip->postPlots(),
                                             plugin->ident());

        bool success = true;
        success = GtGuiFactory::instance().registerGuiItems(mdip->mdiItems(),
                                                             plugin->ident());
        if (!success)
        {
            gtError() << QObject::tr("Module '%1' loaded only partially:")
                             .arg(plugin->ident())
                      << GtGuiFactory::instance().lastError();
            assert(!"Module loaded only partially!");
        }

        success = GtGuiFactory::instance().registerDockWidgets(
            mdip->dockWidgets(), plugin->ident());
        if (!success)
        {
            gtError() << QObject::tr("Module '%1' loaded only partially:")
                             .arg(plugin->ident())
                      << GtGuiFactory::instance().lastError();
            assert(!"Module loaded only partially!");
        }

        QMap<const char*, QMetaObject> uis = mdip->uiItems();

        gt::for_each_key(uis, [&](const char* key)
        {
            QMetaObject metaobj = uis.value(key);
            registerObjectUI(key, metaobj);
        });
    }

    // importer interface
    GtImporterInterface const* impp =
        checkInterface<GtImporterInterface>(plugin->ident(), plugin);

    if (impp)
    {
        gtImportHandler->registerClasses(impp->importer(), plugin->ident());
    }

    // exporter interface
    GtExporterInterface const* expp =
        checkInterface<GtExporterInterface>(plugin->ident(), plugin);

    if (expp)
    {
        gtExportHandler->registerClasses(expp->exporter(), plugin->ident());
    }

    // property interface
    GtPropertyInterface* prop =
        checkInterface<GtPropertyInterface>(plugin->ident(), plugin);

    if (prop)
    {
        gtPropertyItemFactory->registerPropertyItems(prop->propertyItems());
    }

    // collection interface
    GtCollectionInterface* coll =
            checkInterface<GtCollectionInterface>(plugin->ident(), plugin);

    if (coll)
    {
        GtCollectionRegistry::instance().registerCollection(
            coll->collectionId(), coll);
    }
    return true;
}

void
GtGuiModuleLoader::registerObjectUI(const char* classId,
                                    const QMetaObject& metaObj)
{
    GtObjectUI* uio = qobject_cast<GtObjectUI*>(metaObj.newInstance());

    if (!uio)
    {
        gtError().nospace()
                << QObject::tr("Object UI not invokable!")
                << " (" << classId << ')';
        return;
    }

    m_uiObjs[classId].append(uio);
}
