/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_projectiohooks.h"
#include "internal/gt_projectiohooks_p.h"

#include "gt_object.h"

#include <QGlobalStatic>
#include <QMutex>
#include <QPointer>

#include <algorithm>
#include <utility>

namespace
{

/** @brief Stores a hook and tracks its optional lifetime owner. */
template <typename Hook>
struct Registration
{
    QPointer<QObject> lifetimeOwner;
    bool hasLifetimeOwner = false;
    Hook hook;
};

/** @brief Stores load and save registrations behind a shared mutex. */
struct Registry
{
    QMutex mutex;
    QList<Registration<gt::ProjectLoadHook>> loadHooks;
    QList<Registration<gt::ProjectSaveHook>> saveHooks;
};

Q_GLOBAL_STATIC(Registry, registry)

/** @brief Selects the registry member for a hook type. */
template <typename Hook>
using HookList = QList<Registration<Hook>> Registry::*;

template <typename Hook>
bool
registerHook(Hook hook, QObject* lifetimeOwner, HookList<Hook> list)
{
    auto* active = registry();
    if (!active || !hook) return false;

    const QMutexLocker lock{&active->mutex};
    auto& entries = active->*list;
    const auto duplicate =
        lifetimeOwner &&
        std::any_of(entries.cbegin(), entries.cend(),
                    [lifetimeOwner](const auto& entry) {
                        return entry.hasLifetimeOwner &&
                               entry.lifetimeOwner == lifetimeOwner;
                    });
    if (duplicate) return false;

    entries.append(Registration<Hook>{QPointer<QObject>{lifetimeOwner},
                                      lifetimeOwner != nullptr,
                                      std::move(hook)});
    if (lifetimeOwner)
    {
        QObject::connect(lifetimeOwner, &QObject::destroyed, [list] {
            auto* active = registry();
            if (!active) return;
            const QMutexLocker lock{&active->mutex};
            auto& entries = active->*list;
            entries.erase(
                std::remove_if(entries.begin(), entries.end(),
                               [](const auto& entry) {
                                   return entry.hasLifetimeOwner &&
                                          entry.lifetimeOwner.isNull();
                               }),
                entries.end());
        });
    }
    return true;
}

template <typename Hook>
QList<Hook>
hooks(HookList<Hook> list)
{
    auto* active = registry();
    if (!active) return {};

    const QMutexLocker lock{&active->mutex};
    QList<Hook> result;
    for (const auto& entry : active->*list)
    {
        if (!entry.hasLifetimeOwner || entry.lifetimeOwner)
            result.append(entry.hook);
    }
    return result;
}

} // namespace

bool
gt::registerProjectLoadHook(ProjectLoadHook hook, QObject* lifetimeOwner)
{
    return registerHook(std::move(hook), lifetimeOwner, &Registry::loadHooks);
}

bool
gt::registerProjectSaveHook(ProjectSaveHook hook, QObject* lifetimeOwner)
{
    return registerHook(std::move(hook), lifetimeOwner, &Registry::saveHooks);
}

QList<gt::ProjectLoadHook>
gt::detail::projectLoadHooks()
{
    return hooks(&Registry::loadHooks);
}

QList<gt::ProjectSaveHook>
gt::detail::projectSaveHooks()
{
    return hooks(&Registry::saveHooks);
}
