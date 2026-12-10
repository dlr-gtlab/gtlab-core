/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_projectstateio.h"
#include "internal/gt_projectstateio_p.h"
#include "internal/gt_projectlayout.h"

#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace
{

const auto projectStateTag = QLatin1String("PROJECT-STATE");

QList<gt::detail::ProjectStateRegistration>&
registry()
{
    static QList<gt::detail::ProjectStateRegistration> entries;
    return entries;
}

bool
validStateDirectory(const QString& name)
{
    using namespace gt::project::detail;
    // The negative match excludes Windows device names.
    static const QRegularExpression allowed(QStringLiteral(
        R"(\A(?!(?:con|prn|aux|nul|(?:com|lpt)[0-9])\z)[a-z0-9_-]+\z)"));
    return allowed.match(name).hasMatch() &&
           name != QLatin1String(backupDirectory) &&
           name != QLatin1String(tasksDirectory) &&
           name != QLatin1String("post");
}

} // namespace

bool
gt::registerProjectStateIO(const QString& moduleId, ProjectStateIO io)
{
    if (moduleId.trimmed().isEmpty() || !io.load || !io.save ||
        !validStateDirectory(io.relativeDirectory))
        return false;

    const auto& registrations = gt::detail::projectStateRegistrations();
    if (std::any_of(registrations.cbegin(), registrations.cend(),
                    [&io](const auto& entry) {
                        return io.relativeDirectory ==
                               entry.io.relativeDirectory;
                    }))
        return false;

    registry().append({moduleId, std::move(io)});
    return true;
}

const QList<gt::detail::ProjectStateRegistration>&
gt::detail::projectStateRegistrations()
{
    return registry();
}

gt::detail::ScopedProjectStateIORegistry::ScopedProjectStateIORegistry() :
    m_previous(std::move(registry()))
{
    registry().clear();
}

gt::detail::ScopedProjectStateIORegistry::~ScopedProjectStateIORegistry()
{
    registry() = std::move(m_previous);
}

std::optional<gt::detail::ProjectStateDirectories>
gt::detail::readProjectStateDirectories(const QDomElement& root)
{
    if (root.isNull()) return std::nullopt;

    ProjectStateDirectories directories;
    const auto group = root.firstChildElement(projectStateTag);
    if (group.isNull()) return directories;
    if (group.hasAttributes() ||
        !group.nextSiblingElement(projectStateTag).isNull())
        return std::nullopt;

    for (auto entry = group.firstChildElement(); !entry.isNull();
         entry = entry.nextSiblingElement())
    {
        const auto path = entry.attribute(QStringLiteral("path"));
        const auto module = entry.attribute(QStringLiteral("module"));
        if (entry.tagName() != QLatin1String("DIRECTORY") ||
            entry.attributes().count() != 2 ||
            !entry.firstChildElement().isNull() || module.trimmed().isEmpty() ||
            !validStateDirectory(path))
            return std::nullopt;

        if (directories.contains(path)) return std::nullopt;
        directories.insert(path, module);
    }

    return directories;
}

void
gt::detail::writeProjectStateDirectories(QDomElement& root, QDomDocument& doc,
                                         const ProjectStateDirectories& dirs)
{
    if (dirs.isEmpty()) return;
    auto state = doc.createElement(projectStateTag);
    for (auto dir = dirs.cbegin(); dir != dirs.cend(); ++dir)
    {
        auto entry = doc.createElement(QStringLiteral("DIRECTORY"));
        entry.setAttribute(QStringLiteral("module"), dir.value());
        entry.setAttribute(QStringLiteral("path"), dir.key());
        state.appendChild(entry);
    }
    root.appendChild(state);
}
