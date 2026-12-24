// SPDX-License-Identifier: MIT
#include "SettingsStore.h"

#include "Logging.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>

#include <cmath>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr QLatin1StringView SchemaResource{":/akroa/app/settings-schema.json"};
constexpr QLatin1StringView ValuesGroup{"settings/"};
constexpr QLatin1StringView StateGroup{"state/"};
/// Numbers closer than this to an integer count as that integer.
constexpr double IntegerTolerance = 1e-9;

Error invalid(const QString &key, const QString &why)
{
    return makeError(ErrorCode::InvalidArgument, u"%1: %2"_s.arg(key, why));
}

std::optional<bool> toBool(const QVariant &v)
{
    if (v.typeId() == QMetaType::Bool)
        return v.toBool();
    const QString text = v.toString().trimmed().toLower();
    if (text == "true"_L1 || text == "1"_L1 || text == "on"_L1)
        return true;
    if (text == "false"_L1 || text == "0"_L1 || text == "off"_L1)
        return false;
    return std::nullopt;
}

std::optional<double> toNumber(const QVariant &v)
{
    if (v.typeId() == QMetaType::Bool)
        return std::nullopt;
    bool ok = false;
    const double n =
        v.typeId() == QMetaType::QString ? v.toString().trimmed().toDouble(&ok) : v.toDouble(&ok);
    if (!ok || !std::isfinite(n))
        return std::nullopt;
    return n;
}

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
QJsonArray withoutSetting(const QJsonArray &categories, const QString &key)
{
    QJsonArray result;
    for (const QJsonValue &entry : categories) {
        QJsonObject category = entry.toObject();
        QJsonArray groups;
        for (const QJsonValue &groupEntry : category.value(u"groups"_s).toArray()) {
            QJsonObject group = groupEntry.toObject();
            QJsonArray settings;
            for (const QJsonValue &setting : group.value(u"settings"_s).toArray()) {
                if (setting.toObject().value(u"key"_s).toString() != key)
                    settings.append(setting);
            }
            group.insert(u"settings"_s, settings);
            groups.append(group);
        }
        category.insert(u"groups"_s, groups);
        if (category.contains(u"children"_s))
            category.insert(u"children"_s,
                            withoutSetting(category.value(u"children"_s).toArray(), key));
        result.append(category);
    }
    return result;
}

QByteArray withoutSetting(const QByteArray &schema, const QString &key)
{
    QJsonObject root = QJsonDocument::fromJson(schema).object();
    root.insert(u"categories"_s, withoutSetting(root.value(u"categories"_s).toArray(), key));
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
#endif

Result<void> checkRange(const QString &key, const QVariantMap &meta, double n)
{
    if (meta.contains(u"min"_s) && n < meta.value(u"min"_s).toDouble())
        return invalid(key, u"below the minimum"_s);
    if (meta.contains(u"max"_s) && n > meta.value(u"max"_s).toDouble())
        return invalid(key, u"above the maximum"_s);
    return ok();
}

} // namespace

SettingsStore::SettingsStore(std::unique_ptr<QSettings> storage, QObject *parent)
    : QObject(parent)
    , m_storage(std::move(storage))
{
}

SettingsStore::~SettingsStore()
{
    m_storage->sync();
}

QByteArray SettingsStore::bundledSchema()
{
    QFile file(SchemaResource);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray schema = file.readAll();
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    // This Qt cannot make a screen reader speak: do not offer it.
    schema = withoutSetting(schema, u"accessibility/announceChapters"_s);
#endif
    return schema;
}

Result<std::unique_ptr<SettingsStore>> SettingsStore::create(const QByteArray &schemaJson,
                                                             std::unique_ptr<QSettings> storage,
                                                             QObject *parent)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(schemaJson, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return makeError(ErrorCode::Parse, u"settings schema: %1"_s.arg(error.errorString()));
    const QVariantMap root = document.object().toVariantMap();
    if (root.value(u"categories"_s).toList().isEmpty())
        return makeError(ErrorCode::Parse, u"settings schema has no categories"_s);

    std::unique_ptr<SettingsStore> store(new SettingsStore(std::move(storage), parent));
    store->m_schema = root;
    for (const QVariant &category : root.value(u"categories"_s).toList())
        store->indexCategory(category.toMap());
    return store;
}

void SettingsStore::indexCategory(const QVariantMap &category)
{
    for (const QVariant &group : category.value(u"groups"_s).toList()) {
        for (const QVariant &entry : group.toMap().value(u"settings"_s).toList()) {
            const QVariantMap meta = entry.toMap();
            const QString key = meta.value(u"key"_s).toString();
            if (key.isEmpty() || m_index.contains(key))
                continue;
            m_index.insert(key, meta);
            m_order.append(key);
        }
    }
    for (const QVariant &child : category.value(u"children"_s).toList())
        indexCategory(child.toMap());
}

QStringList SettingsStore::keys() const
{
    QStringList result;
    for (const QString &key : m_order) {
        if (m_index.value(key).value(u"type"_s).toString() != "action"_L1)
            result.append(key);
    }
    return result;
}

bool SettingsStore::contains(const QString &key) const
{
    return m_index.contains(key);
}

QVariantMap SettingsStore::meta(const QString &key) const
{
    return m_index.value(key);
}

QString SettingsStore::storageKey(const QString &key) const
{
    return ValuesGroup + key;
}

Result<QVariant> SettingsStore::validate(const QString &key, const QVariant &value) const
{
    const auto it = m_index.constFind(key);
    if (it == m_index.constEnd())
        return makeError(ErrorCode::NotFound, u"unknown setting %1"_s.arg(key));
    const QVariantMap &meta = *it;
    const QString type = meta.value(u"type"_s).toString();

    if (type == "bool"_L1) {
        if (const auto b = toBool(value))
            return QVariant(*b);
        return invalid(key, u"not a boolean"_s);
    }
    if (type == "int"_L1 || type == "duration"_L1 || type == "real"_L1) {
        const auto n = toNumber(value);
        if (!n)
            return invalid(key, u"not a number"_s);
        if (type != "real"_L1 && std::abs(*n - std::round(*n)) > IntegerTolerance)
            return invalid(key, u"not a whole number"_s);
        if (auto range = checkRange(key, meta, *n); !range)
            return range.error();
        if (type == "real"_L1)
            return QVariant(*n);
        return QVariant(static_cast<int>(std::lround(*n)));
    }
    if (type == "choice"_L1) {
        const QString wanted = value.toString();
        for (const QVariant &choice : meta.value(u"choices"_s).toList()) {
            const QVariant allowed = choice.toMap().value(u"value"_s);
            if (allowed.toString() == wanted)
                return allowed;
            const auto a = toNumber(allowed);
            const auto w = toNumber(value);
            if (a && w && std::abs(*a - *w) <= IntegerTolerance)
                return allowed;
        }
        return invalid(key, u"not one of the choices"_s);
    }
    if (type == "string"_L1) {
        if (!value.canConvert<QString>())
            return invalid(key, u"not text"_s);
        const QString text = value.toString();
        const int maxLength = meta.value(u"maxLength"_s, -1).toInt();
        if (maxLength >= 0 && text.size() > maxLength)
            return invalid(key, u"too long"_s);
        const QString pattern = meta.value(u"pattern"_s).toString();
        if (!pattern.isEmpty()
            && !QRegularExpression(QRegularExpression::anchoredPattern(pattern))
                    .match(text)
                    .hasMatch())
            return invalid(key, u"not in the expected form"_s);
        return QVariant(text);
    }
    if (type == "color"_L1) {
        static const QRegularExpression colour(u"^#[0-9a-fA-F]{6}$"_s);
        const QString text = value.toString();
        if (!colour.match(text).hasMatch())
            return invalid(key, u"not a #rrggbb colour"_s);
        return QVariant(text.toLower());
    }
    return invalid(key, u"has no value (type %1)"_s.arg(type));
}

QVariant SettingsStore::defaultValue(const QString &key) const
{
    return m_index.value(key).value(u"default"_s);
}

QVariant SettingsStore::value(const QString &key) const
{
    if (!m_index.contains(key))
        return {};
    const QVariant stored = m_storage->value(storageKey(key));
    if (stored.isValid()) {
        if (auto checked = validate(key, stored))
            return checked.value();
        qCWarning(lcApp) << "Ignoring an invalid stored value for" << key;
    }
    return defaultValue(key);
}

bool SettingsStore::isDefault(const QString &key) const
{
    return !m_storage->contains(storageKey(key)) || value(key) == defaultValue(key);
}

QVariantMap SettingsStore::changedValues() const
{
    QVariantMap values;
    for (const QString &key : keys()) {
        if (!isDefault(key))
            values.insert(key, value(key));
    }
    return values;
}

Result<void> SettingsStore::setValue(const QString &key, const QVariant &newValue)
{
    auto checked = validate(key, newValue);
    if (!checked)
        return checked.error();
    const QVariant v = checked.value();
    if (v == value(key))
        return ok();
    if (v == defaultValue(key))
        m_storage->remove(storageKey(key));
    else
        m_storage->setValue(storageKey(key), v);
    Q_EMIT changed(key, v);
    return ok();
}

void SettingsStore::reset(const QString &key)
{
    if (!m_storage->contains(storageKey(key)))
        return;
    const QVariant before = value(key);
    m_storage->remove(storageKey(key));
    if (before != defaultValue(key))
        Q_EMIT changed(key, defaultValue(key));
}

void SettingsStore::resetAll()
{
    for (const QString &key : keys())
        reset(key);
}

QVariant SettingsStore::uiState(const QString &name, const QVariant &fallback) const
{
    return m_storage->value(StateGroup + name, fallback);
}

void SettingsStore::setUiState(const QString &name, const QVariant &value)
{
    m_storage->setValue(StateGroup + name, value);
}

void SettingsStore::sync()
{
    m_storage->sync();
}

} // namespace akroa::app
