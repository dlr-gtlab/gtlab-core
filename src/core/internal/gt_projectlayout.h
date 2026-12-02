/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_PROJECTLAYOUT_H
#define GT_PROJECTLAYOUT_H

namespace gt::project::detail
{

inline constexpr char backupDirectory[] = "backup";
inline constexpr char tasksDirectory[] = "tasks";
inline constexpr char taskSuffix[] = ".gttask";

} // namespace gt::project::detail

#endif // GT_PROJECTLAYOUT_H
