// SPDX-License-Identifier: GPL-3.0-or-later
#include "Migrations.h"

#include "Session.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

// Schema version 1.
//
// Conventions
//  * Times are UTC milliseconds since the epoch; NULL means "never / unknown".
//  * Locations are URLs stored as QUrl::toString(QUrl::FullyEncoded).
//  * Enums are stored as the stable integer codes in Codes.h, never as the
//    C++ enumerator value.
//  * `position` columns keep the order of the QList in the domain type.
//  * `*_key` columns are natural keys or sort keys computed in Text.h; SQLite's
//    own NOCASE only understands ASCII.
//  * listener_id (ADR-020) is 1 until profiles exist.
//  * A book row is deleted only by an explicit user choice; everything that
//    hangs off it (tracks, progress, bookmarks, history) cascades.
//
// Once released this file is frozen: change the schema with a new migration.
Result<void> createSchemaV1(Session &session)
{
    static const QString statements[] = {
        // -- library roots ---------------------------------------------------
        uR"(CREATE TABLE library_roots (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            url TEXT NOT NULL UNIQUE,
            display_name TEXT NOT NULL DEFAULT '',
            managed_downloads INTEGER NOT NULL DEFAULT 0,
            enabled INTEGER NOT NULL DEFAULT 1,
            last_scan_at INTEGER,
            reachable INTEGER NOT NULL DEFAULT 1,
            last_seen_at INTEGER
        ))"_s,

        // -- books -----------------------------------------------------------
        // AUTOINCREMENT: an id is never reused, so history and app state can
        // never point at a different book than the one they were written for.
        uR"(CREATE TABLE books (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            title TEXT NOT NULL DEFAULT '',
            subtitle TEXT NOT NULL DEFAULT '',
            sort_title TEXT NOT NULL DEFAULT '',
            description TEXT NOT NULL DEFAULT '',
            language TEXT NOT NULL DEFAULT '',
            publisher TEXT NOT NULL DEFAULT '',
            year INTEGER NOT NULL DEFAULT 0,
            duration_ms INTEGER NOT NULL DEFAULT 0,
            cover_source INTEGER NOT NULL DEFAULT 0,
            cover_key TEXT NOT NULL DEFAULT '',
            source_kind INTEGER NOT NULL DEFAULT 0,
            root_url TEXT NOT NULL,
            library_root_id INTEGER REFERENCES library_roots(id) ON DELETE SET NULL,
            availability INTEGER NOT NULL DEFAULT 0,
            fingerprint TEXT NOT NULL DEFAULT '',
            added_at INTEGER,
            sort_key TEXT NOT NULL DEFAULT '',
            author_sort_key TEXT NOT NULL DEFAULT '',
            search_text TEXT NOT NULL DEFAULT '',
            binned_at INTEGER
        ))"_s,
        u"CREATE INDEX books_by_title ON books(sort_key, id)"_s,
        u"CREATE INDEX books_by_author ON books(author_sort_key, sort_key, id)"_s,
        u"CREATE INDEX books_by_added ON books(added_at, id)"_s,
        u"CREATE INDEX books_by_duration ON books(duration_ms, id)"_s,
        u"CREATE INDEX books_by_fingerprint ON books(fingerprint) WHERE fingerprint <> ''"_s,
        u"CREATE INDEX books_by_root_url ON books(root_url)"_s,
        u"CREATE INDEX books_by_library_root ON books(library_root_id)"_s,
        u"CREATE INDEX books_missing ON books(id) WHERE availability <> 0"_s,
        u"CREATE INDEX books_binned ON books(binned_at) WHERE binned_at IS NOT NULL"_s,

        uR"(CREATE TABLE tracks (
            id INTEGER PRIMARY KEY,
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            relative_path TEXT NOT NULL DEFAULT '',
            url TEXT NOT NULL DEFAULT '',
            title TEXT NOT NULL DEFAULT '',
            duration_ms INTEGER NOT NULL DEFAULT 0,
            size_bytes INTEGER NOT NULL DEFAULT 0,
            fingerprint TEXT NOT NULL DEFAULT '',
            UNIQUE (book_id, position)
        ))"_s,
        u"CREATE INDEX tracks_by_fingerprint ON tracks(fingerprint, book_id) "
        u"WHERE fingerprint <> ''"_s,

        uR"(CREATE TABLE chapters (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            title TEXT NOT NULL DEFAULT '',
            start_ms INTEGER NOT NULL DEFAULT 0,
            end_ms INTEGER NOT NULL DEFAULT 0,
            source INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (book_id, position)
        ) WITHOUT ROWID)"_s,

        // -- people ----------------------------------------------------------
        uR"(CREATE TABLE people (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL,
            name_key TEXT NOT NULL UNIQUE,
            sort_name TEXT NOT NULL DEFAULT '',
            sort_key TEXT NOT NULL DEFAULT '',
            birth_year INTEGER NOT NULL DEFAULT 0,
            death_year INTEGER NOT NULL DEFAULT 0,
            biography TEXT NOT NULL DEFAULT '',
            portrait_source INTEGER NOT NULL DEFAULT 0,
            portrait_key TEXT NOT NULL DEFAULT ''
        ))"_s,
        u"CREATE INDEX people_by_sort_key ON people(sort_key, id)"_s,
        // Other spellings that resolve to a person. Written when two people
        // are merged, so the next scan does not bring the duplicate back.
        uR"(CREATE TABLE person_aliases (
            name_key TEXT PRIMARY KEY,
            person_id INTEGER NOT NULL REFERENCES people(id) ON DELETE CASCADE
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX person_aliases_by_person ON person_aliases(person_id)"_s,
        uR"(CREATE TABLE book_contributors (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            person_id INTEGER NOT NULL REFERENCES people(id) ON DELETE RESTRICT,
            role INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (book_id, position)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX book_contributors_by_person "
        u"ON book_contributors(person_id, role, book_id)"_s,

        // -- series ----------------------------------------------------------
        uR"(CREATE TABLE series (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL,
            name_key TEXT NOT NULL UNIQUE,
            description TEXT NOT NULL DEFAULT ''
        ))"_s,
        // sequence_sort is NULL when the sequence is not numeric ("Prequel").
        uR"(CREATE TABLE book_series (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            series_id INTEGER NOT NULL REFERENCES series(id) ON DELETE CASCADE,
            sequence TEXT NOT NULL DEFAULT '',
            sequence_sort REAL,
            PRIMARY KEY (book_id, position),
            UNIQUE (book_id, series_id)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX book_series_by_series ON book_series(series_id, sequence_sort, book_id)"_s,

        // -- tags ------------------------------------------------------------
        uR"(CREATE TABLE tags (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            kind INTEGER NOT NULL,
            name TEXT NOT NULL,
            name_key TEXT NOT NULL,
            UNIQUE (kind, name_key)
        ))"_s,
        uR"(CREATE TABLE book_tags (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
            PRIMARY KEY (book_id, tag_id)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX book_tags_by_tag ON book_tags(tag_id, book_id)"_s,

        // -- identifiers in other systems, outbound links ---------------------
        uR"(CREATE TABLE book_external_ids (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            scheme TEXT NOT NULL,
            value TEXT NOT NULL,
            PRIMARY KEY (book_id, scheme)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX book_external_ids_by_value ON book_external_ids(scheme, value)"_s,
        uR"(CREATE TABLE person_external_ids (
            person_id INTEGER NOT NULL REFERENCES people(id) ON DELETE CASCADE,
            scheme TEXT NOT NULL,
            value TEXT NOT NULL,
            PRIMARY KEY (person_id, scheme)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX person_external_ids_by_value ON person_external_ids(scheme, value)"_s,
        uR"(CREATE TABLE series_external_ids (
            series_id INTEGER NOT NULL REFERENCES series(id) ON DELETE CASCADE,
            scheme TEXT NOT NULL,
            value TEXT NOT NULL,
            PRIMARY KEY (series_id, scheme)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX series_external_ids_by_value ON series_external_ids(scheme, value)"_s,
        uR"(CREATE TABLE book_links (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            kind INTEGER NOT NULL,
            url TEXT NOT NULL,
            label TEXT NOT NULL DEFAULT '',
            PRIMARY KEY (book_id, position)
        ) WITHOUT ROWID)"_s,
        uR"(CREATE TABLE person_links (
            person_id INTEGER NOT NULL REFERENCES people(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            kind INTEGER NOT NULL,
            url TEXT NOT NULL,
            label TEXT NOT NULL DEFAULT '',
            PRIMARY KEY (person_id, position)
        ) WITHOUT ROWID)"_s,
        uR"(CREATE TABLE series_links (
            series_id INTEGER NOT NULL REFERENCES series(id) ON DELETE CASCADE,
            position INTEGER NOT NULL,
            kind INTEGER NOT NULL,
            url TEXT NOT NULL,
            label TEXT NOT NULL DEFAULT '',
            PRIMARY KEY (series_id, position)
        ) WITHOUT ROWID)"_s,

        // -- metadata provenance (OB-16) ---------------------------------------
        uR"(CREATE TABLE book_field_provenance (
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            field TEXT NOT NULL,
            source INTEGER NOT NULL,
            confidence REAL NOT NULL DEFAULT 0,
            locked INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (book_id, field)
        ) WITHOUT ROWID)"_s,

        // -- listening state (OB-5) --------------------------------------------
        // status_before_finish and finished_at_before_finish let "mark
        // unfinished" restore what the completion replaced. set_aside hides a
        // book from Continue listening (LR-RES-11).
        uR"(CREATE TABLE progress (
            listener_id INTEGER NOT NULL DEFAULT 1,
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position_ms INTEGER NOT NULL DEFAULT 0,
            track_index INTEGER NOT NULL DEFAULT 0,
            track_position_ms INTEGER NOT NULL DEFAULT 0,
            track_fingerprint TEXT NOT NULL DEFAULT '',
            furthest_position_ms INTEGER NOT NULL DEFAULT 0,
            speed REAL NOT NULL DEFAULT 0,
            status INTEGER NOT NULL DEFAULT 0,
            times_finished INTEGER NOT NULL DEFAULT 0,
            started_at INTEGER,
            last_played_at INTEGER,
            finished_at INTEGER,
            status_before_finish INTEGER,
            finished_at_before_finish INTEGER,
            set_aside INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (listener_id, book_id)
        ) WITHOUT ROWID)"_s,
        u"CREATE INDEX progress_by_book ON progress(book_id)"_s,
        u"CREATE INDEX progress_recently_played "
        u"ON progress(listener_id, status, last_played_at)"_s,
        u"CREATE INDEX progress_recently_finished "
        u"ON progress(listener_id, status, finished_at)"_s,

        uR"(CREATE TABLE bookmarks (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            listener_id INTEGER NOT NULL DEFAULT 1,
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            position_ms INTEGER NOT NULL DEFAULT 0,
            note TEXT NOT NULL DEFAULT '',
            kind INTEGER NOT NULL DEFAULT 0,
            created_at INTEGER
        ))"_s,
        u"CREATE INDEX bookmarks_by_book ON bookmarks(book_id, listener_id, position_ms, id)"_s,

        uR"(CREATE TABLE listening_events (
            id INTEGER PRIMARY KEY,
            listener_id INTEGER NOT NULL DEFAULT 1,
            book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
            kind INTEGER NOT NULL,
            from_ms INTEGER NOT NULL DEFAULT 0,
            to_ms INTEGER NOT NULL DEFAULT 0,
            speed REAL NOT NULL DEFAULT 1,
            started_at INTEGER NOT NULL,
            ended_at INTEGER
        ))"_s,
        u"CREATE INDEX listening_events_by_book "
        u"ON listening_events(book_id, listener_id, started_at, id)"_s,
        u"CREATE INDEX listening_events_by_time "
        u"ON listening_events(listener_id, started_at, id)"_s,

        // -- app state: small typed key/value pairs ----------------------------
        uR"(CREATE TABLE app_state (
            key TEXT PRIMARY KEY,
            type INTEGER NOT NULL,
            value
        ) WITHOUT ROWID)"_s,
    };

    for (const QString &statement : statements) {
        DOGEAR_TRY(session.execute(statement, {}, "create schema"_L1, StatementCache::Transient));
    }
    return ok();
}

} // namespace dogear::storage::detail
