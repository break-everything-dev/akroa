# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::catalog — LibriVox / Internet Archive catalogue, downloads, export
# and Wikidata links. Depends on core and Qt Network only.

if(NOT TARGET Qt6::Network)
    message(FATAL_ERROR "dogear::catalog needs Qt Network")
endif()

dogear_add_module(catalog
    PUBLIC_HEADERS
        include/dogear/catalog/CatalogProvider.h
        include/dogear/catalog/CatalogTypes.h
        include/dogear/catalog/DownloadManager.h
        include/dogear/catalog/Exporter.h
        include/dogear/catalog/FakeHttpClient.h
        include/dogear/catalog/HtmlText.h
        include/dogear/catalog/HttpClient.h
        include/dogear/catalog/InternetArchiveResolver.h
        include/dogear/catalog/LibriVoxProvider.h
        include/dogear/catalog/LinkResolver.h
        include/dogear/catalog/NetworkHttpClient.h
    SOURCES
        src/CatalogTypes.cpp
        src/Completion.h
        src/DownloadManager.cpp
        src/Exporter.cpp
        src/FakeHttpClient.cpp
        src/FetchQueue.cpp
        src/FetchQueue.h
        src/FileHash.cpp
        src/FileHash.h
        src/HtmlText.cpp
        src/HttpClient.cpp
        src/InternetArchiveResolver.cpp
        src/LibriVoxProvider.cpp
        src/LinkResolver.cpp
        src/Logging.cpp
        src/Logging.h
        src/NetworkHttpClient.cpp
        src/Parse.cpp
        src/Parse.h
    PUBLIC_LIBRARIES
        dogear::core
        Qt6::Network)

set(catalog_tests librivox internetarchive linkresolver downloadmanager exporter networkhttpclient)
foreach(test IN LISTS catalog_tests)
    dogear_add_test(tst_catalog_${test} SOURCES tests/tst_${test}.cpp LIBRARIES dogear::catalog)
    if(TARGET tst_catalog_${test})
        # Tests may use the module's private parsing helpers.
        target_include_directories(tst_catalog_${test} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    endif()
endforeach()
