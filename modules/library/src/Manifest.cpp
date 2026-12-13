// SPDX-License-Identifier: GPL-3.0-or-later
#include "Manifest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <utility>

using namespace Qt::StringLiterals;

namespace dogear::library::detail {

namespace {

QString personName(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    const QJsonObject o = value.toObject();
    for (const QString &key : {u"name"_s, u"displayName"_s}) {
        if (const QString name = o.value(key).toString().trimmed(); !name.isEmpty())
            return name;
    }
    const QString full =
        o.value(u"firstName"_s).toString() + QLatin1Char(' ') + o.value(u"lastName"_s).toString();
    return full.trimmed();
}

QStringList people(const QJsonObject &book, const QStringList &keys)
{
    QStringList names;
    for (const QString &key : keys) {
        const QJsonValue value = book.value(key);
        const QJsonArray list = value.isArray() ? value.toArray() : QJsonArray{value};
        for (const QJsonValue &entry : list) {
            if (const QString name = personName(entry); !name.isEmpty())
                names.append(name);
        }
    }
    return names;
}

std::optional<QJsonObject> bookObject(const QJsonObject &root)
{
    if (root.value(u"title"_s).isString())
        return root;
    for (const QString &key : {u"book"_s, u"catalogBook"_s, u"catalogue"_s, u"catalog"_s,
                               u"snapshot"_s, u"metadata"_s}) {
        const QJsonObject inner = root.value(key).toObject();
        if (inner.value(u"title"_s).isString())
            return inner;
    }
    return std::nullopt;
}

} // namespace

std::optional<metadata::Evidence> parseDownloadManifest(const QByteArray &bytes,
                                                        const QString &locator)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::nullopt;
    const auto found = bookObject(document.object());
    if (!found)
        return std::nullopt;
    const QJsonObject &book = *found;
    const QJsonObject root = document.object();

    metadata::Evidence ev = metadata::makeEvidence(metadata::EvidenceKind::LibriVox, locator);
    ev.source = MetadataSource::Catalog;
    ev.title = book.value(u"title"_s).toString().trimmed();
    ev.subtitle = book.value(u"subtitle"_s).toString().trimmed();
    ev.description = book.value(u"description"_s).toString().trimmed();
    ev.language = book.value(u"language"_s).toString().trimmed();
    ev.publisher = book.value(u"publisher"_s).toString().trimmed();
    ev.year = book.value(u"year"_s).toInt(book.value(u"copyrightYear"_s).toString().toInt());
    ev.authors = people(book, {u"authors"_s, u"author"_s});
    ev.narrators = people(book, {u"narrators"_s, u"readers"_s});
    if (ev.narrators.isEmpty()) {
        // Catalogue snapshots name readers per section; the book's readers
        // are all of them, in first-appearance order.
        for (const QJsonValue &section : book.value(u"sections"_s).toArray()) {
            for (const QString &name : people(section.toObject(), {u"readers"_s})) {
                if (!ev.narrators.contains(name))
                    ev.narrators.append(name);
            }
        }
    }
    ev.translators = people(book, {u"translators"_s});
    for (const QJsonValue &genre : book.value(u"genres"_s).toArray()) {
        if (genre.isString() && !genre.toString().trimmed().isEmpty())
            ev.genres.append(genre.toString().trimmed());
    }
    const QJsonValue series = book.value(u"series"_s);
    SeriesMembership membership;
    membership.name =
        series.isString() ? series.toString() : series.toObject().value(u"name"_s).toString();
    membership.sequence = series.toObject().value(u"sequence"_s).toVariant().toString();
    if (!membership.name.trimmed().isEmpty())
        ev.series.append(membership);

    const QJsonObject ids = book.value(u"externalIds"_s).toObject();
    for (auto it = ids.begin(); it != ids.end(); ++it) {
        if (const QString value = it.value().toVariant().toString(); !value.isEmpty())
            ev.externalIds.insert(it.key(), value);
    }
    if (const QString ia = book.value(u"archiveIdentifier"_s).toString(); !ia.isEmpty())
        ev.externalIds.insert(QString(externalid::InternetArchive), ia);
    for (const auto &[object, idKey] : {std::pair{book, u"id"_s}, std::pair{root, u"bookId"_s}}) {
        if (object.value(u"provider"_s).toString().compare(u"librivox"_s, Qt::CaseInsensitive) != 0)
            continue;
        if (const QString id = object.value(idKey).toVariant().toString(); !id.isEmpty())
            ev.externalIds.insert(QString(externalid::LibriVox), id);
    }
    if (ev.title.isEmpty() && ev.authors.isEmpty() && ev.externalIds.isEmpty())
        return std::nullopt;
    return ev;
}

} // namespace dogear::library::detail
