// SPDX-License-Identifier: MIT
#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>

namespace akroa::app {

/// The components in this build and their licence texts, compiled into the
/// app from packaging/licences (ADR-033).
class Licences
{
public:
    /// Components of the builds for @p platform ("android", "linux",
    /// "windows"): maps with name, licence, url, about and texts (a list of
    /// title and file; the file is a name for text()).
    [[nodiscard]] static QVariantList components(const QString &platform);
    /// A licence text as paragraphs, or nothing for an unknown name. Lines
    /// that were only broken to fit 80 columns are joined, so that a narrow
    /// screen can break them where it needs to.
    [[nodiscard]] static QStringList text(const QString &fileName);
    /// The rule text() follows, for one paragraph.
    [[nodiscard]] static QString joinLines(const QString &paragraph);
};

} // namespace akroa::app
