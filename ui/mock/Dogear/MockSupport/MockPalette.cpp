// SPDX-License-Identifier: GPL-3.0-or-later
#include "MockPalette.h"

#include <QColor>
#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaEnum>

namespace dogear::mock {

MockPalette::MockPalette(QObject *parent)
    : QObject(parent)
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->installEventFilter(this);
}

MockPalette::~MockPalette()
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->removeEventFilter(this);
}

QVariantMap MockPalette::roles() const
{
    // Same roles and source as the real App.desktopPalette.
    QVariantMap result;
    const QPalette palette = QGuiApplication::palette();
    const QMetaEnum roleEnum = QMetaEnum::fromType<QPalette::ColorRole>();
    for (const char *name :
         {"Window", "WindowText", "Base", "AlternateBase", "Text", "PlaceholderText", "Button",
          "ButtonText", "Highlight", "HighlightedText", "Light", "Midlight", "Mid", "Dark"}) {
        QString key = QString::fromLatin1(name);
        key[0] = key[0].toLower();
        const auto role = static_cast<QPalette::ColorRole>(roleEnum.keyToValue(name));
        result.insert(key, palette.color(QPalette::Active, role));
    }
    return result;
}

bool MockPalette::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == QCoreApplication::instance()
        && event->type() == QEvent::ApplicationPaletteChange)
        Q_EMIT rolesChanged();
    return QObject::eventFilter(watched, event);
}

QString MockPalette::apply(const QVariantMap &roles)
{
    if (!m_original)
        m_original = QGuiApplication::palette();
    QString error;
    const auto palette = withRoles(*m_original, roles, error);
    if (!palette)
        return error;
    QGuiApplication::setPalette(*palette);
    return {};
}

void MockPalette::restore()
{
    if (m_original)
        QGuiApplication::setPalette(*m_original);
}

std::optional<QPalette> MockPalette::withRoles(QPalette base, const QVariantMap &roles,
                                               QString &error)
{
    const QMetaEnum roleEnum = QMetaEnum::fromType<QPalette::ColorRole>();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
        QString key = it.key();
        if (!key.isEmpty())
            key[0] = key[0].toUpper();
        bool known = false;
        const int role = roleEnum.keyToValue(key.toLatin1().constData(), &known);
        if (!known || role >= QPalette::NColorRoles || role == QPalette::NoRole) {
            error = QStringLiteral("unknown palette role: %1").arg(it.key());
            return std::nullopt;
        }
        const QColor color = QColor::fromString(it.value().toString());
        if (!color.isValid()) {
            error =
                QStringLiteral("invalid colour for %1: %2").arg(it.key(), it.value().toString());
            return std::nullopt;
        }
        base.setColor(static_cast<QPalette::ColorRole>(role), color);
    }
    return base;
}

std::optional<QVariantMap> MockPalette::readRolesFile(const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("cannot read %1: %2").arg(path, file.errorString());
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!document.isObject()) {
        error = QStringLiteral("%1 is not a JSON object of role -> colour (%2)")
                    .arg(path, parseError.errorString());
        return std::nullopt;
    }
    return document.object().toVariantMap();
}

} // namespace dogear::mock
