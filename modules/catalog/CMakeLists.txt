# SPDX-License-Identifier: MIT
# akroa::catalog — LibriVox / Internet Archive catalogue, downloads, export
# and Wikidata links. Depends on core and Qt Network only.

if(NOT TARGET Qt6::Network)
    message(FATAL_ERROR "akroa::catalog needs Qt Network")
endif()

akroa_add_module(catalog
    PUBLIC_HEADERS
        include/akroa/catalog/CatalogProvider.h
        include/akroa/catalog/CatalogTypes.h
        include/akroa/catalog/DownloadManager.h
        include/akroa/catalog/Exporter.h
        include/akroa/catalog/FakeHttpClient.h
        include/akroa/catalog/GuardedHttpClient.h
        include/akroa/catalog/GuardedNetworkAccessManager.h
        include/akroa/catalog/HtmlText.h
        include/akroa/catalog/HttpClient.h
        include/akroa/catalog/InternetArchiveResolver.h
        include/akroa/catalog/LibriVoxProvider.h
        include/akroa/catalog/LinkResolver.h
        include/akroa/catalog/NetworkHttpClient.h
        include/akroa/catalog/NetworkPolicy.h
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
        src/GuardedHttpClient.cpp
        src/GuardedNetworkAccessManager.cpp
        src/HtmlText.cpp
        src/HttpClient.cpp
        src/InternetArchiveResolver.cpp
        src/LibriVoxProvider.cpp
        src/LinkResolver.cpp
        src/Logging.cpp
        src/Logging.h
        src/NetworkHttpClient.cpp
        src/NetworkPolicy.cpp
        src/Parse.cpp
        src/Parse.h
    PUBLIC_LIBRARIES
        akroa::core
        Qt6::Network)

set(catalog_tests librivox internetarchive linkresolver downloadmanager exporter networkhttpclient
    networkpolicy)
foreach(test IN LISTS catalog_tests)
    akroa_add_test(tst_catalog_${test} SOURCES tests/tst_${test}.cpp LIBRARIES akroa::catalog)
    if(TARGET tst_catalog_${test})
        # Tests may use the module's private parsing helpers.
        target_include_directories(tst_catalog_${test} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    endif()
endforeach()
