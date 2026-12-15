/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 * Source File: gt_objectmementodiff.h
 *
 *  Created on: 15.03.2016
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */
#ifndef GTOBJECTMEMENTODIFF_H
#define GTOBJECTMEMENTODIFF_H

#include "gt_datamodel_exports.h"
#include "gt_objectmemento.h"

#include <QDomDocument>
#include <QHash>
#include <QByteArray>

class QDomElement;
class GtObject;


/**
 * @brief The GtObjectMementoDiff class
 */
class GT_DATAMODEL_EXPORT GtObjectMementoDiff : protected QDomDocument
{
public:
    using QDomDocument::isNull;
    using QDomDocument::documentElement;
    using QDomDocument::toByteArray;
    /**
     * @brief GtObjectMementoDiff
     * @param left Memento before change
     * @param right Memento after change.
     * @param factory Factory to create memento diff. By default it uses
     * `GtObjectFactory`, if left invalid.
     */
    GtObjectMementoDiff(const GtObjectMemento& left,
                        const GtObjectMemento& right,
                        GtAbstractObjectFactory* factory = nullptr);

    explicit GtObjectMementoDiff(const QByteArray& byteArray);

    /**
     * @brief Creates an empty diff.
     */
    GtObjectMementoDiff();

    /**
     * @brief Returns true if something on the object tree
     * structure (add/delete) has changed.
     * @return
     */
    bool hasObjectTreeChanges() const;

    /**
     * @brief objectAddBranch
     * @param child
     * @param parent
     * @return
     */
    static GtObjectMementoDiff objectAddBranch(GtObject* child,
            GtObject* parent);

    /**
     * @brief objectRemoveBranch
     * @param child
     * @param parent
     * @return
     */
    static GtObjectMementoDiff objectRemoveBranch(GtObject* child,
            GtObject* parent);

    /**
     * @brief appendDiff
     * @param diff
     * @return
     */
    bool appendDiff(const GtObjectMementoDiff& diff);

    /**
     * @brief numberOfDiffSteps
     * @return
     */
    int numberOfDiffSteps();

    /**
     * @brief operator <<
     * @param t
     * @return
     */
    inline GtObjectMementoDiff& operator<< (const GtObjectMementoDiff& t)
    {
        appendDiff(t);
        return *this;
    }

    /**
     * @brief Returns the dom document representation of the diff
     */
    const QDomDocument& doc() const
    {
        return *this;
    }

private:
    /**
     * @brief makeDiff
     * @param left
     * @param right
     */
    bool makeDiff(const GtObjectMemento& left, const GtObjectMemento& right,
                  QDomElement& diffRoot, GtAbstractObjectFactory& factory);

    /**
     * @brief handleAttributeChange
     */
    void handleAttributeChange(const QString& name,
                               const QString& leftVal,
                               const QString& rightVal,
                               QDomElement& diffRoot);

    /**
     * @brief detectPropertyChanges
     */
    void detectPropertyChanges(const QVector<GtObjectMemento::PropertyData>& leftProperties,
                               const QVector<GtObjectMemento::PropertyData>& rightProperties,
                               QDomElement& diffRoot);
    /** Store old/new dynamic snapshots for definition and value changes. */
    void detectDynamicPropertyChanges(const GtObjectMemento& left,
                                      const GtObjectMemento& right,
                                      QDomElement& diffRoot);

    void detectPropertyContainerChanges(
        const GtObjectMemento::PropertyData& leftContainer,
        const GtObjectMemento::PropertyData& rightContainer,
        QDomElement& diffRoot);

    void detectPropertyContainerChanges(
        const QVector<GtObjectMemento::PropertyData>& leftContainers,
        const QVector<GtObjectMemento::PropertyData>& rightContainers,
        QDomElement& diffRoot);

    /**
     * @brief handlePropertyChange
     */
    void handlePropertyChange(const GtObjectMemento::PropertyData& leftProp,
                              const GtObjectMemento::PropertyData& rightProp,
                              QDomElement& diffRoot);

    /**
     * @brief Proceeds an added object to the needed diff entry
     * @param addedObj
     * @param index
     * @param diffRoot
     */
    void handleObjectAdded(const QDomElement& addedObj,
                           int index,
                           QDomElement& diffRoot);

    /**
     * @brief Proceeds a detected object delete to the needed diff entry
     * @param removedObject
     */
    void handleObjectRemoved(const QDomElement& removedObject,
                             int index,
                             QDomElement& diffRoot);

    /**
     * @brief handleIndexChanged
     * @param changedObject
     * @param oldIndex
     * @param newIndex
     * @param diffRoot
     */
    void handleIndexChanged(const QDomElement& changedObject,
                            int oldIndex,
                            int newIndex,
                            QDomElement& diffRoot);

    /**
     * @brief handleContainerElementAdded
     * @param idx The index, where the element was added
     * @param entryData
     * @param diffRoot
     */
    void handleContainerElementAdded(
        QString containerName,
        int idx,
        const GtObjectMemento::PropertyData& entryData,
        QDomElement& diffRoot);

    void handleContainerElementRemoved(
        QString containerName,
        int idx,
        const GtObjectMemento::PropertyData& entryData,
        QDomElement& diffRoot);

    void handleContainerElementChanged(const QString& containerName,
        const QString& elementName,
        const GtObjectMemento::PropertyData& before,
        const GtObjectMemento::PropertyData& after,
        QDomElement& diffRoot);

    /**
     * @brief copies all attributes from a reference QDomElement to a
     *        target QDomElement
     * @param root
     * @param target
     */
    static void copyAttributes(const QDomElement& root, QDomElement& target);
};



#endif // GTOBJECTMEMENTODIFF_H
