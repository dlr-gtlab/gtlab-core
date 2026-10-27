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
#include "gt_utilities.h"
#include "gt_qtutilities.h"

namespace
{

/// checks for duplicates within the list
std::optional<QString>
containsInternalDuplicates(const QList<QMetaObject>& list)
{
    QSet<QString> seen;
    for (const auto& metaObj : list)
    {
        const QString name = QString::fromLatin1(metaObj.className());
        if (seen.contains(name))
        {
            return {name};
        }
        seen.insert(name);
    }
    return {};
}

} // namespace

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
        auto guiItems = mdip->mdiItems();
        if (auto internalDup = containsInternalDuplicates(guiItems))
        {
            gtWarning() << errorString()
                        << QObject::tr(
                               "The gui item (mdi item) '%1' is listed twice!")
                               .arg(internalDup.value());
            return false;
        }

        auto guiItemDup =
            std::find_if(guiItems.begin(), guiItems.end(),
                         [this](const QMetaObject& metaObj) {
                             return GtGuiFactory::instance().isKnownClass(
                                 metaObj.className());
                         });
        if (guiItemDup != guiItems.end())
        {
            gtWarning()
                << errorString()
                << QObject::tr(
                       "The gui item (mdi item) '%1' is already defined!")
                       .arg(guiItemDup->className());
            return false;
        }

        if (!gt::areDefaultConstructible(guiItems))
        {
            gtWarning() << errorString()
                        << QObject::tr("Not all mdi items are invokable!");
            return false;
        }

        auto dockWidgets = mdip->dockWidgets();
        if (auto internalDup = containsInternalDuplicates(dockWidgets))
        {
            gtWarning() << errorString()
                        << QObject::tr("The dock widget '%1' is listed twice!")
                               .arg(internalDup.value());
            return false;
        }

        auto dockWidgetDup =
            std::find_if(dockWidgets.begin(), dockWidgets.end(),
                         [this](const QMetaObject& metaObj) {
                             return GtGuiFactory::instance().isKnownClass(
                                 metaObj.className());
                         });
        if (dockWidgetDup != dockWidgets.end())
        {
            gtWarning() << errorString()
                        << QObject::tr(
                               "The dock widget '%1' is already defined!")
                               .arg(dockWidgetDup->className());
            return false;
        }

        // TODO: ui items duplicate and invokable check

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

        GtGuiFactory::instance().registerGuiItems(mdip->mdiItems(),
                                                  plugin->ident());
        GtGuiFactory::instance().registerDockWidgets(mdip->dockWidgets(),
                                                     plugin->ident());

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
        return GtCollectionRegistry::instance().registerCollection(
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
