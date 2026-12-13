# SPDX-License-Identifier: MIT
# akroa::storage — the SQLite database: schema, migrations, repositories.
# Depends on core and Qt SQL (QSQLITE driver). The only module that contains
# SQL; no public header includes a QtSql header. Qt packages are found by the
# top-level CMakeLists.

akroa_add_module(storage
    PUBLIC_HEADERS
        include/akroa/storage/AppStateRepository.h
        include/akroa/storage/BookQuery.h
        include/akroa/storage/BookRecord.h
        include/akroa/storage/BookRepository.h
        include/akroa/storage/BookmarkRepository.h
        include/akroa/storage/Database.h
        include/akroa/storage/HistoryRepository.h
        include/akroa/storage/LibraryRootRepository.h
        include/akroa/storage/Listener.h
        include/akroa/storage/Logging.h
        include/akroa/storage/PersonRepository.h
        include/akroa/storage/ProgressRepository.h
        include/akroa/storage/ProvenanceRepository.h
        include/akroa/storage/SeriesRepository.h
        include/akroa/storage/TagRepository.h
        include/akroa/storage/Transaction.h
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
        akroa::core
    PRIVATE_LIBRARIES
        Qt6::Sql)

if(AKROA_BUILD_TESTS)
    # The tests are white-box where they have to be: they reach src/ for raw
    # SQL access and for opening a database with a chosen migration plan.
    function(akroa_storage_test name)
        akroa_add_test(tst_storage_${name}
            SOURCES tests/tst_${name}.cpp tests/TestSupport.h
            LIBRARIES akroa::storage Qt6::Sql
            ${ARGN})
        target_include_directories(tst_storage_${name} PRIVATE src)
    endfunction()

    akroa_storage_test(database)
    akroa_storage_test(migrations)
    akroa_storage_test(progress)
    akroa_storage_test(bookmarks)
    akroa_storage_test(concurrency)
    akroa_storage_test(books)
    akroa_storage_test(library)
    akroa_storage_test(bin)
    akroa_storage_test(relocation)
    akroa_storage_test(catalogue)
    akroa_storage_test(provenance)
    akroa_storage_test(scale LABELS slow)

    # Crash safety: a helper process saves progress in a loop and is killed.
    qt_add_executable(storage_crash_helper tests/crash_helper.cpp)
    target_link_libraries(storage_crash_helper PRIVATE akroa::storage)
    akroa_target_defaults(storage_crash_helper)
    akroa_storage_test(crashsafety)
    add_dependencies(tst_storage_crashsafety storage_crash_helper)
    target_compile_definitions(tst_storage_crashsafety PRIVATE
        AKROA_STORAGE_CRASH_HELPER="$<TARGET_FILE:storage_crash_helper>")
endif()
