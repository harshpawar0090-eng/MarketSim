# backend/CMakeLists.txt
#
# MarketSim backend server & persistence layer (Phase 1 + Phase 2A).
#
# Targets:
#   sqlite3             - Official SQLite 3.54.1 amalgamation static library (C)
#   marketsim_db        - MarketSim persistence & connection manager (C++17)
#   marketsim_backend   - HTTP application server (cpp-httplib + core + db)
#   db_smoke_tests      - Database verification & regression suite
# -------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.16)

# -------------------------------------------------------------------------
# 1. SQLite 3 static library (vendored official amalgamation)
# -------------------------------------------------------------------------
set(SQLITE_SOURCES
    vendor/sqlite/sqlite3.c
    vendor/sqlite/sqlite3.h
)

add_library(sqlite3 STATIC ${SQLITE_SOURCES})

target_include_directories(sqlite3 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/sqlite
)

target_compile_definitions(sqlite3 PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_ENABLE_COLUMN_METADATA
    SQLITE_ENABLE_FTS5
    SQLITE_ENABLE_RTREE
)

# SQLite is third-party C; suppress compiler warnings for clean build logs
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sqlite3 PRIVATE -w)
endif()

# -------------------------------------------------------------------------
# 2. MarketSim Database module (marketsim_db)
# -------------------------------------------------------------------------
set(DB_SOURCES
    db/database.cpp
    db/database.h
    db/db_config.cpp
    db/db_config.h
    db/transaction.cpp
    db/transaction.h
)

add_library(marketsim_db STATIC ${DB_SOURCES})

target_include_directories(marketsim_db PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(marketsim_db PUBLIC sqlite3)
target_compile_options(marketsim_db PRIVATE ${MARKETSIM_WARNINGS})

set_target_properties(marketsim_db PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(WIN32)
    target_compile_definitions(marketsim_db PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

# -------------------------------------------------------------------------
# 3. HTTP Server executable (marketsim_backend)
# -------------------------------------------------------------------------
set(BACKEND_SOURCES
    server_main.cpp
    api/health_handler.h
)

add_executable(marketsim_backend ${BACKEND_SOURCES})

target_include_directories(marketsim_backend PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(marketsim_backend PRIVATE
    marketsim_core
    marketsim_db
)

if(WIN32)
    target_link_libraries(marketsim_backend PRIVATE ws2_32)
    target_compile_definitions(marketsim_backend PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(marketsim_backend PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(marketsim_backend PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 4. Database Smoke Tests executable (db_smoke_tests)
# -------------------------------------------------------------------------
add_executable(db_smoke_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/db_smoke_tests.cpp
)

target_include_directories(db_smoke_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(db_smoke_tests PRIVATE marketsim_db)
target_compile_options(db_smoke_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(db_smoke_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(WIN32)
    target_compile_definitions(db_smoke_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

message(STATUS "MarketSim backend configured: marketsim_backend, marketsim_db, sqlite3")
message(STATUS "MarketSim tests configured: db_smoke_tests")

# -------------------------------------------------------------------------
# 5. Copy MinGW runtime DLLs next to executables on Windows/MinGW builds
# -------------------------------------------------------------------------
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(MINGW_RUNTIME_DLLS
        libgcc_s_seh-1.dll
        libstdc++-6.dll
        libwinpthread-1.dll
    )
    get_filename_component(compiler_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(target_name marketsim_backend db_smoke_tests)
        foreach(dll IN LISTS MINGW_RUNTIME_DLLS)
            set(dll_src "${compiler_bin_dir}/${dll}")
            if(EXISTS "${dll_src}")
                add_custom_command(TARGET ${target_name} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${dll_src}"
                        "$<TARGET_FILE_DIR:${target_name}>/${dll}"
                    COMMENT "Copying ${dll} to $<TARGET_FILE_DIR:${target_name}>"
                )
            endif()
        endforeach()
    endforeach()
endif()
