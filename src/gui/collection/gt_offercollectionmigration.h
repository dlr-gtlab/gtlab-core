/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_OFFERCOLLECTIONMIGRATION_H
#define GT_OFFERCOLLECTIONMIGRATION_H

namespace gt
{
namespace detail
{
namespace collectionmigration
{

/**
 * @brief Offer to migrate eligible legacy collections at startup.
 */
void offerMigration();

} // namespace collectionmigration
} // namespace detail
} // namespace gt

#endif // GT_OFFERCOLLECTIONMIGRATION_H
