# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::storage — the SQLite database: schema, migrations, repositories.
# Depends on core and Qt SQL (QSQLITE driver). The only module that contains
# SQL; no public header includes a QtSql header. Qt packages are found by the
# top-level CMakeLists.

dogear_add_module(storage
    PUBLIC_HEADERS
        include/dogear/storage/AppStateRepository.h
        include/dogear/storage/BookQuery.h
        include/dogear/storage/BookRecord.h
        include/dogear/storage/BookRepository.h
        include/dogear/storage/BookmarkRepository.h
        include/dogear/storage/Database.h
        include/dogear/storage/HistoryRepository.h
        include/dogear/storage/LibraryRootRepository.h
        include/dogear/storage/Listener.h
        include/dogear/storage/Logging.h
        include/dogear/storage/PersonRepository.h
        include/dogear/storage/ProgressRepository.h
        include/dogear/storage/ProvenanceRepository.h
        include/dogear/storage/SeriesRepository.h
        include/dogear/storage/TagRepository.h
        include/dogear/storage/Transaction.h
    SOURCES
        src/Annotations.cpp
        src/Annotations.h
        src/AppStateRepository.cpp
        src/BookQueries.cpp
        src/BookRepository.cpp
        src/BookStore.cpp
        src/BookStore.h
        src/BookmarkRepository.cpp
        src/Codes.h
        src/Convert.cpp
        src/Convert.h
        src/Database.cpp
        src/DatabaseAccess.h
        src/HistoryRepository.cpp
        src/Keys.cpp
        src/Keys.h
        src/LibraryRootRepository.cpp
        src/Logging.cpp
        src/Migrations.cpp
        src/Migrations.h
        src/PersonRepository.cpp
        src/ProgressRepository.cpp
        src/ProvenanceRepository.cpp
        src/Rows.cpp
        src/Rows.h
        src/SchemaV1.cpp
        src/SeriesRepository.cpp
        src/Session.cpp
        src/Session.h
        src/TagRepository.cpp
        src/Transaction.cpp
        src/Try.h
    PUBLIC_LIBRARIES
        dogear::core
    PRIVATE_LIBRARIES
        Qt6::Sql)

if(DOGEAR_BUILD_TESTS)
    # The tests are white-box where they have to be: they reach src/ for raw
    # SQL access and for opening a database with a chosen migration plan.
    function(dogear_storage_test name)
        dogear_add_test(tst_storage_${name}
            SOURCES tests/tst_${name}.cpp tests/TestSupport.h
            LIBRARIES dogear::storage Qt6::Sql
            ${ARGN})
        target_include_directories(tst_storage_${name} PRIVATE src)
    endfunction()

    dogear_storage_test(database)
    dogear_storage_test(migrations)
    dogear_storage_test(progress)
    dogear_storage_test(bookmarks)
    dogear_storage_test(concurrency)
    dogear_storage_test(books)
    dogear_storage_test(library)
    dogear_storage_test(bin)
    dogear_storage_test(relocation)
    dogear_storage_test(catalogue)
    dogear_storage_test(provenance)
    dogear_storage_test(scale LABELS slow)

    # Crash safety: a helper process saves progress in a loop and is killed.
    qt_add_executable(storage_crash_helper tests/crash_helper.cpp)
    target_link_libraries(storage_crash_helper PRIVATE dogear::storage)
    dogear_target_defaults(storage_crash_helper)
    dogear_storage_test(crashsafety)
    add_dependencies(tst_storage_crashsafety storage_crash_helper)
    target_compile_definitions(tst_storage_crashsafety PRIVATE
        DOGEAR_STORAGE_CRASH_HELPER="$<TARGET_FILE:storage_crash_helper>")
endif()
