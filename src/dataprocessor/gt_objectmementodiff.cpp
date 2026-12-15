/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_objectmementodiff.cpp
 *
 *  Created on: 15.03.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_objectmementodiff.h"
#include "gt_objectmemento.h"
#include "gt_externalizedobject.h"
#include "gt_qtutilities.h"
#include "gt_objectio.h"
#include "gt_algorithms.h"
#include "gt_xmlexpr.h"
#include "gt_objectfactory.h"

#include <QCryptographicHash>
#include <QHash>
#include <QBuffer>
#include <QDataStream>

#include <algorithm>
#include <optional>

using PD = GtObjectMemento::PropertyData;

GtObjectMementoDiff::GtObjectMementoDiff(const GtObjectMemento& left,
                                         const GtObjectMemento& right,
                                         GtAbstractObjectFactory* factory)
{
    if (!left.isNull() && !right.isNull())
    {
        QDomElement nullElem;
        if (!makeDiff(left, right, nullElem,
                      factory ? *factory : *gtObjectFactory))
        {
            gtError() << QObject::tr("DIFF FAILED!!!");
        }
    }
}

GtObjectMementoDiff::GtObjectMementoDiff(const QByteArray& byteArray)
{
    setContent(byteArray);
}

GtObjectMementoDiff::GtObjectMementoDiff()
{
}

bool
GtObjectMementoDiff::hasObjectTreeChanges() const
{
    if (isNull())
    {
        return false;
    }

    QDomElement parent = firstChildElement(gt::xml::S_OBJECT_TAG);

    while (!parent.isNull())
    {
        QDomElement diff = parent.firstChildElement();

        while (!diff.isNull())
        {
            if (diff.nodeName() == gt::xml::S_DIFF_OBJ_REMOVE_TAG ||
                    diff.nodeName() == gt::xml::S_DIFF_OBJ_ADD_TAG)
            {
                return true;
            }

            diff = diff.nextSiblingElement();
        }

        parent = parent.nextSiblingElement(gt::xml::S_OBJECT_TAG);
    }

    return false;
}

GtObjectMementoDiff
GtObjectMementoDiff::objectAddBranch(GtObject* child, GtObject* parent)
{
    GtObjectMementoDiff retval;

    QDomElement root = retval.createElement(gt::xml::S_OBJECT_TAG);

    copyAttributes(parent->toMemento().documentElement(), root);

    QDomElement  obj =
        retval.createElement(gt::xml::S_DIFF_OBJ_ADD_TAG);

    obj.appendChild(child->toMemento().documentElement());

    root.appendChild(obj);

    retval.appendChild(root);

    return retval;
}

GtObjectMementoDiff
GtObjectMementoDiff::objectRemoveBranch(GtObject* child, GtObject* parent)
{
    GtObjectMementoDiff retval;

    QDomElement root = retval.createElement(gt::xml::S_OBJECT_TAG);

    copyAttributes(parent->toMemento().documentElement(), root);

    QDomElement  obj =
        retval.createElement(gt::xml::S_DIFF_OBJ_REMOVE_TAG);

    obj.appendChild(child->toMemento().documentElement());

    root.appendChild(obj);

    retval.appendChild(root);

    return retval;
}

bool
GtObjectMementoDiff::appendDiff(const GtObjectMementoDiff& diff)
{
    if (diff.isNull())
    {
        return false;
    }

    QDomElement parent = diff.firstChildElement(gt::xml::S_OBJECT_TAG);

    while (!parent.isNull())
    {
        if (isNull())
        {
            // empty initialization if no nodes exists
            createElement(QString());
        }

        appendChild(parent.cloneNode());

        parent = parent.nextSiblingElement(gt::xml::S_OBJECT_TAG);
    }

    return true;
}

int
GtObjectMementoDiff::numberOfDiffSteps()
{
    if (isNull())
    {
        return 0;
    }

    int retval = 0;

    QDomElement parent = firstChildElement(gt::xml::S_OBJECT_TAG);

    while (!parent.isNull())
    {
        retval++;

        parent = parent.nextSiblingElement(gt::xml::S_OBJECT_TAG);
    }

    return retval;
}

/// helper struct for return value of setup function
struct FetchMementoResult
{
    // indicates if setup was sucessful
    bool success = true;
    // optional replacement for left or right memento
    std::optional<GtObjectMemento> left{}, right{};
};

FetchMementoResult
fetchExternalizedMementos(const GtObjectMemento& leftOrig,
                          const GtObjectMemento& rightOrig,
                          GtAbstractObjectFactory& factory)
{
    auto const externalizationInfoLeft = leftOrig.externalizationInfo(factory);
    if (externalizationInfoLeft.failed()) return {false};

    // not an externalized object -> nothing to do
    if (!externalizationInfoLeft.isExternalizedObject()) return {true};

    auto const externalizationInfoRight = rightOrig.externalizationInfo(factory);
    if (externalizationInfoRight.failed())
    {
        gtError() << QObject::tr("Inconsitency in externalized data for '%1' "
                                 "detected! Aborting diff operation!")
                         .arg(leftOrig.ident());
        return {false};
    }

    assert(externalizationInfoRight.isExternalizedObject());

    // check if we can diff the data
    if (!externalizationInfoLeft.isFetched &&
        !externalizationInfoRight.isFetched &&
        externalizationInfoLeft.hash != externalizationInfoRight.hash)
    {
        gtError() << QObject::tr("Inconsitency in externalized data for '%1' "
                                 "detected! Aborting diff operation!")
                     .arg(leftOrig.ident());
        return { false };
    }

    if (externalizationInfoLeft.isFetched && externalizationInfoRight.isFetched)
    {
        // nothing to do here ->  both object mementos are fetched!
        return {true};
    }

    auto tmpInstanceLeft  = std::unique_ptr<QObject>(externalizationInfoLeft.metaObject->newInstance());
    auto tmpInstanceRight = std::unique_ptr<QObject>(externalizationInfoRight.metaObject->newInstance());

    auto externalizedObjectLeft  = gt::unique_qobject_cast<GtExternalizedObject>(std::move(tmpInstanceLeft));
    auto externalizedObjectRight = gt::unique_qobject_cast<GtExternalizedObject>(std::move(tmpInstanceRight));

    // check if object was recreated successfully
    if (!externalizedObjectLeft ||
        !externalizedObjectRight ||
        !leftOrig.mergeTo(*externalizedObjectLeft, factory) ||
        !rightOrig.mergeTo(*externalizedObjectRight, factory))
    {
        gtError() << QObject::tr("Failed to restore externalized object data "
                                 "of '%1' for diff creation!")
                     .arg(leftOrig.ident());
        return {false};
    }

    // check which memento to fetch
    bool fetchLeft = !externalizationInfoLeft.isFetched;

    auto const& externalizationInfo =
            fetchLeft ? externalizationInfoLeft : externalizationInfoRight;
    auto& objectToFetch =
            fetchLeft ? externalizedObjectLeft  : externalizedObjectRight;
    auto& fetchedObject =
            fetchLeft ? externalizedObjectRight : externalizedObjectLeft;

    // check if object must be fetched
    if (externalizationInfo.hash == fetchedObject->calcExtHash())
    {
        // nothing to do here -> diffs are equal
        return {true};
    }

    if (!objectToFetch->internalize())
    {
        gtError() << QObject::tr("Failed to internalize %1 memento for '%2'!")
                     .arg(fetchLeft ? "left" : "right", leftOrig.ident());
        return {false};
    }

    FetchMementoResult result{true};
    (fetchLeft ? result.left : result.right) = objectToFetch->toMemento();
    return result;
}

namespace
{
//
// Strict structural identity checks for memento pairs.
//
// They compare exactly the byte content the hash computation
// (GtObjectMemento::calculateHashes / propertyHashHelper /
// gt::detail::VariantHasher) feeds into the SHA256 digests:
//   - className, uuid and ident (as in toUtf8, null == empty)
//   - property name, isActive, dataType, property type and the
//     QDataStream byte representation of the value - the very same
//     operator as used by gt::detail::VariantHasher, including its
//     behavior for types that cannot be streamed (type name only)
//   - nested child properties, property containers and child objects,
//     in order
//
// A `true` result therefore guarantees equal fullHash values. The checks
// replace the expensive SHA256 computation for memento pairs that are
// byte-identical; any mismatch falls through to the regular diff path.

bool
variantByteIdentical(const QVariant& a, const QVariant& b)
{
    auto typeA = gt::metaTypeId(a);
    auto typeB = gt::metaTypeId(b);
    if (typeA != typeB)
    {
        return false;
    }

    static const auto type_QString = gt::metaTypeIdFromName("QString");
    static const auto type_QStringList = gt::metaTypeIdFromName("QStringList");

    if (typeA == type_QString)
    {
        // VariantHasher hashes toString().toUtf8(): null and empty
        // strings are not distinguished
        return a.toString() == b.toString();
    }
    else if (typeA == type_QStringList)
    {
        // VariantHasher hashes the toUtf8() of every element: null and
        // empty entries are not distinguished
        const QStringList listA = a.toStringList();
        const QStringList listB = b.toStringList();
        if (listA.size() != listB.size())
        {
            return false;
        }
        for (int i = 0; i < listA.size(); i++)
        {
            if (listA[i] != listB[i])
            {
                return false;
            }
        }
        return true;
    }

    // generic path: identical QDataStream byte representation as used
    // by gt::detail::VariantHasher
    QByteArray bytesA;
    QByteArray bytesB;
    {
        QBuffer buffer(&bytesA);
        buffer.open(QIODevice::WriteOnly);
        QDataStream stream(&buffer);
        stream << a;
    }
    {
        QBuffer buffer(&bytesB);
        buffer.open(QIODevice::WriteOnly);
        QDataStream stream(&buffer);
        stream << b;
    }
    return bytesA == bytesB;
}

bool
propertyByteIdentical(const PD& a, const PD& b)
{
    if (a.name != b.name || a.isActive != b.isActive ||
        a.dataType() != b.dataType() || a.type() != b.type())
    {
        return false;
    }

    if (!variantByteIdentical(a.data(), b.data()))
    {
        return false;
    }

    if (a.childProperties.size() != b.childProperties.size())
    {
        return false;
    }
    for (int i = 0; i < a.childProperties.size(); i++)
    {
        if (!propertyByteIdentical(a.childProperties[i], b.childProperties[i]))
        {
            return false;
        }
    }
    return true;
}

bool
propertyBlocksByteIdentical(const GtObjectMemento& a, const GtObjectMemento& b)
{
    const auto& propsA = a.properties;
    const auto& propsB = b.properties;
    if (propsA.size() != propsB.size())
    {
        return false;
    }
    for (int i = 0; i < propsA.size(); i++)
    {
        if (!propertyByteIdentical(propsA[i], propsB[i]))
        {
            return false;
        }
    }

    const auto& contA = a.propertyContainers;
    const auto& contB = b.propertyContainers;
    if (contA.size() != contB.size())
    {
        return false;
    }
    for (int i = 0; i < contA.size(); i++)
    {
        if (!propertyByteIdentical(contA[i], contB[i]))
        {
            return false;
        }
    }
    return true;
}

bool
mementosByteIdentical(const GtObjectMemento& a, const GtObjectMemento& b)
{
    // the persistence flags (SaveAsOwnFile, IsUnresolved) are part of the
    // memento state: they decide how the memento is serialized and whether
    // its data is complete
    if (a.className() != b.className() || a.uuid() != b.uuid() ||
        a.ident() != b.ident() ||
        a.isFlagEnabled(GtObjectMemento::SaveAsOwnFile) !=
            b.isFlagEnabled(GtObjectMemento::SaveAsOwnFile) ||
        a.isFlagEnabled(GtObjectMemento::IsUnresolved) !=
            b.isFlagEnabled(GtObjectMemento::IsUnresolved) ||
        !propertyBlocksByteIdentical(a, b) ||
        a.dynamicProperties != b.dynamicProperties)
    {
        return false;
    }

    if (a.childObjects.size() != b.childObjects.size())
    {
        return false;
    }
    for (int i = 0; i < a.childObjects.size(); i++)
    {
        if (!mementosByteIdentical(a.childObjects[i], b.childObjects[i]))
        {
            return false;
        }
    }
    return true;
}
} // namespace

bool
GtObjectMementoDiff::makeDiff(const GtObjectMemento& leftOrig,
                              const GtObjectMemento& rightOrig,
                              QDomElement& diffRoot,
                              GtAbstractObjectFactory& factory)
{
    // fast path: strict byte-identical memento pair -> nothing to diff
    if (mementosByteIdentical(leftOrig, rightOrig))
    {
        gtDebug() << QObject::tr("compared object mementos are identical!");
        return true;
    }

    if (leftOrig.uuid() != rightOrig.uuid())
    {
        gtWarning() << QObject::tr("root objects not equal!");
        QDomElement rootError =
            this->createElement(QStringLiteral("ROOT_ERROR"));
        if (diffRoot.isNull())
        {
            this->appendChild(rootError);
        }
        else
        {
            diffRoot.appendChild(rootError);
        }
        return false;
    }

    // left or right memento may needs to be fetched in case it belongs to an
    // externalized object
    auto setup = fetchExternalizedMementos(leftOrig, rightOrig, factory);

    if (!setup.success) return false;

    const GtObjectMemento& left =  setup.left.value_or(leftOrig);
    const GtObjectMemento& right = setup.right.value_or(rightOrig);

    // the diff element is created lazily: merely creating it would already
    // make the document non-null (QDomDocument::isNull), so it is only
    // created if a change is actually found
    // modified child elements are stored in their own element
    // this way we may not want to actually add the diffObj element (if empty)!
    bool diffObjectEmpty = true;
    QDomElement diffObj;
    auto ensureDiffObj = [&]() {
        if (diffObj.isNull())
        {
            diffObj = this->createElement(gt::xml::S_OBJECT_TAG);
            diffObj.setAttribute(gt::xml::S_NAME_TAG, left.ident());
            diffObj.setAttribute(gt::xml::S_UUID_TAG, left.uuid());
            diffObj.setAttribute(gt::xml::S_CLASS_TAG, left.className());
        }
    };

    // check properties & attributes
    if (left.className() != right.className() ||
        left.ident() != right.ident() ||
        !propertyBlocksByteIdentical(left, right) ||
        left.dynamicProperties != right.dynamicProperties)
    {
        diffObjectEmpty = false;
        ensureDiffObj();

        if (left.className() != right.className())
        {
            handleAttributeChange(gt::xml::S_CLASS_TAG,
                                  left.className(),
                                  right.className(),
                                  diffObj);
        }

        if (left.ident() != right.ident())
        {
            handleAttributeChange(gt::xml::S_NAME_TAG,
                                  left.ident(),
                                  right.ident(),
                                  diffObj);
        }


        detectPropertyChanges(left.properties, right.properties, diffObj);
        detectDynamicPropertyChanges(left, right, diffObj);
        detectPropertyContainerChanges(left.propertyContainers,
                                       right.propertyContainers, diffObj);
    }

    // create map of child object uuids
    QHash<QString,int> leftChildIndexMap;
    QHash<QString, int> completeMap;
    QHash<QString, int> indexChangeMap;
    for (int lchildIndex = 0; lchildIndex < left.childObjects.size(); lchildIndex++)
    {
        const GtObjectMemento& lchild(left.childObjects[lchildIndex]);
        leftChildIndexMap.insert(lchild.uuid(), lchildIndex);
        completeMap.insert(lchild.uuid(), lchildIndex);
    }

    // look for modified/added children
    for (int rchildIndex = 0; rchildIndex < right.childObjects.size(); rchildIndex++)
    {
        const GtObjectMemento& rchild (right.childObjects[rchildIndex]);
        auto lchildIter = leftChildIndexMap.find(rchild.uuid());
        if (lchildIter != leftChildIndexMap.end())
        {
            // check for modifications
            // (makeDiff has a fast path for byte-identical pairs)
            const GtObjectMemento& lchild(left.childObjects[*lchildIter]);
            if (!makeDiff(lchild, rchild, diffRoot, factory))
            {
                return false;
            }
            // take item from list to track removed objects
            leftChildIndexMap.erase(lchildIter);
        }
        else
        {
            diffObjectEmpty = false;
            ensureDiffObj();
            // added child
            GtObjectIO oio;
            QDomElement rchildElem = oio.toDomElement(rchild, *this, false);
            handleObjectAdded(rchildElem, rchildIndex, diffObj);

            completeMap.insert(rchild.uuid(), rchildIndex);
            gt::for_each_key(completeMap, [&](const QString& uuid)
            {
                if (uuid != rchild.uuid())
                {
                    if (completeMap.value(uuid) >= rchildIndex)
                    {
                        completeMap.insert(uuid, completeMap.value(uuid) + 1);

                        if (!indexChangeMap.contains(uuid))
                        {
                            indexChangeMap.insert(uuid, 1);
                        }
                        else
                        {
                            indexChangeMap.insert(uuid, indexChangeMap.value(uuid) + 1);
                        }
                    }
                }
            });
        }
    }

    QList<int> leftChildIndexSort = leftChildIndexMap.values();
    std::sort(std::begin(leftChildIndexSort), std::end(leftChildIndexSort));

    // look for removed children
    foreach (int lchildIndex, leftChildIndexSort)
    {
        diffObjectEmpty = false;
        ensureDiffObj();
        const GtObjectMemento& lchild(left.childObjects[lchildIndex]);
        GtObjectIO oio;
        QDomElement lchildElem = oio.toDomElement(lchild, *this, false);
        handleObjectRemoved(lchildElem, lchildIndex, diffObj);

        int completeMapIndex = completeMap.value(lchild.uuid());
        gt::for_each_key(completeMap, [&](const QString& uuid)
        {
            if (uuid != lchild.uuid())
            {
                int index = completeMap.value(uuid);
                if (index > completeMapIndex)
                {
                    if (indexChangeMap.contains(uuid))
                    {
                        indexChangeMap.insert(uuid, indexChangeMap.value(uuid) - 1);
                    }
                    else
                    {
                        indexChangeMap.insert(uuid, -1);
                    }
                }
            }
        });

        if (indexChangeMap.contains(lchild.uuid()))
        {
            indexChangeMap.remove(lchild.uuid());
        }
    }

    gt::for_each_key(indexChangeMap, [&](const QString& uuid)
    {
        if (indexChangeMap.value(uuid) == 0)
        {
            indexChangeMap.remove(uuid);
        }
    });

//  look for index changes
    QHash<QString, int> lchildMap;
    for (int lchildIndex = 0; lchildIndex < left.childObjects.size(); lchildIndex++)
    {
        const GtObjectMemento& lchild(left.childObjects[lchildIndex]);
        lchildMap.insert(lchild.uuid(), lchildIndex);
    }

    QHash<QString,int> rchildMap;
    for (int rchildIndex = 0; rchildIndex < right.childObjects.size(); rchildIndex++)
    {
        const GtObjectMemento& rchild(right.childObjects[rchildIndex]);
        rchildMap.insert(rchild.uuid(), rchildIndex);
    }

    gt::for_each_key(rchildMap, [&](const QString& uuid)
    {
        if (!lchildMap.contains(uuid))
        {
            return;
        }

        int indexOld = lchildMap.value(uuid);
        int indexNew = rchildMap.value(uuid);
        int indexChange = 0;

        if (indexChangeMap.contains(uuid))
        {
            indexChange = indexChangeMap.value(uuid);
        }
        int diff = indexNew - indexOld - indexChange;

        if (diff != 0)
        {
            diffObjectEmpty = false;
            ensureDiffObj();
            const GtObjectMemento& rchild (right.childObjects[indexNew]);
            GtObjectIO oio;
            QDomElement childElem = oio.toDomElement(rchild, *this, false);
            handleIndexChanged(childElem, indexOld, indexNew, diffObj);
        }
    });

    if (!diffObjectEmpty)
    {
        if (diffRoot.isNull())
        {
            this->appendChild(diffObj);
        }
        else
        {
            diffRoot.appendChild(diffObj);
        }
    }
/*    qDebug() << "Result of diff:";
    qDebug() << toByteArray()*/;
    return true;
}

void
GtObjectMementoDiff::handleAttributeChange(const QString& name,
                                           const QString& leftVal,
                                           const QString& rightVal,
                                           QDomElement& diffRoot)
{
    QDomElement attrDiff = this->createElement(gt::xml::S_DIFF_ATTR_CHANGE_TAG);

    attrDiff.setAttribute(gt::xml::S_ID_TAG, name);

    QDomElement oldAttr = this->createElement(gt::xml::S_DIFF_OLDVAL_TAG);
    QDomElement newAttr = this->createElement(gt::xml::S_DIFF_NEWVAL_TAG);

    oldAttr.appendChild(this->createTextNode(leftVal));
    newAttr.appendChild(this->createTextNode(rightVal));

    attrDiff.appendChild(oldAttr);
    attrDiff.appendChild(newAttr);

    diffRoot.appendChild(attrDiff);
}

void
GtObjectMementoDiff::detectPropertyChanges(const QVector<GtObjectMemento::PropertyData>& leftProperties,
                                           const QVector<GtObjectMemento::PropertyData>& rightProperties,
                                           QDomElement& diffRoot)

{
    QHash<QString,const GtObjectMemento::PropertyData*> leftPropMap;
    foreach (const GtObjectMemento::PropertyData& lprop, leftProperties)
    { // cppcheck-suppress useStlAlgorithm
        leftPropMap.insert(lprop.name, &lprop);
    }
    // look for modified / added properties
    foreach (const GtObjectMemento::PropertyData& rprop, rightProperties)
    {
        auto lpropIter = leftPropMap.find(rprop.name);
        if (lpropIter != leftPropMap.end())
        {
            // check for modifications
            const GtObjectMemento::PropertyData& lprop (**lpropIter);
            if (!propertyByteIdentical(lprop, rprop))
            {
                handlePropertyChange(lprop, rprop, diffRoot);
            }
            // take item from list to track removed properties
            leftPropMap.erase(lpropIter);
        }
        else
        {

            // added property, this is not intended to happen!
            gtDebug() << QObject::tr("Property added in diff, name: ") << rprop.name;
            // don't do anything for now

        }
    }
    // look for removed properties
    foreach (const GtObjectMemento::PropertyData* lpropPointer, leftPropMap)
    {
        const GtObjectMemento::PropertyData& lprop (*lpropPointer);
        // removed property, this is not intended to happen!
        gtDebug() << QObject::tr("Property removed in diff, name: ") << lprop.name;
        // don't do anything for now
    }
}

void
GtObjectMementoDiff::detectDynamicPropertyChanges(const GtObjectMemento& left,
                                                  const GtObjectMemento& right,
                                                  QDomElement& diffRoot)
{
    if (left.dynamicProperties == right.dynamicProperties) return;

    QDomElement definitionsChange =
        this->createElement(QStringLiteral("dynamicPropertiesChange"));
    QDomElement oldSnapshot = this->createElement(QStringLiteral("old"));
    QDomElement newSnapshot = this->createElement(QStringLiteral("new"));
    GtObjectIO oio;
    auto dynamicOnlySnapshot = [](const GtObjectMemento& source) {
        GtObjectMemento snapshot;
        snapshot.setClassName(source.className());
        snapshot.setUuid(source.uuid());
        snapshot.setIdent(source.ident());
        snapshot.dynamicProperties = source.dynamicProperties;
        return snapshot;
    };
    oldSnapshot.appendChild(
        oio.toDomElement(dynamicOnlySnapshot(left), *this, true));
    newSnapshot.appendChild(
        oio.toDomElement(dynamicOnlySnapshot(right), *this, true));
    definitionsChange.appendChild(oldSnapshot);
    definitionsChange.appendChild(newSnapshot);
    diffRoot.appendChild(definitionsChange);
}

void
GtObjectMementoDiff::detectPropertyContainerChanges(
    const QVector<GtObjectMemento::PropertyData>& leftContainers,
    const QVector<GtObjectMemento::PropertyData>& rightContainers,
    QDomElement& diffRoot)
{
    // we enforce, that the number of dyanmic properties may not change
    assert (leftContainers.size() == rightContainers.size());

    for (int i = 0; i < leftContainers.size(); ++i)
    {
        const auto& left = leftContainers[i];
        const auto& right = rightContainers[i];

        if (!propertyByteIdentical(left, right))
        {
            detectPropertyContainerChanges(left, right, diffRoot);
        }
    }
}


void
GtObjectMementoDiff::detectPropertyContainerChanges(
    const GtObjectMemento::PropertyData& leftContainer,
    const GtObjectMemento::PropertyData& rightContainer, QDomElement& diffRoot)

{
    assert(leftContainer.name == rightContainer.name);

    const auto& leftEntries = leftContainer.childProperties;
    const auto& rightEntries = rightContainer.childProperties;

    using index_t = int;

    std::vector<std::pair<index_t, PD>> deleted, added;
    std::vector<std::tuple<QString, PD, PD>> changed;

    // search, which entries are  deletedf and changed
    for (int leftIdx = 0; leftIdx < leftEntries.size(); ++leftIdx) {

        const auto& leftEntry = leftEntries[leftIdx];

        auto iter = std::find_if(rightEntries.constBegin(),
                                 rightEntries.constEnd(),
                                 [&leftEntry](const PD& rightData) {
            return rightData.name == leftEntry.name;
        });

        if (iter == rightEntries.cend())
        {
            // this entry was removed
            deleted.emplace_back(leftIdx, leftEntry);
        }
        else
        {
            // check, whether this entry has been changed
            const auto& rightEntry = *iter;
            assert(leftEntry.name == rightEntry.name);

            if (!propertyByteIdentical(leftEntry, rightEntry))
            {
                changed.emplace_back(leftEntry.name, leftEntry, rightEntry);
            }
        }
    }

    // search for added entries
    for (int rightIdx = 0; rightIdx < rightEntries.size(); ++rightIdx) {

        const auto& rightEntry = rightEntries[rightIdx];

        auto iter = std::find_if(leftEntries.constBegin(),
                                 leftEntries.constEnd(),
                                 [&rightEntry](const PD& leftData) {
            return leftData.name == rightEntry.name;
        });

        if (iter == leftEntries.cend())
        {
            // this entry was removed
            added.emplace_back(rightIdx, rightEntry);
        }
    }

    assert(!changed.empty() || !deleted.empty() || !added.empty());

    for (const auto& addedElement : added)
    {
        const auto idx = addedElement.first;
        const auto& elem = addedElement.second;
        handleContainerElementAdded(leftContainer.name, idx, elem, diffRoot);
    }

    for (const auto& removedElement : deleted)
    {
        const auto idx = removedElement.first;
        const auto& elem = removedElement.second;
        handleContainerElementRemoved(leftContainer.name, idx, elem, diffRoot);
    }

    for (const auto& changedElem : changed)
    {
        const auto& nameUUID = std::get<0>(changedElem);
        const auto& before = std::get<1>(changedElem);
        const auto& after = std::get<2>(changedElem);

        handleContainerElementChanged(leftContainer.name, nameUUID,
                                      before, after, diffRoot);
    }
}

void
GtObjectMementoDiff::handleContainerElementAdded(
    QString containerName,
    int idx,
    const PD& data,
    QDomElement& diffRoot)
{
    auto newEntryElem = createElement(
        gt::xml::S_DIFF_PROPCONT_ENTRY_ADDED_TAG);

    newEntryElem.setAttribute(gt::xml::S_NAME_TAG, containerName);
    newEntryElem.setAttribute(gt::xml::S_DIFF_INDEX_TAG, idx);

    QDomElement propertyElem = GtObjectIO().toDomElement(data, *this);
    newEntryElem.appendChild(propertyElem);

    diffRoot.appendChild(newEntryElem);
}

void
GtObjectMementoDiff::handleContainerElementRemoved(
    QString containerName,
    int idx,
    const PD& data,
    QDomElement& diffRoot)
{
    auto removedElem = createElement(
        gt::xml::S_DIFF_PROPCONT_ENTRY_REMOVE_TAG);

    removedElem.setAttribute(gt::xml::S_NAME_TAG, containerName);
    removedElem.setAttribute(gt::xml::S_DIFF_INDEX_TAG, idx);

    QDomElement propertyElem = GtObjectIO().toDomElement(data, *this);
    removedElem.appendChild(propertyElem);

    diffRoot.appendChild(removedElem);
}

void
GtObjectMementoDiff::handleContainerElementChanged(const QString& containerName,
                                                   const QString& elementName,
                                                   const PD& before,
                                                   const PD& after,
                                                   QDomElement& diffRoot)
{
    auto changedElem = createElement(
        gt::xml::S_DIFF_PROPCONT_ENTRY_CHANGE_TAG);

    changedElem.setAttribute(gt::xml::S_NAME_TAG, containerName);
    changedElem.setAttribute(gt::xml::S_ENTRY_NAME_TAG, elementName);

    detectPropertyChanges(before.childProperties, after.childProperties,
                          changedElem);

    diffRoot.appendChild(changedElem);
}

void
GtObjectMementoDiff::handlePropertyChange(const PD& leftProp,
                                          const PD& rightProp,
                                          QDomElement& diffRoot)
{
    // distinguish "types"
    QDomElement diffObj;
    bool diffObjEmpty = true;

    if (GtObjectIO::usePropertyList(leftProp.data()))
    {
        diffObj = this->createElement(gt::xml::S_DIFF_PROPLIST_CHANGE_TAG);
        diffObj.setAttribute(gt::xml::S_NAME_TAG, leftProp.name);

        diffObjEmpty = false;
        QDomElement oldVal = this->createElement(gt::xml::S_DIFF_OLDVAL_TAG);
        QDomElement newVal = this->createElement(gt::xml::S_DIFF_NEWVAL_TAG);

        QString leftVal, leftType;
        QString rightVal, rightType;
        GtObjectIO::propertyListStringType(leftProp.data(), leftVal, leftType);
        GtObjectIO::propertyListStringType(rightProp.data(), rightVal, rightType);

        diffObj.setAttribute(gt::xml::S_TYPE_TAG, leftType);

        oldVal.appendChild(this->createTextNode(leftVal));
        newVal.appendChild(this->createTextNode(rightVal));

        diffObj.appendChild(oldVal);
        diffObj.appendChild(newVal);
    }
    else
    {
        diffObj = this->createElement(gt::xml::S_DIFF_PROP_CHANGE_TAG);
        diffObj.setAttribute(gt::xml::S_NAME_TAG, leftProp.name);
        diffObj.setAttribute(gt::xml::S_TYPE_TAG, leftProp.dataType());

        // handle value changes: compare byte-wise (consistent with the
        // byte-identical gate) instead of relying on QVariant::operator!=,
        // which is version dependent (Qt5 compares some doubles fuzzy,
        // Qt6 strictly)
        if (!variantByteIdentical(leftProp.data(), rightProp.data()))
        {
            diffObjEmpty = false;
            QDomElement oldVal =
                    this->createElement(gt::xml::S_DIFF_OLDVAL_TAG);
            QDomElement newVal =
                    this->createElement(gt::xml::S_DIFF_NEWVAL_TAG);

            oldVal.appendChild(
                        this->createTextNode(
                            GtObjectIO::variantToString(leftProp.data())));
            newVal.appendChild(
                        this->createTextNode(
                            GtObjectIO::variantToString(rightProp.data())));

            diffObj.appendChild(oldVal);
            diffObj.appendChild(newVal);
        }
    }

    // handle further attribute changes
    if (leftProp.isActive != rightProp.isActive)
    {
        diffObjEmpty = false;
        handleAttributeChange(gt::xml::S_ACTIVE_TAG,
                              QVariant(leftProp.isActive).toString(),
                              QVariant(rightProp.isActive).toString(), diffObj);
    }

    // TODO: handle child properties change

    if (!diffObjEmpty)
    {
        diffRoot.appendChild(diffObj);
    }
}

void
GtObjectMementoDiff::handleObjectAdded(const QDomElement& addedObj,
                                       int index,
                                       QDomElement& diffRoot)
{
    QDomElement objAdd =
        this->createElement(gt::xml::S_DIFF_OBJ_ADD_TAG);

    objAdd.setAttribute(gt::xml::S_DIFF_INDEX_TAG,
                        QString::number(index));

    objAdd.appendChild(addedObj);

    diffRoot.appendChild(objAdd);
}

void
GtObjectMementoDiff::handleObjectRemoved(const QDomElement& removedObject,
                                         int index,
                                         QDomElement& diffRoot)
{
    QDomElement objRem =
        this->createElement(gt::xml::S_DIFF_OBJ_REMOVE_TAG);

    objRem.setAttribute(gt::xml::S_DIFF_INDEX_TAG,
                        QString::number(index));

    objRem.appendChild(removedObject);

    diffRoot.appendChild(objRem);
}

void
GtObjectMementoDiff::handleIndexChanged(const QDomElement& changedObject,
                                        int oldIndex, int newIndex,
                                        QDomElement& diffRoot)
{
    QDomElement indChanged =
        this->createElement(gt::xml::S_DIFF_INDEX_CHANGED_TAG);

    indChanged.setAttribute(gt::xml::S_DIFF_NEWVAL_TAG, newIndex);
    indChanged.setAttribute(gt::xml::S_DIFF_OLDVAL_TAG, oldIndex);

    QDomElement obj = this->createElement(gt::xml::S_OBJECT_TAG);
    obj.setAttribute(gt::xml::S_NAME_TAG, changedObject.attribute("name"));
    obj.setAttribute(gt::xml::S_UUID_TAG, changedObject.attribute("uuid"));
    obj.setAttribute(gt::xml::S_CLASS_TAG, changedObject.attribute("class"));

    indChanged.appendChild(obj);

    diffRoot.appendChild(indChanged);
}

void
GtObjectMementoDiff::copyAttributes(const QDomElement& root,
                                    QDomElement& target)
{
    QDomNamedNodeMap rootAttrMap = root.attributes();
    QList<QDomAttr> rootAttributes;

    for (int i = 0; i < rootAttrMap.count(); i++)
    {
        rootAttributes.append(rootAttrMap.item(i).toAttr());
    }

    foreach (QDomAttr attr, rootAttributes)
    {
        target.setAttribute(attr.name(), attr.value());
    }
}
