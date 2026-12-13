// SPDX-License-Identifier: GPL-3.0-or-later
// People, series, tags, library roots and app state.
#include "TestSupport.h"

#include <dogear/storage/AppStateRepository.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/LibraryRootRepository.h>
#include <dogear/storage/PersonRepository.h>
#include <dogear/storage/SeriesRepository.h>
#include <dogear/storage/TagRepository.h>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

Person named(const QString &name)
{
    Person person;
    person.name = name;
    return person;
}

} // namespace

class TestCatalogue : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;

private Q_SLOTS:
    void init() { m_database = temporaryDatabase(); }
    void cleanup() { m_database.reset(); }

    void peopleAreTheSameWhateverTheCaseAccentsOrSpacing()
    {
        PersonRepository people(*m_database);
        const auto created = people.upsertByName(named(u"Émile Zola"_s));
        VERIFY_OK(created);
        const Person first = created.value();
        const Person second = people.upsertByName(named(u"  emile   ZOLA "_s)).value();
        QCOMPARE(second.id, first.id);
        QCOMPARE(second.name, u"Émile Zola"_s);
        QCOMPARE(people.findByName(u"EMILE zola"_s).value()->id, first.id);
        QVERIFY(!people.findByName(u"Victor Hugo"_s).value().has_value());
        QCOMPARE(people.upsertByName({}).error().code, ErrorCode::InvalidArgument);
    }

    void repeatedScansFillInPeopleWithoutErasingAnything()
    {
        PersonRepository people(*m_database);
        Person scanned;
        scanned.name = u"Jane Austen"_s;
        scanned.biography = u"English novelist."_s;
        scanned.externalIds = {{u"wikidata"_s, u"Q36322"_s}};
        scanned.links = {
            {LinkKind::Wikipedia, QUrl(u"https://en.wikipedia.org/wiki/Jane_Austen"_s), {}}};
        VERIFY_OK(people.upsertByName(scanned));

        Person later;
        later.name = u"jane austen"_s;
        later.sortName = u"Austen, Jane"_s;
        later.birthYear = 1775;
        later.deathYear = 1817;
        later.externalIds = {{u"librivox"_s, u"68"_s}};
        later.links = {scanned.links.first(),
                       {LinkKind::LibriVox, QUrl(u"https://librivox.org/author/68"_s), {}}};
        const Person merged = people.upsertByName(later).value();

        QCOMPARE(merged.name, u"Jane Austen"_s);
        QCOMPARE(merged.sortName, u"Austen, Jane"_s);
        QCOMPARE(merged.biography, scanned.biography);
        QCOMPARE(merged.birthYear, 1775);
        QCOMPARE(merged.externalIds.size(), 2);
        QCOMPARE(merged.links.size(), 2);
        QCOMPARE(people.findByExternalId(u"wikidata"_s, u"Q36322"_s).value()->id, merged.id);
        QCOMPARE(people.find(merged.id).value(), merged);
    }

    void explicitEditReplacesEverythingButCannotTakeAnotherPersonsName()
    {
        PersonRepository people(*m_database);
        Person person = people.upsertByName(named(u"J. Austen"_s)).value();
        VERIFY_OK(people.upsertByName(named(u"Charlotte Brontë"_s)));
        person.name = u"Jane Austen"_s;
        person.portrait = {CoverSource::User, u"austen.jpg"_s};
        person.links = {{LinkKind::Website, QUrl(u"https://example.org/austen"_s), u"Site"_s}};
        const auto updated = people.update(person);
        VERIFY_OK(updated);
        QCOMPARE(updated.value(), person);

        person.name = u"charlotte bronte"_s;
        QCOMPARE(people.update(person).error().code, ErrorCode::Conflict);
        person.id = PersonId(999);
        QCOMPARE(people.update(person).error().code, ErrorCode::NotFound);
        QCOMPARE(people.find(PersonId(999)).error().code, ErrorCode::NotFound);
    }

    void facetListsCountBooksPerPersonSeriesAndTag()
    {
        BookRepository books(*m_database);
        for (const QString &title : {u"Emma"_s, u"Persuasion"_s}) {
            BookRecord record = makeRecord(title, {}, u"Jane Austen"_s);
            record.book.contributors.append(
                {PersonId(), u"Karen Savage"_s, ContributorRole::Narrator});
            record.book.series = {{SeriesId(), u"Austen Novels"_s, u"1"_s}};
            record.book.tags = {{TagId(), TagKind::Genre, u"Romance"_s}};
            VERIFY_OK(books.save(record));
        }
        BookRecord tale = makeRecord(u"A Tale of Two Cities"_s, {}, u"Charles Dickens"_s);
        tale.book.contributors.append({PersonId(), u"Karen Savage"_s, ContributorRole::Narrator});
        tale.book.tags = {{TagId(), TagKind::Genre, u"Historical"_s},
                          {TagId(), TagKind::Era, u"19th century"_s}};
        VERIFY_OK(books.save(tale));
        VERIFY_OK(PersonRepository(*m_database).upsertByName(named(u"Nobody Yet"_s)));

        QList<std::pair<QString, int>> people;
        const auto personFacets = PersonRepository(*m_database).listWithBookCounts();
        VERIFY_OK(personFacets);
        for (const PersonFacet &facet : personFacets.value())
            people.append({facet.person.name, facet.bookCount});
        QCOMPARE(people,
                 (QList<std::pair<QString, int>>{
                     {u"Charles Dickens"_s, 1}, {u"Jane Austen"_s, 2}, {u"Karen Savage"_s, 3}}));
        const auto narrators =
            PersonRepository(*m_database).listWithBookCounts(ContributorRole::Narrator).value();
        QCOMPARE(narrators.size(), 1);
        QCOMPARE(narrators.first().person.name, u"Karen Savage"_s);

        const auto series = SeriesRepository(*m_database).listWithBookCounts().value();
        QCOMPARE(series.size(), 1);
        QCOMPARE(series.first().series.name, u"Austen Novels"_s);
        QCOMPARE(series.first().bookCount, 2);

        QList<std::pair<QString, int>> tags;
        const auto tagFacets = TagRepository(*m_database).listWithBookCounts();
        VERIFY_OK(tagFacets);
        for (const TagFacet &facet : tagFacets.value())
            tags.append({facet.tag.name, facet.bookCount});
        QCOMPARE(tags,
                 (QList<std::pair<QString, int>>{
                     {u"Historical"_s, 1}, {u"Romance"_s, 2}, {u"19th century"_s, 1}}));
        QCOMPARE(TagRepository(*m_database).listWithBookCounts(TagKind::Era).value().size(), 1);
    }

    void seriesAreUpsertedByNameWithIdsAndLinks()
    {
        SeriesRepository repository(*m_database);
        Series series;
        series.name = u"The Lord of the Rings"_s;
        series.externalIds = {{u"wikidata"_s, u"Q15228"_s}};
        const Series first = repository.upsertByName(series).value();
        Series again;
        again.name = u"the lord of the rings"_s;
        again.description = u"Epic"_s;
        again.links = {{LinkKind::Wikipedia, QUrl(u"https://en.wikipedia.org/wiki/LOTR"_s), {}}};
        const Series merged = repository.upsertByName(again).value();
        QCOMPARE(merged.id, first.id);
        QCOMPARE(merged.description, u"Epic"_s);
        QCOMPARE(merged.externalIds, series.externalIds);
        QCOMPARE(merged.links, again.links);
        QCOMPARE(repository.findByExternalId(u"wikidata"_s, u"Q15228"_s).value()->id, first.id);
        QCOMPARE(repository.findByName(u"THE LORD OF THE RINGS"_s).value(), std::optional(merged));

        Series renamed = merged;
        renamed.name = u"LOTR"_s;
        renamed.links.clear();
        QCOMPARE(repository.update(renamed).value(), renamed);
        QCOMPARE(repository.find(first.id).value(), renamed);
    }

    void tagsAreUniquePerKindAndName()
    {
        TagRepository tags(*m_database);
        const Tag genre = tags.upsert(TagKind::Genre, u"Science Fiction"_s).value();
        QCOMPARE(tags.upsert(TagKind::Genre, u"science  fiction"_s).value(), genre);
        const Tag topic = tags.upsert(TagKind::Topic, u"Science Fiction"_s).value();
        QVERIFY(topic.id != genre.id);
        QCOMPARE(tags.find(topic.id).value(), topic);
        QCOMPARE(tags.upsert(TagKind::Custom, u" "_s).error().code, ErrorCode::InvalidArgument);
        QCOMPARE(tags.find(TagId(999)).error().code, ErrorCode::NotFound);
    }

    void libraryRootsCanBeAddedEditedListedAndRemoved()
    {
        LibraryRootRepository roots(*m_database);
        LibraryRoot books{LibraryRootId(),
                          QUrl::fromLocalFile(u"/home/me/Audiobooks"_s),
                          u"Audiobooks"_s,
                          false,
                          true,
                          QDateTime()};
        books = roots.add(books).value();
        QVERIFY(books.id.isValid());
        LibraryRoot downloads{LibraryRootId(),
                              QUrl(u"content://com.android.externalstorage.documents/tree/x"_s),
                              u"Downloads"_s,
                              true,
                              true,
                              utc(2026, 1, 1)};
        downloads = roots.add(downloads).value();
        QCOMPARE(roots.add(books).error().code, ErrorCode::Conflict);
        QCOMPARE(roots.list().value(), (QList<LibraryRoot>{books, downloads}));
        QCOMPARE(roots.findByUrl(downloads.url).value(), std::optional(downloads));

        books.displayName = u"My books"_s;
        books.enabled = false;
        VERIFY_OK(roots.update(books));
        VERIFY_OK(roots.setLastScanAt(books.id, utc(2026, 5, 5, 5, 5, 5)));
        books.lastScanAt = utc(2026, 5, 5, 5, 5, 5);
        QCOMPARE(roots.find(books.id).value(), books);
        QCOMPARE(roots.status(books.id).value().reachable, true);

        VERIFY_OK(roots.remove(books.id));
        QCOMPARE(roots.find(books.id).error().code, ErrorCode::NotFound);
        QCOMPARE(roots.remove(books.id).error().code, ErrorCode::NotFound);
        QCOMPARE(roots.setReachable(books.id, true, utc(2026, 1, 1)).error().code,
                 ErrorCode::NotFound);
    }

    void appStateKeepsValuesWithTheirTypes()
    {
        AppStateRepository state(*m_database);
        const QList<std::pair<QString, QVariant>> values = {
            {u"flag"_s, QVariant(true)},
            {appstate::LastPlayedBook, QVariant(qint64(42))},
            {u"ratio"_s, QVariant(0.25)},
            {u"name"_s, QVariant(u"Ünïcödé"_s)},
            {u"blob"_s, QVariant(QByteArray("\x00\x01\x02", 3))},
            {u"when"_s, QVariant(utc(2026, 7, 1, 12, 0, 0))},
            {u"where"_s, QVariant(QUrl(u"content://x/y%2Fz"_s))},
        };
        for (const auto &[key, value] : values)
            VERIFY_OK(state.set(key, value));
        for (const auto &[key, value] : values) {
            const auto stored = state.value(key);
            VERIFY_OK(stored);
            QVERIFY(stored.value().has_value());
            QCOMPARE(stored.value()->metaType(), value.metaType());
            QCOMPARE(*stored.value(), value);
        }
        QVERIFY(!state.value(u"never set"_s).value().has_value());

        VERIFY_OK(state.set(u"flag"_s, QVariant(false)));
        QCOMPARE(state.value(u"flag"_s).value()->toBool(), false);
        VERIFY_OK(state.set(u"int"_s, QVariant(5)));
        QCOMPARE(*state.value(u"int"_s).value(), QVariant(qint64(5)));
        VERIFY_OK(state.remove(u"flag"_s));
        VERIFY_OK(state.remove(u"flag"_s));
        QVERIFY(!state.value(u"flag"_s).value().has_value());
        QCOMPARE(state.set(u"list"_s, QVariant(QStringList{u"a"_s})).error().code,
                 ErrorCode::InvalidArgument);
        QCOMPARE(state.set(QString(), QVariant(1)).error().code, ErrorCode::InvalidArgument);
    }
};

QTEST_GUILESS_MAIN(TestCatalogue)
#include "tst_catalogue.moc"
