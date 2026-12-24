// SPDX-License-Identifier: MIT
#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QVariantMap>

namespace akroa::platform {

/// What the listener asked of the whole system, for "Match the device":
/// high contrast, less motion and larger text.
///
/// Contrast and motion come from Qt where Qt knows (contrast from 6.10,
/// motion from 6.12: Android, Windows, GNOME). On Linux the desktop portal
/// adds what Qt leaves out, KDE Plasma's settings among them. The text size
/// is read here: Android's font size, Windows' text size, GNOME's text
/// scaling and Plasma's general font.
///
/// changed() follows a change in the system's settings, at the latest when
/// the listener comes back to Akroa. Thread-confined to the GUI thread.
class SystemPreferences : public QObject
{
    Q_OBJECT

public:
    struct Values {
        bool highContrast = false;
        bool reducedMotion = false;
        double textScale = 1.0; ///< 1.0: the system's normal text size.

        friend bool operator==(const Values &, const Values &) = default;
    };

    explicit SystemPreferences(QObject *parent = nullptr);
    ~SystemPreferences() override;

    [[nodiscard]] const Values &values() const { return m_values; }

    /// The portal's `ReadAll` answer, namespace → key → value, as preferences.
    /// Pure; anything missing or of an unexpected type counts as "no wish".
    [[nodiscard]] static Values fromPortal(const QMap<QString, QVariantMap> &settings);

Q_SIGNALS:
    void changed();

protected:
    /// Publishes @p values; emits changed() when they differ. For tests, which
    /// derive from this class.
    void publish(const Values &values);

private Q_SLOTS:
    void refresh();
    void askPortal();

private:
    Values m_values;
    Values m_portal;
};

} // namespace akroa::platform
