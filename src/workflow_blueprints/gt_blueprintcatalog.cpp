/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_blueprintcatalog.h"

#include "gt_logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

using namespace gt::blueprints;

namespace
{
const auto blueprintSuffix = QStringLiteral(".gtblueprint");
const auto originsFile = QStringLiteral("instances.json");

QJsonObject
readObject(const GtStringProperty& property)
{
    return QJsonDocument::fromJson(property.getVal().toUtf8()).object();
}

void
writeObject(GtStringProperty& property, const QJsonObject& data)
{
    property.setVal(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}
}

bool
gt::blueprints::writeFile(const QString& path, const QByteArray& data,
                          QString& error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() ||
        !file.commit())
    {
        error = file.errorString();
        return false;
    }
    return true;
}

Catalog::Catalog()
    : m_definitions(QStringLiteral("definitions"), tr("Blueprint definitions"), {}, {}),
      m_origins(QStringLiteral("origins"), tr("Blueprint instance origins"), {}, {})
{
    registerProperty(m_definitions);
    registerProperty(m_origins);
}

std::unique_ptr<Catalog>
Catalog::load(const QDir& directory)
{
    auto catalog = std::make_unique<Catalog>();
    for (const auto& name : directory.entryList(
             {QStringLiteral("*") + blueprintSuffix}, QDir::Files | QDir::NoSymLinks))
    {
        QFile file(directory.filePath(name));
        QString error;
        if (file.open(QIODevice::ReadOnly))
        {
            auto bytes = file.readAll();
            auto definition = readDefinition(bytes, error);
            if (definition && name == definition->id + blueprintSuffix &&
                templateProblem(*definition).isEmpty())
            {
                catalog->put(*definition);
                catalog->m_lastSaved.insert(name, std::move(bytes));
                continue;
            }
        }
        catalog->m_unavailable.append(name);
    }

    QFile file(directory.filePath(originsFile));
    if (QFileInfo(file).isSymLink())
    {
        catalog->m_originsReadable = false;
    }
    else if (file.exists())
    {
        catalog->m_originsReadable = false;
        if (file.open(QIODevice::ReadOnly))
        {
            auto bytes = file.readAll();
            auto origins = QJsonDocument::fromJson(bytes);
            if (origins.isObject())
            {
                writeObject(catalog->m_origins, origins.object());
                catalog->m_lastSaved.insert(originsFile, std::move(bytes));
                catalog->m_originsReadable = true;
            }
        }
    }
    if (!catalog->m_originsReadable) catalog->m_unavailable.append(originsFile);

    return catalog;
}

bool
Catalog::save(const QDir& directory) const
{
    QMap<QString, QByteArray> desired;
    for (const auto& definition : definitions())
    {
        desired.insert(definition.id + blueprintSuffix, writeDefinition(definition));
    }
    const auto origins = readObject(m_origins);
    if (m_originsReadable && (!origins.isEmpty() || m_lastSaved.contains(originsFile)))
    {
        desired.insert(originsFile, QJsonDocument(origins).toJson());
    }
    if (desired.isEmpty() && m_lastSaved.isEmpty()) return true;
    if (!directory.exists() && !QDir().mkpath(directory.absolutePath())) return false;

    auto matchesLoaded = [&](const QString& name) {
        QFile file(directory.filePath(name));
        if (QFileInfo(file).isSymLink()) return false;
        const auto previous = m_lastSaved.constFind(name);
        if (previous == m_lastSaved.cend()) return !file.exists();
        return file.open(QIODevice::ReadOnly) && file.readAll() == *previous;
    };

    QStringList changes;
    for (auto entry = desired.cbegin(); entry != desired.cend(); ++entry)
    {
        if (m_lastSaved.value(entry.key()) != entry.value())
        {
            changes.append(entry.key());
        }
    }
    QStringList removed;
    for (auto entry = m_lastSaved.cbegin(); entry != m_lastSaved.cend(); ++entry)
    {
        if (!desired.contains(entry.key())) removed.append(entry.key());
    }

    for (const auto& name : changes + removed)
    {
        if (!matchesLoaded(name))
        {
            gtWarning() << tr("Blueprint file changed on disk: %1").arg(name);
            return false;
        }
    }
    for (const auto& name : changes)
    {
        const auto bytes = desired.value(name);
        QString error;
        if (!writeFile(directory.filePath(name), bytes, error))
        {
            gtWarning() << tr("Could not write %1: %2").arg(name, error);
            return false;
        }
        m_lastSaved.insert(name, bytes);
    }
    for (const auto& name : removed)
    {
        if (!QFile::remove(directory.filePath(name))) return false;
        m_lastSaved.remove(name);
    }
    return true;
}

QList<Definition>
Catalog::definitions() const
{
    QList<Definition> result;
    const auto entries = readObject(m_definitions);
    for (auto entry = entries.begin(); entry != entries.end(); ++entry)
    {
        QString error;
        if (auto item = readDefinition(entry->toString().toUtf8(), error))
        {
            result.append(std::move(*item));
        }
    }
    return result;
}

std::optional<Definition>
Catalog::definition(const QString& id) const
{
    QString error;
    return readDefinition(readObject(m_definitions).value(id).toString().toUtf8(), error);
}

void
Catalog::put(const Definition& definition)
{
    auto data = readObject(m_definitions);
    data.insert(definition.id, QString::fromUtf8(writeDefinition(definition)));
    writeObject(m_definitions, data);
}

void
Catalog::remove(const QString& id)
{
    auto data = readObject(m_definitions);
    data.remove(id);
    writeObject(m_definitions, data);
}

QStringList
gt::blueprints::categoryPath(const QString& category)
{
    auto path = category.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (auto& part : path) part = part.trimmed();
    path.removeAll(QString{});
    return path;
}

bool
Catalog::moveBlueprint(const QString& id, const QStringList& category)
{
    auto item = definition(id);
    if (!item || categoryPath(item->category) == category) return false;

    item->category = category.join(QStringLiteral(" / "));
    item->revision = newId();
    put(*item);
    return true;
}

bool
Catalog::renameCategory(const QStringList& category, const QString& name, QString& error)
{
    error.clear();
    if (category.isEmpty()) return false;
    const auto label = name.trimmed();
    if (label == category.constLast()) return false;
    if (label.isEmpty() || label.contains(QLatin1Char('/')))
    {
        error = tr("Enter a category name without a slash.");
        return false;
    }

    auto target = category;
    target.last() = label;
    auto entries = readObject(m_definitions);
    bool changed = false;
    for (auto entry = entries.begin(); entry != entries.end(); ++entry)
    {
        QString readError;
        auto item = readDefinition(entry->toString().toUtf8(), readError);
        if (!item) continue;

        auto path = categoryPath(item->category);
        const auto prefix = path.mid(0, category.size());
        if (prefix == target)
        {
            error = tr("A category named %1 already exists here.").arg(label);
            return false;
        }
        if (prefix != category) continue;

        path[category.size() - 1] = label;
        item->category = path.join(QStringLiteral(" / "));
        item->revision = newId();
        entry.value() = QString::fromUtf8(writeDefinition(*item));
        changed = true;
    }
    if (changed) writeObject(m_definitions, entries);
    return changed;
}

QStringList
Catalog::unavailableFiles() const
{
    return m_unavailable;
}

bool
Catalog::canRecordOrigin() const
{
    return m_originsReadable;
}

std::optional<Origin>
Catalog::origin(const QString& taskUuid) const
{
    const auto entry = readObject(m_origins).value(taskUuid).toObject();
    auto inputs = readInputs(entry["inputs"].toArray());
    const auto id = entry["definition"].toString();
    if (id.isEmpty() || !inputs || !entry["inputs"].isArray()) return std::nullopt;
    return Origin{id, entry["revision"].toString(), entry["name"].toString(),
                  std::move(*inputs)};
}

void
Catalog::recordOrigin(const QString& taskUuid, const Origin& origin)
{
    auto data = readObject(m_origins);
    data.insert(taskUuid, QJsonObject{
        {"definition", origin.definition}, {"revision", origin.revision},
        {"name", origin.name}, {"inputs", writeInputs(origin.inputs)}});
    writeObject(m_origins, data);
}

void
Catalog::removeOrigin(const QString& taskUuid)
{
    auto data = readObject(m_origins);
    data.remove(taskUuid);
    writeObject(m_origins, data);
}
