/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_objectlinkproperty.cpp
 *
 *  Created on: 15.02.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_objectlinkproperty.h"
#include "gt_object.h"
#include "gt_objectfactory.h"
#include "gt_propertyconversionregistry.h"

#include <utility>

GtObjectLinkProperty::GtObjectLinkProperty(const QString& ident,
        const QString& name,
        const QString& brief,
        const QString& uuid,
        GtObject* obj,
        QStringList  allowedClasses,
        bool linkFromSuperClassesEnabled) :
    m_obj(obj),
    m_allowedClasses(std::move(allowedClasses)),
    m_linkFromSuperClassesEnabled(linkFromSuperClassesEnabled)
{
    setObjectName(name);
    setConnectable();

    m_id = ident;
    m_brief = brief;
    m_unitCategory = GtUnit::Category::None;
    m_value = uuid;

    static auto initOnce = []() {
        gtPropConversion().registerConnectionCompatibility(
            GtObjectLinkProperty::staticMetaObject,
            GtObjectLinkProperty::staticMetaObject,
            gt::conversion::defaultConverter,
            // can connect
            [](const GtAbstractProperty& a, // LCOV_EXCL_LINE
               const GtAbstractProperty& b) -> bool {
                const auto& from = static_cast<const GtObjectLinkProperty&>(a);
                const auto& to = static_cast<const GtObjectLinkProperty&>(b);

                const QStringList list1 = from.allowedClasses();

                if (std::any_of(
                        list1.begin(), list1.end(),
                        [&](const auto& s1) { return to.isAllowed(s1); }))
                {
                    return true;
                }

                const QStringList list2 = to.allowedClasses();

                return std::any_of(
                    list2.begin(), list2.end(),
                    [&](const auto& s2) { return from.isAllowed(s2); });
            }

        );

        return 0;
    }();
}

GtObjectLinkProperty::GtObjectLinkProperty(const QString& ident,
        const QString& name,
        const QString& brief,
        GtObject* obj,
        const QStringList& allowedClasses,
        bool linkFromSuperClassesEnabled) :
    GtObjectLinkProperty(ident, name, brief, "", obj, allowedClasses,
                         linkFromSuperClassesEnabled)
{
}

gt::PropertyConfiguration
GtObjectLinkProperty::configuration() const
{
    QVariantList classes;
    for (const auto& className : m_allowedClasses)
    {
        classes.append(className);
    }
    return {{QStringLiteral("allowedClasses"), classes},
            {QStringLiteral("linkFromSuperClasses"),
             m_linkFromSuperClassesEnabled}};
}

bool
GtObjectLinkProperty::applyConfiguration(
    const gt::PropertyConfiguration& config)
{
    const auto classes = config.value(QStringLiteral("allowedClasses"));
    const auto linkFromSuperClasses =
        config.value(QStringLiteral("linkFromSuperClasses"));
    if (config.size() != 2 || classes.userType() != QMetaType::QVariantList ||
        linkFromSuperClasses.userType() != QMetaType::Bool)
    {
        return false;
    }

    QStringList classNames;
    for (const auto& entry : classes.toList())
    {
        if (entry.userType() != QMetaType::QString) return false;
        classNames.append(entry.toString());
    }

    setClassRules(std::move(classNames), linkFromSuperClasses.toBool());
    return true;
}

QVariant
GtObjectLinkProperty::valueToVariant(const QString& unit, bool* success) const
{
    return QVariant::fromValue(getVal(unit, success));
}

bool
GtObjectLinkProperty::setValueFromVariant(const QVariant& val,
        const QString& /*unit*/)
{
    bool ok = false;
    setVal(val.toString(), &ok);

    return ok;
}

void
GtObjectLinkProperty::setAllowedClasses(QStringList classNames)
{
    setClassRules(std::move(classNames), m_linkFromSuperClassesEnabled);
}

void
GtObjectLinkProperty::setClassRules(QStringList classNames,
                                    bool allowSubclasses)
{
    const bool rulesChanged = m_allowedClasses != classNames ||
                              m_linkFromSuperClassesEnabled != allowSubclasses;
    m_allowedClasses = std::move(classNames);
    m_linkFromSuperClassesEnabled = allowSubclasses;

    const auto* target = linkedObject();
    const bool clearLink = target && !isAllowed(*target);
    if (clearLink) m_value.clear();

    if (rulesChanged || clearLink) emit changed();
}

GtObject*
GtObjectLinkProperty::linkedObject(GtObject* root)
{
    if (m_value.isEmpty()) return nullptr;

    GtObject* rootObject = root;

    if (!rootObject && m_obj)
    {
        rootObject = m_obj->findRoot<GtObject*>(m_obj);
    }

    if (!rootObject) return nullptr;

    return rootObject->getObjectByUuid(m_value);
}

GtObject const*
GtObjectLinkProperty::linkedObject(const GtObject* root) const
{
    return const_cast<GtObjectLinkProperty*>(this)
           ->linkedObject(const_cast<GtObject*>(root));
}

void
GtObjectLinkProperty::setOwner(GtObject* owner)
{
    m_obj = owner;
}

GtObject*
GtObjectLinkProperty::object() const
{
    return m_obj;
}

QString
GtObjectLinkProperty::linkedObjectUUID() const
{
    return m_value;
}

const QStringList&
GtObjectLinkProperty::allowedClasses() const
{
    return m_allowedClasses;
}

bool
GtObjectLinkProperty::linkFromSuperClass() const
{
    return m_linkFromSuperClassesEnabled;
}

bool
GtObjectLinkProperty::isAllowed(const QString& className) const
{
    if (m_allowedClasses.contains(className)) return true;

    if (!linkFromSuperClass()) return false;

    // default to GtObjectFactory
    GtAbstractObjectFactory const* factory = gtObjectFactory;

    // prefer factory of object
    if (m_obj && m_obj->factory()) factory = m_obj->factory();

    auto* meta = factory->metaObject(className);
    if (!meta)
    {
        if (factory != gtObjectFactory)
        {
            // check GtObjectFactory (see issue 552, derived factories may not work yet)
            meta = static_cast<GtAbstractObjectFactory const*>(gtObjectFactory)
                       ->metaObject(className);
        }

        if (!meta) return false;
    }

    // check allowed objects repeatively
    return std::any_of(m_allowedClasses.cbegin(), m_allowedClasses.cend(),
                       [=](const QString& cls){
        return gt::isDerivedFromClass(meta, cls);
    });
}
