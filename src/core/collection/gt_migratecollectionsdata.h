/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_MIGRATECOLLECTIONSDATA_H
#define GT_MIGRATECOLLECTIONSDATA_H

#include "gt_core_exports.h"

#include <QString>

namespace gt
{
namespace detail
{
namespace collectionmigration
{

/**
 * @brief Copy legacy collections to the destination without overwriting files.
 * @param sourcePath Path to the legacy Collections directory.
 * @param destinationPath Path to a missing or empty Collections directory.
 * @return True if every entry was copied. On failure, successful copies remain.
 */
GT_CORE_EXPORT bool migrateCollections(const QString& sourcePath,
                                       const QString& destinationPath);

} // namespace collectionmigration
} // namespace detail
} // namespace gt

#endif // GT_MIGRATECOLLECTIONSDATA_H
