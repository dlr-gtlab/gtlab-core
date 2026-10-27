/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#include "gt_guifactory.h"

#include "gt_qtutilities.h"
#include "gt_finally.h"
#include "gt_dockwidget.h"
#include "gt_mdiitem.h"
#include "gt_coreapplication.h"
#include "gt_utilities.h"
#include "gt_logging.h"

#include <QObject>
#include <QHash>
#include <QWidget>

using ClassName = QString;

struct GtGuiFactory::Impl
{
    struct DockWidgetEntry
    {
        QMetaObject metaObject;
        QString moduleId;
        QString displayName{};
    };

    struct GuiItemEntry
    {
        QMetaObject metaObject;
        QString moduleId;
        QString displayName{};
    };

    QHash<ClassName, DockWidgetEntry> dockWidgets;

    QHash<ClassName, GuiItemEntry> guiItems;

    mutable QString lastError{};

    template <typename T, typename Hash>
    std::unique_ptr<T> make(const Hash& map, const QString& className) const
    {
        lastError.clear();

        auto getClassType = [&map, this]() {
            if (static_cast<const void*>(&map) == &guiItems)
                return QStringLiteral("GUI-Item");
            if (static_cast<const void*>(&map) == &dockWidgets)
                return QStringLiteral("DockWidget");
            return QStringLiteral("object");
        };

        auto entry = map.find(className);
        if (entry == map.end())
        {
            lastError = QObject::tr("Failed to instantiate %1, "
                                    "class '%2' not found!")
                            .arg(getClassType(), className);
            return nullptr;
        }

        std::unique_ptr<QObject> base{entry->metaObject.newInstance()};
        if (!base)
        {
            lastError = QObject::tr("Failed to instantiate %1, "
                                    "class not invokable?")
                            .arg(getClassType(), className);
            return nullptr;
        }

        auto t = gt::unique_qobject_cast<T>(std::move(base));
        if (!t)
        {
            lastError = QObject::tr("Failed to instantiate %1, "
                                    "invalid class type!")
                            .arg(getClassType(), className);
            return nullptr;
        }

        return t;
    }

    template <typename Hash>
    static auto find(const Hash& map, const QString& className)
    {
        auto iter = map.find(className);
        return (iter == map.end()) ? nullptr : &*iter;
    };

}; // struct Impl

GtGuiFactory::GtGuiFactory() :
    impl{std::make_unique<Impl>()}
{ }

GtGuiFactory::~GtGuiFactory() noexcept = default;

GtGuiFactory&
GtGuiFactory::instance() noexcept
{
    static GtGuiFactory self;
    return self;
}

GtGuiFactory::Impl*
GtGuiFactory::pimpl() noexcept
{
    return impl.get();
}

const GtGuiFactory::Impl*
GtGuiFactory::pimpl() const noexcept
{
    return impl.get();
}

std::unique_ptr<GtDockWidget>
GtGuiFactory::makeDockWidget(const QString& className) const
{
    return pimpl()->make<GtDockWidget>(pimpl()->dockWidgets, className);
}

std::unique_ptr<GtMdiItem>
GtGuiFactory::makeGuiItem(const QString& className) const
{
    return pimpl()->make<GtMdiItem>(pimpl()->guiItems, className);
}

bool
GtGuiFactory::registerDockWidget(QMetaObject metaObject,
                                 const QString& moduleIdent)
{
    pimpl()->lastError.clear();

    QString className = metaObject.className();
    if (isKnownClass(className))
    {
        pimpl()->lastError = QObject::tr("Failed to register DockWidget, "
                                         "class '%1' is already registered!")
                                 .arg(className);
        return false;
    }

    if (moduleIdent.isEmpty() && gtApp && gtApp->devMode())
    {
        gtWarning() << QObject::tr("Dock widget '%1' has no module "
                                   "id associated!")
                           .arg(moduleIdent);
    }

    auto iter = pimpl()->dockWidgets.insert(
        className, Impl::DockWidgetEntry{std::move(metaObject), moduleIdent});

    auto unregister =
        gt::finally([this, iter]() { pimpl()->dockWidgets.erase(iter); });

    auto tmp = makeDockWidget(className);
    if (!tmp) return false;

    iter->displayName = tmp->objectName();
    unregister.clear();

    return true;
}

bool
GtGuiFactory::registerDockWidgets(QList<QMetaObject> metaObjects,
                                  const QString& moduleIdent)
{
    // only unregister until failed entry
    size_t end = 0;
    auto rollback = gt::finally([this, &metaObjects, &end]() {
        for (size_t idx : gt::range(size_t{0}, end))
        {
            unregisterDockWidget(metaObjects.at(idx).className());
        }
    });

    const auto failed =
        std::find_if(metaObjects.begin(), metaObjects.end(),
                     [this, &moduleIdent](const QMetaObject& mobj) {
                         return !registerDockWidget(mobj, moduleIdent);
                     });
    if (failed == metaObjects.end())
    {
        rollback.clear();
        return true;
    }
    end = std::distance(metaObjects.begin(), failed);
    return false;
}

bool
GtGuiFactory::unregisterDockWidget(const QString& className)
{
    auto iter = pimpl()->dockWidgets.find(className);
    if (iter == pimpl()->dockWidgets.end()) return false;

    pimpl()->dockWidgets.erase(iter);
    return true;
}

bool
GtGuiFactory::registerGuiItem(QMetaObject metaObject,
                              const QString& moduleIdent)
{
    pimpl()->lastError.clear();

    QString className = metaObject.className();
    if (isKnownClass(className))
    {
        pimpl()->lastError = QObject::tr("Failed to register GUI-Item, "
                                         "class '%1' is already registered!")
                                 .arg(className);
        return false;
    }

    if (moduleIdent.isEmpty() && gtApp && gtApp->devMode())
    {
        gtWarning() << QObject::tr("GUI Item '%1' has no module "
                                   "id associated!")
                           .arg(moduleIdent);
    }

    auto iter = pimpl()->guiItems.insert(
        className, Impl::GuiItemEntry{std::move(metaObject), moduleIdent});

    auto unregister =
        gt::finally([this, iter]() { pimpl()->guiItems.erase(iter); });

    auto tmp = makeGuiItem(className);
    if (!tmp) return false;

    iter->displayName = tmp->objectName();

    if (iter->displayName.isEmpty() && gtApp && gtApp->devMode())
    {
        gtWarning() << QObject::tr("The GUI Item '%1' should define an "
                                   "object name in its constructor as a "
                                   "general display name!")
                           .arg(className);
    }

    unregister.clear();
    return true;
}

bool
GtGuiFactory::registerGuiItems(QList<QMetaObject> metaObjects,
                               const QString& moduleIdent)
{
    // only unregister until failed entry
    size_t end = 0;
    auto rollback = gt::finally([this, &metaObjects, &end]() {
        for (size_t idx : gt::range(size_t{0}, end))
        {
            unregisterGuiItem(metaObjects.at(idx).className());
        }
    });

    const auto failed =
        std::find_if(metaObjects.begin(), metaObjects.end(),
                     [this, &moduleIdent](const QMetaObject& mobj) {
                         return !registerGuiItem(mobj, moduleIdent);
                     });
    if (failed == metaObjects.end())
    {
        rollback.clear();
        return true;
    }
    end = std::distance(metaObjects.begin(), failed);
    return false;
}

bool
GtGuiFactory::unregisterGuiItem(const QString& className)
{
    auto iter = pimpl()->guiItems.find(className);
    if (iter == pimpl()->guiItems.end()) return false;

    pimpl()->guiItems.erase(iter);
    return true;
}

const QMetaObject*
GtGuiFactory::dockWidget(const QString& className) const
{
    if (auto* dock = pimpl()->find(pimpl()->dockWidgets, className))
    {
        return &dock->metaObject;
    }
    return nullptr;
}

const QMetaObject*
GtGuiFactory::guiItem(const QString& className) const
{
    if (auto* item = pimpl()->find(pimpl()->guiItems, className))
    {
        return &item->metaObject;
    }
    return nullptr;
}

QString
GtGuiFactory::moduleId(const QString& className) const
{
    if (auto* dock = pimpl()->find(pimpl()->dockWidgets, className))
    {
        return dock->moduleId;
    }
    if (auto* item = pimpl()->find(pimpl()->guiItems, className))
    {
        return item->moduleId;
    }
    return {};
}

QString
GtGuiFactory::displayName(const QString& className) const
{
    if (auto* dock = pimpl()->find(pimpl()->dockWidgets, className))
    {
        return dock->displayName;
    }
    if (auto* item = pimpl()->find(pimpl()->guiItems, className))
    {
        return item->displayName;
    }
    return {};
}

QString
GtGuiFactory::openWithMenuName(const QString& className) const
{
    const QString name = displayName(className);
    return name.isEmpty() ? className : name;
}

bool
GtGuiFactory::isKnownDockWidget(const QString& className) const
{
    return pimpl()->find(pimpl()->dockWidgets, className);
}

bool
GtGuiFactory::isKnownGuiItem(const QString& className) const
{
    return pimpl()->find(pimpl()->guiItems, className);
}

bool
GtGuiFactory::isKnownClass(const QString& className) const
{
    return isKnownGuiItem(className) || isKnownDockWidget(className);
}

QStringList
GtGuiFactory::knownDockWidgets() const
{
    QStringList classNames;
    classNames.reserve(pimpl()->dockWidgets.size());
    std::copy(pimpl()->dockWidgets.keyBegin(), pimpl()->dockWidgets.keyEnd(),
              std::back_inserter(classNames));
    return classNames;
}

QStringList
GtGuiFactory::knownGuiItems() const
{
    QStringList classNames;
    classNames.reserve(pimpl()->guiItems.size());
    std::copy(pimpl()->guiItems.keyBegin(), pimpl()->guiItems.keyEnd(),
              std::back_inserter(classNames));
    return classNames;
}

const QString&
GtGuiFactory::lastError() const noexcept
{
    return pimpl()->lastError;
}
