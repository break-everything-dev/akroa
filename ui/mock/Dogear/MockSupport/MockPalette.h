// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPalette>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace dogear::mock {

// Sets Qt's application palette from a map of colour roles, the way a
// desktop colour scheme reaches Qt (KDE colour schemes, Windows colours).
// For the tests and uishot only: it lets the "System colours" theme be
// exercised with known schemes.
//
// Roles are QPalette role names in camelCase ("window", "windowText",
// "highlight", "placeholderText", …) mapped to colour names ("#rrggbb").
// Each colour is set in every colour group.
class MockPalette : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit MockPalette(QObject *parent = nullptr);

    /// Applies `roles` on top of the palette that was in effect before the
    /// first call, so calls do not accumulate. Returns an error message, or
    /// an empty string on success.
    Q_INVOKABLE QString apply(const QVariantMap &roles);
    /// Puts back the palette that was in effect before the first apply().
    Q_INVOKABLE void restore();

    /// `base` with `roles` applied, or nothing with `error` naming the first
    /// unknown role or invalid colour.
    [[nodiscard]] static std::optional<QPalette> withRoles(QPalette base, const QVariantMap &roles,
                                                           QString &error);
    /// The role → colour object in the JSON file at `path`, or nothing with
    /// `error` set.
    [[nodiscard]] static std::optional<QVariantMap> readRolesFile(const QString &path,
                                                                  QString &error);

private:
    std::optional<QPalette> m_original;
};

} // namespace dogear::mock
