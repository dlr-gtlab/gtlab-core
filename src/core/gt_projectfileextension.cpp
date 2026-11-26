/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_projectfileextension.h"
#include "gt_projectfileextensions_p.h"

#include "gt_object.h"

#include <QGlobalStatic>
#include <QMap>
#include <QMutex>
#include <QPointer>
#include <QRegularExpression>

namespace
{
struct Registration
{
    QPointer<QObject> owner;
    gt::ProjectFileExtension extension;
};

struct Registry
{
    QMutex mutex;
    QMap<QString, Registration> registrations;
};

Q_GLOBAL_STATIC(Registry, registry)
}

bool
gt::detail::validProjectExtensionDirectory(const QString& directory)
{
    static const QRegularExpression namePattern{
        QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9_-]*\z)")};
    const auto key = directory.toLower();
    return key != QStringLiteral("tasks") && key != QStringLiteral("backup") &&
           namePattern.match(directory).hasMatch();
}

bool
gt::registerProjectFileExtension(QObject* owner, ProjectFileExtension extension)
{
    if (!owner || !extension.load || !extension.save ||
        !detail::validProjectExtensionDirectory(extension.directory))
    {
        return false;
    }

    auto* active = registry();
    if (!active) return false;

    const auto key = extension.directory.toLower();
    const QMutexLocker lock{&active->mutex};
    auto& registrations = active->registrations;
    auto existing = registrations.constFind(key);
    if (existing != registrations.cend() && existing->owner)
    {
        return false;
    }

    registrations.insert(key, Registration{owner, std::move(extension)});
    QObject::connect(owner, &QObject::destroyed, [key] {
        // Qt can unload a plugin after the Core registry has shut down.
        auto* active = registry();
        if (!active) return;

        const QMutexLocker guard{&active->mutex};
        auto& registrations = active->registrations;
        auto entry = registrations.find(key);
        if (entry != registrations.end() && !entry->owner)
        {
            registrations.erase(entry);
        }
    });
    return true;
}

QList<gt::ProjectFileExtension>
gt::detail::projectFileExtensions()
{
    auto* active = registry();
    if (!active) return {};

    const QMutexLocker lock{&active->mutex};
    QList<ProjectFileExtension> extensions;
    for (const auto& registration : active->registrations)
    {
        if (registration.owner) extensions.append(registration.extension);
    }
    return extensions;
}
