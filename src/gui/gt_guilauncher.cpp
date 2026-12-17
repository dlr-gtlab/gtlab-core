/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#include "gt_guilauncher.h"

#include "gt_guifactory.h"
#include "gt_guilayoutadapter.h"
#include "gt_application.h"
#include "gt_mdiitem.h"
#include "gt_logging.h"

struct GtGuiLauncher::Impl
{
    QPointer<GtGuiLayoutAdapter> adapter{};

    GtMdiItem* doOpen(GtGuiLauncher& launcher, const QString& className,
                      GtObject* data, const QString& customId,
                      bool legacy = false)
    {
        assert(!launcher.isNull());

        const auto& factory = GtGuiFactory::instance();
        if (!factory.isKnownGuiItem(className))
        {
            gtWarning().medium() << tr("Unknown GUI item '%1'!").arg(className);
            return nullptr;
        }

        auto item = factory.makeGuiItem(className);
        if (!item)
        {
            gtWarning().medium() << factory.lastError();
            return nullptr;
        }

        if (!item->setCurrentObject(data, customId)) return nullptr;

        if (!launcher.isNewItemAllowed(*item))
        {
            auto activeItem = adapter->item(item->currentId());
            if (!activeItem) return nullptr;

            if (data &&
                activeItem->itemFlags().testFlag(GtMdiItem::AllowsReopening))
            {
                activeItem->setCurrentObject(data, customId);
                activeItem->setData(data);
            }

            adapter->focus(activeItem->currentId());
            return legacy ? nullptr : activeItem;
        }

        if (!adapter->addItem(*item)) return {};

        // make item populate its view
        if (data) item->setData(data);

        if (!item->parent()) item->setParent(&launcher);
        return item.release();
    }

}; // struct Impl

GtGuiLauncher::GtGuiLauncher() :
    impl{std::make_unique<Impl>()}
{ }

GtGuiLauncher::~GtGuiLauncher() noexcept = default;

GtGuiLauncher&
GtGuiLauncher::instance() noexcept
{
    static GtGuiLauncher self;
    return self;
}

bool
GtGuiLauncher::isNull() const noexcept
{
    return !pimpl()->adapter;
}

bool
GtGuiLauncher::isNewItemAllowed(const GtMdiItem& guiItem) const
{
    if (guiItem.itemFlags().testFlag(GtMdiItem::AllowsMultipleInstances))
    {
        return true;
    }

    QString mdiId = guiItem.currentId();

    if (mdiId.isEmpty()) return false;

    assert(!isNull());
    return !pimpl()->adapter->hasItem(mdiId);
}

void
GtGuiLauncher::setAdapter(std::unique_ptr<GtGuiLayoutAdapter> adapter)
{
    if (pimpl()->adapter)
    {
        pimpl()->adapter->closeAll();
        pimpl()->adapter->deleteLater();
    }
    pimpl()->adapter = adapter.get();
    if (adapter) adapter.release()->setParent(this);
}

void
GtGuiLauncher::focus(const QString& itemId) const
{
    assert(!isNull());
    pimpl()->adapter->focus(itemId);
}

void
GtGuiLauncher::printCurrentWindow() const
{
    assert(!isNull());
    auto item = pimpl()->adapter->currentItem();
    if (item) item->print();
}

void
GtGuiLauncher::print(QWidget* widget) const
{
    if (!widget) return;

    assert(!isNull());
    auto* item = pimpl()->adapter->itemFromWidget(*widget);
    if (item && item->isPrintable()) item->print();
}

bool
GtGuiLauncher::isCurrentWindowPrintable() const
{
    assert(!isNull());

    const auto* item = pimpl()->adapter->currentItem();
    return item && item->isPrintable();
}

bool
GtGuiLauncher::isPrintable(QWidget* widget) const
{
    if (!widget) return false;

    assert(pimpl()->adapter);
    const auto* item = pimpl()->adapter->itemFromWidget(*widget);
    return item && item->isPrintable();
}

std::vector<GtQmlAction*>
GtGuiLauncher::toolbarActions(QWidget* widget) const
{
    if (!widget) return {};

    assert(!isNull());
    const auto* item = pimpl()->adapter->itemFromWidget(*widget);
    if (!item) return {};

    return item->toolbarActions();
}

void
GtGuiLauncher::closeAll() const
{
    assert(!isNull());
    pimpl()->adapter->closeAll();
}

bool
GtGuiLauncher::close(const QString& itemId) const
{
    auto item = get(itemId);
    if (!item) return false;
    item->deleteLater();
    return true;
}

GtMdiItem*
GtGuiLauncher::get(const QString& itemId) const
{
    return pimpl()->adapter->item(itemId);
}

GtMdiItem*
GtGuiLauncher::legacyOpen(const QString& className, GtObject* data,
                          const QString& customId)
{
    constexpr bool isLegacyCall = true;
    return pimpl()->doOpen(*this, className, data, customId, isLegacyCall);
}

GtMdiItem*
GtGuiLauncher::open(const QString& className, const QString& customId,
                    GtObject* data)
{
    constexpr bool isLegacyCall = false;
    return pimpl()->doOpen(*this, className, data, customId, isLegacyCall);
}

GtMdiItem*
GtGuiLauncher::open(const QString& className, GtObject* data)
{
    constexpr bool isLegacyCall = false;
    return pimpl()->doOpen(*this, className, data, {}, isLegacyCall);
}

GtGuiLauncher::Impl*
GtGuiLauncher::pimpl() noexcept
{
    return impl.get();
}

const GtGuiLauncher::Impl*
GtGuiLauncher::pimpl() const noexcept
{
    return impl.get();
}
