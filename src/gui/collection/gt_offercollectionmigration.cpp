/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#include "gt_offercollectionmigration.h"

#include "gt_collectionsinstallpath.h"
#include "gt_migratecollectionsdata.h"

#include "gt_logging.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QMessageBox>
#include <QObject>
#include <QSettings>


void
gt::detail::collectionmigration::offerMigration()
{
    QSettings settings;
    const auto migrationKey =
        QStringLiteral("application/migration/collections_2_1_handled");
    if (settings.value(migrationKey, false).toBool()) return;

    QDir installationDir(QCoreApplication::applicationDirPath());
    if (!installationDir.cdUp())
    {
        gtError() << "Could not resolve the legacy Collections folder:"
                  << QDir::toNativeSeparators(installationDir.absolutePath());
        return;
    }

    const QString source =
        installationDir.absoluteFilePath(QStringLiteral("Collections"));
    const QDir legacy(source);
    if (!legacy.exists() || legacy.isEmpty(QDir::AllEntries | QDir::Hidden |
                                           QDir::System | QDir::NoDotAndDotDot))
    {
        return;
    }

    bool destinationValid = false;
    const QString destination =
        collectionsInstallPath(false, &destinationValid);
    const QString title = QObject::tr("Migrate Collections");
    if (!destinationValid)
    {
        QMessageBox::warning(
            nullptr, title,
            QObject::tr(
                "GTlab could not use the configured Collections folder. "
                "See the log for details."));
        return;
    }

    const QDir target(destination);
    if (target.exists() && !target.isEmpty(QDir::AllEntries | QDir::Hidden |
                                           QDir::System | QDir::NoDotAndDotDot))
    {
        settings.setValue(migrationKey, true);
        return;
    }

    QMessageBox prompt(QMessageBox::Question, title, QString{},
                       QMessageBox::Yes | QMessageBox::No);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(
        QObject::tr("GTlab found collections in the old installation folder. "
                    "Copy them to the configured Collections folder?\n\n%1")
            .arg(QDir::toNativeSeparators(destination)));
    prompt.setDefaultButton(QMessageBox::No);
    prompt.setEscapeButton(QMessageBox::No);

    auto* dontAskAgain = new QCheckBox(QObject::tr("Don't ask again"), &prompt);
    prompt.setCheckBox(dontAskAgain);

    if (prompt.exec() != QMessageBox::Yes)
    {
        if (dontAskAgain->isChecked())
        {
            settings.setValue(migrationKey, true);
        }
        return;
    }

    const bool copied = migrateCollections(source, destination);
    settings.setValue(migrationKey, true);
    QMessageBox result(copied ? QMessageBox::Information : QMessageBox::Warning,
                       title, QString{}, QMessageBox::Ok);
    result.setTextFormat(Qt::PlainText);
    const QString message =
        copied
            ? QObject::tr(
                  "Collection migration is complete. You can now delete "
                  "the old Collections folder.")
            : QObject::tr("GTlab could not copy all collection files. See the "
                          "log for details. You can copy the remaining files "
                          "manually from the old folder to the configured "
                          "Collections folder.");
    result.setText(message + QStringLiteral("\n\n") +
                   QObject::tr("Old location\n%1\n\nConfigured location\n%2")
                       .arg(QDir::toNativeSeparators(source),
                            QDir::toNativeSeparators(destination)));
    result.exec();
}
