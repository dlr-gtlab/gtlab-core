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

template <typename Hook>
struct Registration
{
    QPointer<QObject> owner;
    Hook hook;
};

struct Registry
{
    QMutex mutex;
    QList<Registration<gt::ProjectLoadHook>> loadHooks;
    QList<Registration<gt::ProjectSaveHook>> saveHooks;
};

Q_GLOBAL_STATIC(Registry, registry)

template <typename Hook>
using HookList = QList<Registration<Hook>> Registry::*;

template <typename Hook>
bool
registerHook(QObject* owner, Hook hook, HookList<Hook> list)
{
    auto* active = registry();
    if (!active || !owner || !hook) return false;

    const QMutexLocker lock{&active->mutex};
    auto& entries = active->*list;
    const auto duplicate = std::any_of(
        entries.cbegin(), entries.cend(),
        [owner](const auto& entry) { return entry.owner == owner; });
    if (duplicate) return false;

    entries.append(Registration<Hook>{owner, std::move(hook)});
    QObject::connect(owner, &QObject::destroyed, [list] {
        auto* active = registry();
        if (!active) return;
        const QMutexLocker lock{&active->mutex};
        auto& entries = active->*list;
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [](const auto& entry) {
                                         return entry.owner.isNull();
                                     }),
                      entries.end());
    });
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
        if (entry.owner) result.append(entry.hook);
    }
    return result;
}

} // namespace

bool
gt::registerProjectLoadHook(QObject* owner, ProjectLoadHook hook)
{
    return registerHook(owner, std::move(hook), &Registry::loadHooks);
}

bool
gt::registerProjectSaveHook(QObject* owner, ProjectSaveHook hook)
{
    return registerHook(owner, std::move(hook), &Registry::saveHooks);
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
