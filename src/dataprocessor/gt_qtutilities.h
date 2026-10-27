/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_qtutilities.h
 *
 *  Author: Martin Siggel (AT-TW)
 *  Tel.: +49 2203 601 2264
 */

#ifndef GT_QTUTILITIES_H
#define GT_QTUTILITIES_H

#include "gt_typetraits.h"
#include "gt_platform.h"

#include <gt_datamodel_exports.h>

#include <QObject>

#include <memory>

namespace gt
{

/**
 * @brief Similiar to const_cast but exclusively for casting a container of
 * pointers to a container of const pointers.
 * Cannot be used the other way around.
 *
 * Usage:
 *
 * std::vector<int*> ptrs = ...;
 *
 * std::vector<int const*> const_ptrs = gt::container_const_cast(ptrs);
 *
 * @param contianer Container to cast
 * @return Const container
 */
template<template<class...> class Vec, typename... T>
inline auto& container_const_cast(Vec<T...>& contianer)
{
    void* ptr = static_cast<void*>(&contianer); // :)
    return *static_cast<Vec<gt::trait::to_const_t<T>...>*>(ptr);
}

/**
 * @brief Overload for const l-values
 * @param container Container to cast
 * @return Const container
 */
template<template<class...> class Vec, typename... T>
inline auto const& container_const_cast(Vec<T...> const& contianer)
{
    void const* ptr = static_cast<void const*>(&contianer); // :)
    return *static_cast<Vec<gt::trait::to_const_t<T>...> const*>(ptr);
}

/**
 * @brief Overlaod for r-values
 * @param container Container to cast
 * @return Const container
 */
template<template<class...> class Vec, typename... T>
inline auto container_const_cast(Vec<T...>&& contianer)
{
    void* ptr = static_cast<void*>(&contianer); // :)
    return *static_cast<Vec<gt::trait::to_const_t<T>...>*>(ptr);
}

/**
 * @brief Merges missing key-value pairs into `dest`. If the key exists,
 * it is skipped.
 * @note For QMultiMap/QMultiHash or similar only the last item is inserted
 * @param dest Destination map-like object (must have Key-Value insert function)
 * @param source Source map-like object (must have Key-Value-Iterator)
 */
template <typename DestinationMap, typename SourceMap,
          typename = std::enable_if_t<
              gt::trait::has_key_value_iterators<SourceMap>::value>>
void
insertMissingInto(DestinationMap& dest, const SourceMap& source)
{
    for (auto it = source.keyValueBegin(); it != source.keyValueEnd(); ++it)
    {
        const auto& kv = *it;
        const auto& k = kv.first;
        const auto& v = kv.second;
        if (qAsConst(dest).find(k) == dest.cend()) dest.insert(k, v);
    }
}

/**
 * @brief Performs a ownership transfer between unique pointers
 *
 * This transfers the ownership of the source pointer to the target
 * pointer
 *
 * Usage:
 *
 *  std::unique_ptr<Base> basePtr = ...;
 *  std::unique_ptr<Derived> = transfer_unique(std::move(basePtr), [](Base* base) {
 *      return qobject_cast<Derived*>(base);
 *  });
 *
 * @param src
 * @return
 */
template <typename Base, typename TransferFunction>
inline auto
transfer_unique(std::unique_ptr<Base>&& basePtr,
                TransferFunction&& transferFunc) noexcept

    -> std::unique_ptr<std::remove_pointer_t<
        decltype(std::declval<TransferFunction>()(std::declval<Base*>()))>>

{
    using TransferredType = std::remove_pointer_t<
        decltype(std::declval<TransferFunction>()(std::declval<Base*>()))>;

    auto derivedPtr = std::unique_ptr<TransferredType>(
        std::forward<TransferFunction>(transferFunc)(basePtr.get()));

    if (derivedPtr)
    {
        basePtr.release(); // transfer ownership
        return derivedPtr;
    }

    return {};
}

/**
 * @brief Returns whether the meta object has a default invokable constructor
 * using the QMetaObject.
 *
 * Example of a default invocable constructor:
 *
 *   class MyObject : public QObject {
 *       Q_OBJECT // <- required
 *   public
 *       Q_INVOKABLE MyObject(); // <- default constructor must be Q_INVOKABLE
 *       // ...
 *   };
 *
 * @param metaObject Meta object to check
 * @return Whether the meta object has a default invokable constructor
 */
GT_NO_DISCARD
GT_DATAMODEL_EXPORT
bool isDefaultConstructible(const QMetaObject& metaObject);

/**
 * @brief Returns true if all meta objects in the given list-type are default
 * constructible using the QMetaObject
 * @tparam List Any type with a begin() and end() function
 * @param list List of meta objects
 * @return Whether all meta objects are default constructible
 */
template <
    typename List,
    typename Iter = decltype(std::declval<const List&>().begin()),
    typename = std::enable_if_t<std::is_same<
        QMetaObject, typename std::iterator_traits<Iter>::value_type>::value>>
GT_NO_DISCARD bool
areDefaultConstructible(const List& list)
{
    return std::all_of(list.begin(), list.end(), gt::isDefaultConstructible);
}

/**
 * @brief Returns true if the meta object is derived of the class type `T`.
 * This includes if the meta object is of type `T`.
 * @tparam T Target class type
 * @param metaObject Meta object
 * @return Whether the meta object is derived of `T`
 */
template <typename T>
GT_NO_DISCARD bool
isDerivedOf(const QMetaObject& metaObject)
{
    return metaObject.inherits(&T::staticMetaObject);
}

/**
 * @brief Returns true if all meta objects in the given list-type are derived
 * of the class type `T`. This includes if the meta object is of type `T`.
 * @tparam T Target class type
 * @tparam List Any type with a begin() and end() function
 * @param list List of meta objects
 * @return Whether all meta objects are derived of `T`
 */
template <
    typename T, typename List,
    typename Iter = decltype(std::declval<const List&>().begin()),
    typename = std::enable_if_t<std::is_same<
        QMetaObject, typename std::iterator_traits<Iter>::value_type>::value>>
GT_NO_DISCARD bool
areDerivedOf(const List& list)
{
    return std::all_of(list.begin(), list.end(), gt::isDerivedOf<T>);
}

/**
 * @brief Returns the class hioerarchy of the corresponding class as a string
 * list where the first entry is the querried class and the last entry is the
 * top most base class (ascending order)
 * @param metaObject Meta object to query
 * @return Ascending class hierarchy
 */
GT_DATAMODEL_EXPORT
QStringList classHierarchy(const QMetaObject& metaObject);

/**
 * @brief Performs a qobject_cast for unique pointers
 *
 * This transfers the ownership of the source pointer to the target
 * pointer
 *
 * Usage:
 *
 * std::unique_ptr<Base> base = ...;
 *
 * std::unique_ptr<Derived> derived = gt::unique_qobject_cast<Derived>(std::move(base));
 *
 * @param src
 * @return
 */
template<typename Derived, typename Base>
inline std::unique_ptr<Derived>
unique_qobject_cast(std::unique_ptr<Base>&& basePtr) noexcept
{
    return transfer_unique(std::move(basePtr), [](Base* base) {
            return qobject_cast<Derived*>(base);
    });
}

/**
 * @brief Transforms the container into a stringlist of its object names
 * @param t Container to transform
 * @return object names in container
 */
template <typename Container,
          typename T = gt::trait::value_t<Container>,
          gt::trait::enable_if_ptr_derived_of_qobject<T> = true>
inline QStringList
objectNames(Container const& t)
{
    QStringList names;
    std::transform(std::begin(t), std::end(t),
                   std::back_inserter(names), [](auto const* t){
        assert(t);
        return t->objectName();
    });
    return names;
}

/**
 * @brief Filters out any object that is derived of T and returns a them as a
 * new list.
 * @param objects Objects to filter
 * @tparam T Class to filter. Must be derived of QObject
 * @return List of Ts
 */
template <typename T, typename Container,
          typename Value = trait::value_t<Container>,
          trait::enable_if_ptr_derived_of_qobject<Value> = true>
inline QList<T>
filterObjects(Container const& objects)
{
    QList<T> filtered;
    for (QObject* obj : objects)
    {
        if (auto* proj = qobject_cast<T>(obj)) filtered << proj;
    }
    return filtered;
}

namespace detail
{

template<typename ObjectList, typename GetNameFunc>
inline QString
makeUniqueNameImpl(const QString& name,
                         const ObjectList& objs,
                         const GetNameFunc& getName,
                         QString initName = {},
                         int iteration = 2)
{
    auto iter = std::find_if(std::begin(objs), std::end(objs),
                             [&](const auto& o) {
        return name == getName(o);
    });

    if (iter == std::end(objs)) return name;

    if (initName.isEmpty()) initName = name;

    QString newName = initName +
                      QStringLiteral("[") +
                      QString::number(iteration) +
                      QStringLiteral("]");

    return makeUniqueNameImpl(
                newName, objs, getName, std::move(initName), iteration + 1);
}

} // namespace detail

/**
 * @brief Returns a unique name given a list of objects names
 *
 * @param name The base name. If e.g. "aa" already exists, "aa[1]" is returned
 * @param objs List of objects to query from
 * @param func A function to get the name from an object
 * @return A unique name
 */
template<typename ObjectList, typename GetNameFunc>
inline QString
makeUniqueName(const QString& name,
               const ObjectList& objs,
               const GetNameFunc& getName)
{
    if (name.isEmpty()) return {};

    return detail::makeUniqueNameImpl(name, objs, getName);
}

/**
 * @brief Returns a unique name given a list of names
 *
 * @param name The base name. If e.g. "aa" already exists, "aa[1]" is returned
 * @param names List of names to query from
 * @return A unique name
 */
template<typename StringList,
         typename T = trait::value_t<StringList>,
         trait::enable_if_convertible<T, QString> = true>
inline QString
makeUniqueName(const QString& name, const StringList& names)
{
    if (name.isEmpty()) return {};

    return detail::makeUniqueNameImpl(
                name, names, [](const auto& listItem) -> QString {
        return listItem;
    });
}

/**
 * @brief Creates an unique object name based on given initial string and
 * a parent object reference.
 *
 * @param name Initial object name
 * @param parent Parent object
 * @return Unique object name
 */
inline QString
makeUniqueName(const QString& name, const QObject& parent)
{
    if (name.isEmpty()) return {};

    auto const childs = parent.findChildren<const QObject*>(
                            QString{}, Qt::FindDirectChildrenOnly);

    return detail::makeUniqueNameImpl(name, childs, [](const QObject* o){
        return o->objectName();
    });
}

/**
 * @brief Overload that accepts an object pointer. If the pointer is null name
 * is returned
 * @param name Initial object name
 * @param parent Parent object
 * @return Unique object name
 */
inline QString
makeUniqueName(const QString& name, const QObject* parent)
{
    return parent ? gt::makeUniqueName(name, *parent) : name;
}

/**
 * @brief Overload that accepts an object directly. Find a unique object name
 * based on its current object name or the name provided.
 * Checks its siblings for a the same name.
 * @param object Object
 * @param name Custom object name
 * @return Unique object name
 */
inline QString
makeUniqueName(QObject const& obj, QString const& name = {})
{
    QString objectName = name.isEmpty() ? obj.objectName() : name;

    if (auto* parent = obj.parent())
    {
        auto list = parent->findChildren<QObject const*>(
                        QString{}, Qt::FindDirectChildrenOnly);

        list.removeOne(&obj);

        return gt::detail::makeUniqueNameImpl(objectName, list,
                                              [](QObject const* o){
            return o->objectName();
        });
    }

    return objectName;
}

/**
 * @brief Method for setting a unique object name based on its object name or
 * the name provided. Checks only its siblings for a the same name.
 * @param object Object
 * @param name Custom object name
 */
inline void
setUniqueName(QObject& obj, QString const& name = {})
{
    obj.setObjectName(makeUniqueName(obj, name));
}

/**
 * @brief Returns the QMetaType id of the variant
 */
GT_DATAMODEL_EXPORT int
metaTypeId(const QVariant& v);

/**
 * @brief Returns the QMetaType id from the type name
 */
GT_DATAMODEL_EXPORT int
metaTypeIdFromName(const char* name);

/**
 * @brief Returns, whether a certain type name is known to Qt
 */
GT_DATAMODEL_EXPORT bool
metaTypeNameIsRegistered(const char* typeName);

/**
 * @brief Compares two QVariants
 *
 * Two to API incompatibilities of Qt, we provide a wrapper here
 * that wraps either a<b, a.compare(b), QVariant::compare(a, b)
 * depending on what the Qt Version allows
 *
 * @param a Param 1
 * @param b Param 2
 * @return -1 if a<b, 0 if a=b, 1 if a>b
 */
GT_DATAMODEL_EXPORT int
qvariantCompare(const QVariant& a, const QVariant& b);

} // namespace gt

#endif // GT_QTUTILITIES_H
