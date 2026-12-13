// SPDX-License-Identifier: GPL-3.0-or-later
// OB-16: stronger sources win, user edits always win and stay.
#include "TestSupport.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/ProvenanceRepository.h>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

FieldProvenance title(MetadataSource source, double confidence = 0.5, bool locked = false)
{
    return {u"title"_s, source, confidence, locked};
}

} // namespace

class TestProvenance : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;
    BookId m_book;

private Q_SLOTS:
    void init()
    {
        m_database = temporaryDatabase();
        m_book = insertBareBook(*m_database);
    }

    void cleanup() { m_database.reset(); }

    void stoppedByStrongerSourcesButNotByEqualOnes()
    {
        ProvenanceRepository repository(*m_database);
        QVERIFY(!repository.get(m_book, u"title"_s).value().has_value());
        VERIFY_OK(repository.set(m_book, title(MetadataSource::Path, 0.3)));
        VERIFY_OK(repository.set(m_book, title(MetadataSource::EmbeddedTags, 0.7)));
        VERIFY_OK(repository.set(m_book, title(MetadataSource::EmbeddedTags, 0.8)));

        QCOMPARE(repository.canSet(m_book, title(MetadataSource::Inferred)).value(), false);
        const Result<void> weaker = repository.set(m_book, title(MetadataSource::Path, 0.99));
        QVERIFY(!weaker);
        QCOMPARE(weaker.error().code, ErrorCode::Conflict);
        QCOMPARE(repository.get(m_book, u"title"_s).value(),
                 std::optional(title(MetadataSource::EmbeddedTags, 0.8)));

        VERIFY_OK(repository.set(m_book, title(MetadataSource::Sidecar, 0.9)));
        QCOMPARE(repository.get(m_book, u"title"_s).value()->source, MetadataSource::Sidecar);
    }

    void userEditsLockTheFieldAgainstEverythingButTheUser()
    {
        ProvenanceRepository repository(*m_database);
        VERIFY_OK(repository.set(m_book, title(MetadataSource::User, 1.0, true)));
        for (const MetadataSource source :
             {MetadataSource::Sidecar, MetadataSource::Catalog, MetadataSource::EmbeddedTags,
              MetadataSource::Inferred}) {
            QCOMPARE(repository.canSet(m_book, title(source, 1.0)).value(), false);
            QCOMPARE(repository.set(m_book, title(source, 1.0)).error().code, ErrorCode::Conflict);
        }
        // The user may change their mind; force overrides for repair tools.
        VERIFY_OK(repository.set(m_book, title(MetadataSource::User, 1.0, true)));
        VERIFY_OK(repository.set(m_book, title(MetadataSource::Path, 0.1), true));
        QCOMPARE(repository.get(m_book, u"title"_s).value()->source, MetadataSource::Path);
    }

    void releasingAFieldLetsTheNextSourceIn()
    {
        ProvenanceRepository repository(*m_database);
        VERIFY_OK(repository.set(m_book, title(MetadataSource::User, 1.0, true)));
        VERIFY_OK(repository.release(m_book, u"title"_s));
        VERIFY_OK(repository.set(m_book, title(MetadataSource::Inferred, 0.1)));
        QCOMPARE(repository.list(m_book).value(),
                 QList<FieldProvenance>{title(MetadataSource::Inferred, 0.1)});
    }

    void savingTheWholeBookNeverOverridesALock()
    {
        BookRepository books(*m_database);
        BookRecord record = makeRecord(u"Original"_s);
        record.provenance = {title(MetadataSource::User, 1.0, true),
                             {u"year"_s, MetadataSource::Path, 0.2, false}};
        record = books.save(record).value();

        record.provenance = {title(MetadataSource::EmbeddedTags, 0.9),
                             {u"year"_s, MetadataSource::Catalog, 0.9, false}};
        const BookRecord rescanned = books.save(record).value();
        QCOMPARE(rescanned.provenance,
                 (QList<FieldProvenance>{title(MetadataSource::User, 1.0, true),
                                         {u"year"_s, MetadataSource::Catalog, 0.9, false}}));
    }

    void rejectsBadInputAndUnknownBooks()
    {
        ProvenanceRepository repository(*m_database);
        QCOMPARE(repository.set(m_book, {QString(), MetadataSource::User, 1.0, false}).error().code,
                 ErrorCode::InvalidArgument);
        QCOMPARE(repository.set(m_book, title(MetadataSource::User, 1.5)).error().code,
                 ErrorCode::InvalidArgument);
        QCOMPARE(repository.set(BookId(999), title(MetadataSource::User)).error().code,
                 ErrorCode::NotFound);
    }
};

QTEST_GUILESS_MAIN(TestProvenance)
#include "tst_provenance.moc"
