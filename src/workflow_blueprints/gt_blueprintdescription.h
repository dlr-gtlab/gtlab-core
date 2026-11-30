/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 */

#ifndef GT_BLUEPRINTDESCRIPTION_H
#define GT_BLUEPRINTDESCRIPTION_H

#include <QTextBrowser>
#include <QTextDocument>

namespace gt::blueprints
{

inline void
setDescriptionMarkdown(QTextDocument& document, const QString& text)
{
    const QTextDocument::MarkdownFeatures dialect =
        QTextDocument::MarkdownDialectGitHub;
    document.setMarkdown(text, dialect | QTextDocument::MarkdownNoHTML);
}

class DescriptionBrowser : public QTextBrowser
{
public:
    explicit DescriptionBrowser(QWidget* parent = nullptr) : QTextBrowser(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setViewportMargins(0, 0, 8, 0);
    }

protected:
    QVariant loadResource(int, const QUrl&) override
    {
        // Descriptions in imported blueprints can reference arbitrary files.
        return {};
    }
};

}

#endif
