# Custom FindSQLite3.cmake
# Usage: find_package(SQLite3 REQUIRED)
# Sets: SQLite3_FOUND, SQLite3_INCLUDE_DIR, SQLite3_LIBRARY, SQLite3_LIBRARIES, SQLite3_VERSION
# Provides imported target: SQLite::SQLite3

# Allow user to specify custom paths
set(SQLite3_ROOT $ENV{SQLITE3_ROOT} CACHE PATH "Root directory of SQLite3 installation")

set(_sqlite3_roots
    ${SQLite3_ROOT}
    $ENV{SQLite3_ROOT}
    $ENV{SQLITE3_ROOT}
)

if (WIN32)
    set(_sqlite3_vcpkg_triplets)
    if(DEFINED VCPKG_TARGET_TRIPLET AND NOT "${VCPKG_TARGET_TRIPLET}" STREQUAL "")
        list(APPEND _sqlite3_vcpkg_triplets "${VCPKG_TARGET_TRIPLET}")
    endif()
    if(CMAKE_GENERATOR_PLATFORM MATCHES "^[Aa][Rr][Mm]64$")
        list(APPEND _sqlite3_vcpkg_triplets "arm64-windows")
    elseif(CMAKE_GENERATOR_PLATFORM MATCHES "^[Xx]64$")
        list(APPEND _sqlite3_vcpkg_triplets "x64-windows")
    endif()
    list(APPEND _sqlite3_vcpkg_triplets "x64-windows")
    list(REMOVE_DUPLICATES _sqlite3_vcpkg_triplets)

    # Windows: look for vcpkg, system, or user-provided
    foreach(_sqlite3_triplet IN LISTS _sqlite3_vcpkg_triplets)
        list(APPEND _sqlite3_roots
            $ENV{VCPKG_ROOT}/installed/${_sqlite3_triplet}
        )
    endforeach()
    list(APPEND _sqlite3_roots
        "$ENV{ProgramFiles}/SQLite"
        "$ENV{ProgramFiles_x86}/SQLite"
        "C:/SQLite"
        "C:/sqlite"
        "C:/msys64/mingw64"
        "C:/msys64/mingw32"
    )
    find_path(SQLite3_INCLUDE_DIR
        NAMES sqlite3.h
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES include
    )
    find_library(SQLite3_LIBRARY
        NAMES sqlite3 sqlite3.lib
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES lib
    )
elseif(APPLE)
    # macOS: Homebrew, MacPorts, system
    list(APPEND _sqlite3_roots
        /opt/homebrew
        /opt/homebrew/opt/sqlite
        /usr/local
        /usr/local/opt/sqlite
        /opt/local
        /opt/local/opt/sqlite
        /opt/local/libexec
        /usr
    )
    find_path(SQLite3_INCLUDE_DIR
        NAMES sqlite3.h
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES include
    )
    find_library(SQLite3_LIBRARY
        NAMES sqlite3
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES lib
    )
else()
    # Linux/Unix
    list(APPEND _sqlite3_roots
        /usr/local
        /usr
    )
    find_path(SQLite3_INCLUDE_DIR
        NAMES sqlite3.h
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES include
    )
    find_library(SQLite3_LIBRARY
        NAMES sqlite3
        PATHS ${_sqlite3_roots}
        PATH_SUFFIXES lib
    )
endif()

if(NOT SQLite3_INCLUDE_DIR)
    find_path(SQLite3_INCLUDE_DIR NAMES sqlite3.h)
endif()

if(NOT SQLite3_LIBRARY)
    find_library(SQLite3_LIBRARY NAMES sqlite3 sqlite3.lib)
endif()

option(COOLBOX_SQLITE_ALLOW_FETCH "Build SQLite from pinned source when no installed SDK is found" ON)
if((NOT SQLite3_LIBRARY OR NOT SQLite3_INCLUDE_DIR) AND COOLBOX_SQLITE_ALLOW_FETCH)
    include(FetchContent)
    include(GNUInstallDirs)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    message(STATUS "SQLite3 SDK not found; building SQLite 3.50.4 from source.")
    FetchContent_Declare(
        coolbox_sqlite_amalgamation
        URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
        URL_HASH SHA3_256=f131b68e6ba5fb891cc13ebb5ff9555054c77294cb92d8d1268bad5dba4fa2a1
    )
    FetchContent_MakeAvailable(coolbox_sqlite_amalgamation)

    if(NOT TARGET coolbox_bundled_sqlite3)
        add_library(coolbox_bundled_sqlite3 STATIC
            "${coolbox_sqlite_amalgamation_SOURCE_DIR}/sqlite3.c"
        )
        set_target_properties(coolbox_bundled_sqlite3 PROPERTIES
            POSITION_INDEPENDENT_CODE ON
            PUBLIC_HEADER "${coolbox_sqlite_amalgamation_SOURCE_DIR}/sqlite3.h"
        )
        target_include_directories(coolbox_bundled_sqlite3 PUBLIC
            "$<BUILD_INTERFACE:${coolbox_sqlite_amalgamation_SOURCE_DIR}>"
            "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        )
        find_package(Threads REQUIRED)
        target_link_libraries(coolbox_bundled_sqlite3 PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    endif()
    if(NOT TARGET SQLite::SQLite3)
        add_library(SQLite::SQLite3 ALIAS coolbox_bundled_sqlite3)
    endif()
    set(SQLite3_LIBRARY coolbox_bundled_sqlite3)
    set(SQLite3_INCLUDE_DIR "${coolbox_sqlite_amalgamation_SOURCE_DIR}")
endif()

if(SQLite3_INCLUDE_DIR AND EXISTS "${SQLite3_INCLUDE_DIR}/sqlite3.h")
    file(STRINGS "${SQLite3_INCLUDE_DIR}/sqlite3.h" _sqlite3_version_line
        REGEX "^#define SQLITE_VERSION[ \t]+\"[0-9.]+\""
    )
    if(_sqlite3_version_line MATCHES "\"([0-9.]+)\"")
        set(SQLite3_VERSION "${CMAKE_MATCH_1}")
    endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(SQLite3
    REQUIRED_VARS SQLite3_LIBRARY SQLite3_INCLUDE_DIR
    VERSION_VAR SQLite3_VERSION
)

if(SQLite3_FOUND)
    set(SQLite3_LIBRARIES ${SQLite3_LIBRARY})
    set(SQLite3_INCLUDE_DIRS ${SQLite3_INCLUDE_DIR})
    if(NOT TARGET SQLite::SQLite3 AND NOT TARGET coolbox_bundled_sqlite3)
        add_library(SQLite::SQLite3 UNKNOWN IMPORTED)
        set_target_properties(SQLite::SQLite3 PROPERTIES
            IMPORTED_LOCATION "${SQLite3_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${SQLite3_INCLUDE_DIR}"
        )
    endif()
endif()
