/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 29.07.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <algorithm>

#include <QCryptographicHash>
#include <QBuffer>
#include <QIODevice>
#include <QDataStream>
#include <QMetaProperty>

#include "gt_externalizedobject.h"
#include "gt_objectmemento.h"
#include "gt_objectio.h"
#include "gt_abstractobjectfactory.h"
#include "gt_objectfactory.h"
#include "gt_abstractproperty.h"
#include "property/gt_dummyproperty.h"
#include "gt_propertystructcontainer.h"
#include "gt_structproperty.h"
#include "gt_exceptions.h"
#include "internal/varianthasher.h"
#include "internal/gt_externalizedobjectprivate.h"

using PD = GtObjectMemento::PropertyData;

namespace
{
using DynamicPropertyData = GtObjectMemento::DynamicPropertyData;

/// Hash construction metadata separately from serialized property values.
void
dynamicPropertyHashHelper(const DynamicPropertyData& property,
                          QCryptographicHash& hash)
{
    QByteArray record;
    QDataStream stream(&record, QIODevice::WriteOnly);
    stream << property.typeId << property.ident << property.name
           << property.brief << property.configuration << property.flags
           << property.category;
    hash.addData(QByteArray::number(record.size()));
    hash.addData(":", 1);
    hash.addData(record);
}

enum class RestorePolicy
{
    // Ignore unknown child IDs. If a value cannot be restored,
    // continue with the remaining properties.
    BestEffort,
    // Stop at the first unknown child ID or invalid value.
    Strict
};

/** Restore values/activation recursively. STRUCT_T nodes carry children
     * only and have no scalar value to restore. In @c BestEffort mode
     * unknown child IDs are ignored and invalid values do not abort the
     * restore of the remaining properties. The call returns @c false
     * if any value could not be restored, so the caller can log a warning.
     */
bool
restorePropertyData(GtAbstractProperty& property, const PD& data,
                    RestorePolicy policy)
{
    bool success = true;

    property.setActive(data.isActive);
    if (data.type() != PD::STRUCT_T &&
        !property.setValueFromVariant(data.data()))
    {
        if (policy == RestorePolicy::Strict) return false;
        success = false;
    }

    for (const auto& childData : data.childProperties)
    {
        auto* child = property.findProperty(childData.name);
        if (!child)
        {
            if (policy == RestorePolicy::Strict) return false;
            continue;
        }
        if (!restorePropertyData(*child, childData, policy))
        {
            if (policy == RestorePolicy::Strict) return false;
            success = false;
        }
    }

    return success;
}

/// Compare complete serialized trees without relying on cached hashes.
bool
hasSamePropertyData(const PD& left, const PD& right)
{
    if (left.name != right.name || left.isActive != right.isActive ||
        left.type() != right.type() || left.dataType() != right.dataType() ||
        left.data() != right.data() ||
        left.childProperties.size() != right.childProperties.size())
        return false;
    for (qsizetype i = 0; i < left.childProperties.size(); ++i)
    {
        if (!hasSamePropertyData(left.childProperties.at(i),
                                 right.childProperties.at(i)))
            return false;
    }
    return true;
}

/// Retain a live instance only when its type and construction metadata match.
bool
hasSameDynamicDefinition(const DynamicPropertyData& definition,
                         const GtAbstractProperty& property,
                         const GtAbstractProperty& candidate)
{
    if (const auto* dummy = qobject_cast<const GtDummyProperty*>(&property))
        return qobject_cast<const GtDummyProperty*>(&candidate) &&
               definition == dummy->originalDefinition();
    if (qobject_cast<const GtDummyProperty*>(&candidate) ||
        typeid(property) != typeid(candidate))
        return false;
    const quint32 flags =
        (property.isReadOnlyConfigured() ? DynamicPropertyData::ReadOnly : 0) |
        (property.isOptional() ? DynamicPropertyData::Optional : 0) |
        (property.isHidden() ? DynamicPropertyData::Hidden : 0) |
        (property.isMonitoring() ? DynamicPropertyData::Monitoring : 0);
    const QString category = property.category() == GtAbstractProperty::Custom
                                 ? property.categoryString()
                                 : QString{};
    return property.propertyFactoryTypeId() == definition.typeId &&
           property.ident() == definition.ident &&
           property.objectName() == definition.name &&
           property.brief() == definition.brief &&
           property.configuration() == definition.configuration &&
           flags == definition.flags && category == definition.category;
}

/** Prevalidate the full memento tree on temporary objects. No live UUID,
     * name, property value or child is touched if a dynamic definition fails.
     */
bool
validateDynamicPropertyTree(const GtObjectMemento& memento,
                            GtAbstractObjectFactory* factory)
{
    GtObject staged;
    if (!memento.mergeDynamicPropertiesTo(staged, factory)) return false;
    for (const auto& child : memento.childObjects)
    {
        // cppcheck-suppress useStlAlgorithm
        if (!validateDynamicPropertyTree(child, factory)) return false;
    }
    return true;
}
} // namespace

GtObjectMemento::GtObjectMemento(const GtObject* obj, bool clone)
{
    if (obj)
    {
        GtObjectIO oio;
        *this = oio.toMemento(obj, clone);
    }
}

GtObjectMemento::GtObjectMemento(const QDomElement& element)
{
    if (!element.isNull())
    {
        GtObjectIO oio;
        *this = oio.toMemento(element);
    }
}

GtObjectMemento::GtObjectMemento(const QByteArray& byteArray)
{

    QDomDocument doc;
    if (!doc.setContent(byteArray))
    {
        return;
    }

    *this = GtObjectIO().toMemento(doc.documentElement());

}

bool
GtObjectMemento::isNull() const
{
    return uuid().isNull();
}

QDomElement
GtObjectMemento::documentElement() const
{
    QDomDocument doc;

    // create XML representation if necessary
    if (!isNull())
    {
        GtObjectIO oio;
        QDomElement e = oio.toDomElement(*this, doc);
        doc.appendChild(e);
    }

    return doc.documentElement();
}

QByteArray
GtObjectMemento::toByteArray() const
{
    QDomDocument doc;
    // create XML representation if necessary
    if (!isNull())
    {
        GtObjectIO oio;
        QDomElement e = oio.toDomElement(*this, doc);
        doc.appendChild(e);
    }

    return doc.toByteArray();
}

const QString&
GtObjectMemento::className() const
{
    return m_className;
}

GtObjectMemento&
GtObjectMemento::setClassName(const QString& classNameValue)
{
    m_className = classNameValue;
    return *this;
}

const QString&
GtObjectMemento::uuid() const
{
    return m_uuid;
}

GtObjectMemento&
GtObjectMemento::setUuid(const QString &uuid)
{
    m_uuid = uuid;
    return *this;
}

const QString&
GtObjectMemento::ident() const
{
    return m_ident;
}

GtObjectMemento&
GtObjectMemento::setIdent(const QString &ident)
{
    m_ident = ident;
    return *this;
}

bool
GtObjectMemento::canCastTo(const QString& classname,
                           GtAbstractObjectFactory* factory)
{
    QStringList classHierarchy = factory->classHierarchy(className());

    return classHierarchy.contains(classname);
}

void
propertyHashHelper(const PD& property, QCryptographicHash& hash,
                                    gt::detail::VariantHasher& variantHasher)
{
    QCryptographicHash propHash(QCryptographicHash::Sha256);

    // hash property
    propHash.addData(property.name.toUtf8());
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    propHash.addData((const char*)&property.isActive, sizeof(property.isActive));
#else
    propHash.addData(QByteArrayView((const char*)&property.isActive,
                                    sizeof(property.isActive)));
#endif
    propHash.addData(property.dataType().toUtf8());

    auto propertyType = property.type();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    propHash.addData((const char*)&propertyType, sizeof(propertyType));
#else
    propHash.addData(QByteArrayView((const char*)&propertyType,
                                    sizeof(propertyType)));
#endif
    variantHasher.addToHash(propHash, property.data());

    // loop recursively through all child properties
    foreach(const auto& p, property.childProperties)
    {
        propertyHashHelper(p, propHash, variantHasher);
    }

    property.hash = propHash.result();

    // hash of all properties
    hash.addData(property.hash);
}

bool
GtObjectMemento::DynamicPropertyData::operator==(
    const DynamicPropertyData& other) const
{
    return typeId == other.typeId && ident == other.ident &&
           name == other.name && brief == other.brief &&
           configuration == other.configuration && flags == other.flags &&
           category == other.category &&
           hasSamePropertyData(propertyData, other.propertyData);
}

void
GtObjectMemento::calculateHashes() const
{
    if (!m_fullHash.isNull())
    {
        return;
    }

    // initialize hash function
    QCryptographicHash hash(QCryptographicHash::Sha256);

    // hash members
    hash.addData(className().toUtf8());
    hash.addData(uuid().toUtf8());
    hash.addData(ident().toUtf8());
    // hash properties
    gt::detail::VariantHasher variantHasher;
    foreach(const auto &p, properties)
    {
        propertyHashHelper(p, hash, variantHasher);
    }

    foreach(const PropertyData &p, propertyContainers)
    {
        propertyHashHelper(p, hash, variantHasher);
    }
    foreach (const auto& property, dynamicProperties)
    {
        if (!property.propertyData.name.isEmpty())
        {
            propertyHashHelper(property.propertyData, hash, variantHasher);
        }
    }

    m_propertyHash = hash.result();
    hash.reset();

    // Definitions participate in full structural identity, but the historic
    // property hash continues to describe only serialized PropertyData.
    for (const auto& property : dynamicProperties)
    {
        dynamicPropertyHashHelper(property, hash);
    }

    m_dynamicDefinitionHash = hash.result();
    hash.reset();

    // hash over property hash and child elements
    hash.addData(m_propertyHash);
    hash.addData(m_dynamicDefinitionHash);
    for (int i = 0; i < childObjects.size(); i++)
    {
        childObjects[i].calculateHashes();
        hash.addData(childObjects[i].m_fullHash);
    }
    m_fullHash = hash.result();
}

bool
GtObjectMemento::isFlagEnabled(GtObjectMemento::Flag flag) const
{
    return m_flags & flag;
}

void
GtObjectMemento::setFlagEnabled(GtObjectMemento::Flag flag, bool enable)
{
    if (enable)
    {
        m_flags = m_flags | flag;
    }
    else
    {
        m_flags = m_flags & ~flag;
    }
}

bool
GtObjectMemento::isRestorable(GtAbstractObjectFactory* factory) const
{
    if (isNull() || !factory)
    {
        gtWarning() << QObject::tr("memento is NULL!");
        return false;
    }

    if (!factory->knownClass(className()))
    {
        gtWarning() << QObject::tr("class ") << className()
                    << QObject::tr(" not known!");
        return false;
    }

    // Dynamic types are resolved at restore time. An unavailable type is
    // recoverable through GtDummyProperty and must not make the entire
    // containing object unrestorable.
    if (!std::all_of(dynamicProperties.cbegin(), dynamicProperties.cend(),
                     [](const DynamicPropertyData& property) {
                         return gt::isJsonLikePropertyConfiguration(
                                    property.configuration) &&
                                !property.ident.isEmpty() &&
                                !property.typeId.isEmpty();
                     }))
        return false;


    return std::all_of(childObjects.begin(), childObjects.end(),
                       [&factory](const GtObjectMemento& child) {
        return child.isRestorable(factory);
    });
}

PD&
GtObjectMemento::PropertyData::setData(const QVariant& val)
{
    _data = val;
    _dataType = val.typeName();
    return *this;
}

PD&
GtObjectMemento::PropertyData::toStruct(const QString& structTypeName)
{
    _type = STRUCT_T;
    _dataType = structTypeName;
    _data = QVariant{}; // null
    return *this;
}


PD&
GtObjectMemento::PropertyData::fromQMetaProperty(const QMetaProperty& prop,
                                                 const QVariant& val)
{
    name = prop.name();
    setData(val);
    if (prop.isEnumType())
    {
        _type = ENUM_T;
        _dataType = prop.typeName();
        QMetaEnum e = prop.enumerator();
        _data = QString(e.valueToKey(_data.toInt()));
    }

    return *this;
}

const GtObjectMemento*
GtObjectMemento::findChildByUuid(const QString &uuid) const
{
    auto iter = std::find_if(childObjects.begin(), childObjects.end(),
                             [&uuid](const GtObjectMemento& child) {
                                 return uuid == child.uuid();
                             });

    if (iter == childObjects.end())
    {
        return nullptr;
    }

    return &*iter;
}

const GtObjectMemento::PropertyData *
GtObjectMemento::findPropertyByName(const QVector<PropertyData> &list,
                                    const QString& name)
{
    auto iter = std::find_if(std::begin(list), std::end(list),
                 [&name](const PropertyData& childProp) {
        return childProp.name == name;
    });

    return iter != list.end() ? &*iter : nullptr;
}

GtObjectMemento::ExternalizationInfo
GtObjectMemento::externalizationInfo(const GtAbstractObjectFactory& factory) const
{
    using namespace gt::internal;

    auto* metaObject = factory.metaObject(m_className);

    if (!metaObject)
    {
        // Check if object has properties of externalized object to check if
        // memento belongs to an externalized object. Note: May produce false
        // positives if other class registers the same property names though
        // very unlikely
        auto* pFetched =
            findPropertyByName(properties, S_EXT_OBJECT_PROP_IS_FETCHED);
        auto* pHash = findPropertyByName(properties, S_EXT_OBJECT_PROP_HASH);

        if (pHash && pFetched)
        {
            gtError() << QObject::tr(
                "Failed to retrieve externalization info from "
                "unknown memento for '%1'!");
            return {false};
        }
        return {true};
    }

    if (!metaObject->inherits(&GtExternalizedObject::staticMetaObject))
    {
        return {true};
    }

    auto* pFetched = findPropertyByName(properties, S_EXT_OBJECT_PROP_IS_FETCHED);
    auto* pHash = findPropertyByName(properties, S_EXT_OBJECT_PROP_HASH);

    if (!pFetched || !pHash)
    {
        gtError() << QObject::tr("Failed to retrieve externalization info from "
                                 "memento for '%1'!")
                     .arg(m_className);
        return {false};
    }

    return ExternalizationInfo{
        pFetched->data().toBool(),
        pHash->data().toByteArray(),
        metaObject,
    };
}

bool
readProperty(const PD& p, GtObject& obj)
{

    QString fieldType = p.dataType();
    QString fieldName = p.name;

    if (fieldType.isEmpty() || fieldName.isEmpty())
    {
        return false;
    }

    auto* prop = obj.findProperty(fieldName);

    if (prop)
    {
        if (!restorePropertyData(*prop, p, RestorePolicy::BestEffort))
            return false;
        // TODO: should this be set by the reader ???
        //prop->setOptional(p.isOptional);
    }
    // set the data to a qproperty
    else if (obj.property(fieldName.toLatin1()) != p.data() &&
             !obj.setProperty(fieldName.toLatin1(), p.data()))
    {
        return false;
    }

    return true;
}


void
readProperties(const GtObjectMemento& memento,
               GtObject& obj)
{
    assert(obj.uuid() == memento.uuid());

    assert(!obj.isDummy());


    for (auto const & p :  memento.properties)
    {
        bool success = readProperty(p, obj);

        if (!success)
        {
            gtWarning().medium()
                << QObject::tr("Unknown property '%1' of object "
                               "'%2' (type=%3) ignored").arg(
                                   p.name,
                                   memento.ident(),
                                   obj.metaObject()->className());

        }
    }
}

void
gt::importStructEntryFromMemento(const PD& propStruct,
                                 // cppcheck-suppress constParameter
                                 GtPropertyStructInstance& structEntry)
{
    assert(propStruct.type() == PD::STRUCT_T);

    // Restore member values recursively so that nested sub-properties
    // (e.g. values inside GtModeProperty branches) are restored as well.
    // This matches the behavior of readProperties() for regular properties.
    if (!restorePropertyData(structEntry, propStruct,
                             RestorePolicy::BestEffort))
    {
        gtWarning() << QObject::tr("Failed to restore struct entry of type '%1'"
                                   " from memento")
                           .arg(structEntry.typeName());
    }
}

void createNewStructEntryFromMemento(const PD& propStruct, GtPropertyStructContainer& c)
{
    // all entries must be struct. Since the user cannot
    // modify a memento directly, an assertion is best here
    assert(propStruct.type() == PD::STRUCT_T);

    try
    {
        auto& structEntry = c.newEntry(propStruct.dataType(),
                                       propStruct.name);

        gt::importStructEntryFromMemento(propStruct, structEntry);

    }
    catch (GTlabException& e)
    {
        // might fail, if the datatype cannot be created in newEntry
        gtError() << e.what();
    }

}

void mergePropertyContainer(const PD& prop, GtPropertyStructContainer& c)
{
    assert(prop.name == c.ident());

    // search, all entries not in memento. If so, schedule for deletion
    std::vector<QString> idsToDelete;

    for (const auto& entryInC : c)
    {
        auto entryInMemento = std::find_if(std::begin(prop.childProperties),
                                           std::end(prop.childProperties),
                                           [&entryInC](const PD& entryInMemento) {
            return entryInMemento.name == entryInC.ident();
        });

        if (entryInMemento == prop.childProperties.end() ||
            entryInMemento->dataType() != entryInC.typeName())
        {
            // entry not in memento or it is incompatible
            idsToDelete.push_back(entryInC.ident());
        }
    }

    // delete all entries in c not found in memento
    for (const auto& idToDelete : idsToDelete)
    {
        auto iter = c.findEntry(idToDelete);
        // cppcheck-suppress assertWithSideEffect
        assert(iter != c.end());
        c.removeEntry(iter);
    }

    idsToDelete.clear();

    // at this time, c only contains elements in the memento, but the memento could also contain
    // elements not in c
    for (const auto& entryInMemento : prop.childProperties)
    {
        auto entryInC = c.findEntry(entryInMemento.name);

        if (entryInC != c.end())
        {
            // by construction of upper code
            assert(entryInC->typeName() == entryInMemento.dataType());

            // yes, we found the object, merge it
            gt::importStructEntryFromMemento(entryInMemento, *entryInC);
        }
        else {
            // create a new entry
            createNewStructEntryFromMemento(entryInMemento, c);
        }
    }
}

void
mergeAllPropertyContainers(const GtObjectMemento& memento, GtObject& obj)
{
    const auto& memPropConts = memento.propertyContainers;


    for (GtPropertyStructContainer & c : obj.propertyContainers())
    {
        auto iter = std::find_if(std::begin(memPropConts), std::end(memPropConts),
                    [&c](const GtObjectMemento::PropertyData& mementoProp) {
            return mementoProp.name == c.ident();
        });

        if (iter != std::end(memPropConts))
        {
            mergePropertyContainer(*iter, c);
        }
        else
        {
            gtWarning().noquote().nospace()
                    << "No memento found for property container '"
                    << c.ident() << "' of object '" << memento.ident() << "'.";
        }
    }
}

std::unique_ptr<GtObject>
GtObjectMemento::restoreObject(GtAbstractObjectFactory* factory,
                               ConnectionInitialization initialization) const
{
    if (!factory)
    {
        gtFatal() << QObject::tr("no factory set!") << QStringLiteral("(")
                  << className() << QStringLiteral(")");
        return nullptr;
    }

    std::unique_ptr<GtObject> obj(toObject(*factory, nullptr, initialization));
    if (!obj)
    {
        gtWarning() << QObject::tr("object not properly restored!")
                    << QStringLiteral("(object: '%1', class: '%2'")
                           .arg(ident(), className());
    }
    return obj;
}

std::unique_ptr<GtObject>
GtObjectMemento::toObject(GtAbstractObjectFactory& factory) const
{
    return std::unique_ptr<GtObject>(
        toObject(factory, nullptr, ConnectionInitialization::Automatic));
}

GtObject*
GtObjectMemento::toObject(GtAbstractObjectFactory& factory, GtObject* parent,
                          ConnectionInitialization initialization) const
{
    auto makeDummy = [parent](const QString& msg) -> std::unique_ptr<GtObject> {
        gtLogOnce(Trace) << msg;
        auto newObj = std::make_unique<GtObject>(parent);
        newObj->makeDummy();
        return newObj;
    };

    std::unique_ptr<GtObject> obj;

    if (parent)
        obj.reset(factory.makeChild(className(), *parent));
    else
        obj = factory.makeObject(className());

    if (!obj)
    {
        // no class found in factory. we need a dummy object here
        obj = makeDummy(QObject::tr("Creating dummy object "
                                    "for unknown class %1.'").arg(className()));
    }

    if (isFlagEnabled(IsUnresolved))
    {
        obj->makeDummy();
        obj->setFlag(GtObject::SaveAsOwnFile, true);
    }

    if (!mergeTo(*obj, &factory, initialization))
    {
        return nullptr;
    }

    return obj.release();
}

bool
GtObjectMemento::mergeTo(GtObject& obj, GtAbstractObjectFactory& factory) const
{
    return mergeTo(obj, &factory, ConnectionInitialization::Automatic);
}

bool
GtObjectMemento::mergeTo(GtObject& obj) const
{
    return mergeTo(obj, nullptr, ConnectionInitialization::Automatic);
}

bool
GtObjectMemento::mergeTo(GtObject& obj, GtAbstractObjectFactory* factory,
                         ConnectionInitialization initialization) const
{

    if (!validateDynamicPropertyTree(*this, factory)) return false;

    if (!obj.isDummy() && obj.metaObject()->className() != className())
    {
        return false;
    }

    // Keep failed dynamic merges from changing the live object's identity.
    if (!obj.isDummy() && !isFlagEnabled(IsUnresolved) &&
        !mergeDynamicPropertiesTo(obj, factory))
        return false;

    obj.setUuid(uuid());
    obj.setObjectName(ident());

    if (isFlagEnabled(IsUnresolved))
    {
        // we need to make it a dummy, to avoid changing the original object
        // and to highlight a problem
        gtLogOnce(Trace)
            << QObject::tr("Creating dummy object for unresolved object '%1'")
                   .arg(ident());
        obj.makeDummy();
        obj.importMementoIntoDummy(*this);
        obj.setFlag(GtObject::SaveAsOwnFile, true);

        // hide childs to not confuse the user
        auto childs = obj.findDirectChildren<GtObject*>();
        for (GtObject* c : childs) c->setUserHidden(true);
    }
    else if (!obj.isDummy())
    {
        ::readProperties(*this, obj);
        ::mergeAllPropertyContainers(*this, obj);
    }
    else
    {
        obj.importMementoIntoDummy(*this);
    }


    // We keep track of old objects, which need to be deleted later.
    // There are two exceptions:
    //   - a child is a default object. Then, it must not be deleted
    //   - a memento was merged into a child. Then, the child must be kept as well
    QList<GtObject*> oldChildObjs = obj.findDirectChildren<GtObject*>();

    // loop over all childs in memento, that are not yet in the object
    for (auto const & mementoChild : childObjects)
    {
        // find object with same ident
        const auto child = obj.findDirectChild<GtObject*>(mementoChild.ident());

        // check, whether this object can be merged
        if (child &&
            child->metaObject()->className() == mementoChild.m_className &&
            (child->uuid() == mementoChild.uuid() || child->isDefault()))
        {
            if (!mementoChild.mergeTo(*child, factory, initialization))
                return false;

            // since memento has been merged to child, child needs to be kept
            oldChildObjs.removeOne(child);
        }
        else
        {
            if (!factory) return false;
            // we need to create a new object
            const GtObject* newobj =
                mementoChild.toObject(*factory, &obj, initialization);
            if (!newobj) return false;
        }
    }

    // Clean up all old childs, which have not been merged
    for (auto& child : oldChildObjs)
    {
        assert(child);
        if (!child->isDefault()) delete child;
    }

    obj.notifyObjectDataMerged(initialization);

    return true;
}

bool
GtObjectMemento::mergeDynamicPropertiesTo(
    GtObject& obj, const GtAbstractObjectFactory* factory) const
{
    if (!factory) factory = obj.factory();
    // Construct and validate candidates before changing ownership or views.
    QList<GtAbstractProperty*> retained;
    std::vector<std::unique_ptr<GtAbstractProperty>> replacements;
    QStringList order;
    std::vector<std::pair<GtAbstractProperty*, const PD*>> retainedData;
    QSet<QString> ids;
    for (const auto& definition : dynamicProperties)
    {
        if (definition.ident.isEmpty() || ids.contains(definition.ident) ||
            !gt::isJsonLikePropertyConfiguration(definition.configuration))
            return false;
        ids.insert(definition.ident);
        auto* current = obj.findProperty(definition.ident);
        std::unique_ptr<GtAbstractProperty> property;
        // The Core registry also holds the built-in and module property types.
        const auto* registry = factory;
        if (!registry || !registry->hasPropertyFactory(definition.typeId))
            registry = gtObjectFactory;
        if (registry->hasPropertyFactory(definition.typeId))
        {
            property = gt::createProperty(*registry, definition.typeId,
                                          definition.ident);
        }
        if (property)
        {
            property->setObjectName(definition.name);
            property->setBrief(definition.brief);
            property->setReadOnly(
                definition.hasFlag(DynamicPropertyData::ReadOnly));
            property->setOptional(
                definition.hasFlag(DynamicPropertyData::Optional));
            property->hide(definition.hasFlag(DynamicPropertyData::Hidden));
            property->setMonitoring(
                definition.hasFlag(DynamicPropertyData::Monitoring));
            if (!definition.category.isEmpty())
                property->setCategory(definition.category);
            if (!property->applyConfiguration(definition.configuration))
                property.reset();
        }
        if (!property)
        {
            property = std::make_unique<GtDummyProperty>(definition);
        }
        property->setPropertyFactoryTypeId(definition.typeId);
        auto* candidate = property.get();
        if (!qobject_cast<GtDummyProperty*>(candidate) &&
            !definition.propertyData.name.isEmpty() &&
            !restorePropertyData(*candidate, definition.propertyData,
                                 RestorePolicy::Strict))
            return false;

        // Retain compatible instances so clients keep their pointers/connections.
        if (current &&
            hasSameDynamicDefinition(definition, *current, *candidate))
        {
            retained.push_back(current);
            retainedData.emplace_back(current, &definition.propertyData);
        }
        else
        {
            replacements.push_back(std::move(property));
        }
        order.push_back(definition.ident);
    }

    // Commit the staged order and ownership only after every candidate passed.
    if (!obj.replaceDynamicProperties(retained, std::move(replacements), order,
                                      factory))
        return false;

    // Restore prevalidated values on retained instances after the commit.
    for (const auto& entry : retainedData)
    {
        if (entry.second->name.isEmpty() ||
            qobject_cast<GtDummyProperty*>(entry.first))
            continue;
        if (!restorePropertyData(*entry.first, *entry.second,
                                 RestorePolicy::Strict))
            return false;
    }
    return true;
}
