# backend/CMakeLists.txt
#
# MarketSim backend server & persistence layer (Phase 1, Phase 2A, Phase 2B).
#
# Targets:
#   sqlite3             - Official SQLite 3.54.1 amalgamation static library (C)
#   marketsim_db        - MarketSim persistence & connection manager (C++17)
#   marketsim_services  - Paper trading services, auth, and state manager (C++17)
#   marketsim_backend   - HTTP application server (cpp-httplib + services)
#   db_smoke_tests      - Database verification & regression suite
#   phase2b_tests       - Comprehensive Phase 2B persistent paper trading test suite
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
    db/schema.cpp
    db/schema.h
    db/id_generator.cpp
    db/id_generator.h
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
# 3. MarketSim Services module (marketsim_services)
# -------------------------------------------------------------------------
set(SERVICES_SOURCES
    auth/crypto.cpp
    auth/crypto.h
    auth/auth_service.cpp
    auth/auth_service.h
    auth/session_middleware.h
    services/account_service.cpp
    services/account_service.h
    services/ledger_service.cpp
    services/ledger_service.h
    services/instrument_service.cpp
    services/instrument_service.h
    services/order_service.cpp
    services/order_service.h
    services/portfolio_service.cpp
    services/portfolio_service.h
    services/app_state.cpp
    services/app_state.h
    services/engine_restoration.cpp
    services/engine_restoration.h
    market_data/market_data_provider.h
    market_data/market_session.h
    market_data/market_session.cpp
    market_data/nse_instrument_service.h
    market_data/nse_instrument_service.cpp
    market_data/quote_pipeline.h
    market_data/quote_pipeline.cpp
    market_data/angel_one_provider.h
    market_data/angel_one_provider.cpp
    market_data/angelone_live_connection.h
    market_data/angelone_live_connection.cpp
    market_data/historical_candle_service.h
    market_data/historical_candle_service.cpp
    market_data/websocket_broadcaster.h
    market_data/websocket_broadcaster.cpp
)

add_library(marketsim_services STATIC ${SERVICES_SOURCES})

target_include_directories(marketsim_services PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(marketsim_services PUBLIC
    marketsim_db
    marketsim_core
)

if(WIN32)
    target_link_libraries(marketsim_services PUBLIC bcrypt ws2_32 winhttp iphlpapi)
    target_compile_definitions(marketsim_services PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(marketsim_services PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(marketsim_services PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 4. HTTP Server executable (marketsim_backend)
# -------------------------------------------------------------------------
set(BACKEND_SOURCES
    server_main.cpp
    api/health_handler.h
    api/json_utils.h
    api/v1/auth_handler.h
    api/v1/account_handler.h
    api/v1/portfolio_handler.h
    api/v1/orders_handler.h
    api/v1/trades_handler.h
    api/v1/market_handler.h
    api/v1/analytics_handler.h
)

add_executable(marketsim_backend ${BACKEND_SOURCES})

target_include_directories(marketsim_backend PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(marketsim_backend PRIVATE
    marketsim_services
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
# 5. Database Smoke Tests executable (db_smoke_tests)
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

# -------------------------------------------------------------------------
# 6. Phase 2B Test Suite executable (phase2b_tests)
# -------------------------------------------------------------------------
add_executable(phase2b_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/phase2b_tests.cpp
)

target_include_directories(phase2b_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(phase2b_tests PRIVATE marketsim_services)
target_compile_options(phase2b_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(phase2b_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(WIN32)
    target_compile_definitions(phase2b_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

# -------------------------------------------------------------------------
# 6b. Live HTTP REST API tests (http_api_tests)
# -------------------------------------------------------------------------
add_executable(http_api_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/http_api_tests.cpp
)

target_include_directories(http_api_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(http_api_tests PRIVATE marketsim_services)
if(WIN32)
    target_link_libraries(http_api_tests PRIVATE ws2_32)
    target_compile_definitions(http_api_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()
target_compile_options(http_api_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(http_api_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

message(STATUS "MarketSim backend configured: marketsim_backend, marketsim_services, marketsim_db, sqlite3")
message(STATUS "MarketSim tests configured: db_smoke_tests, phase2b_tests, hardening_tests")

# -------------------------------------------------------------------------
# 7. Hardening Test Suite (hardening_tests)
# -------------------------------------------------------------------------
add_executable(hardening_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/hardening_tests.cpp
)

target_include_directories(hardening_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(hardening_tests PRIVATE marketsim_services)

if(WIN32)
    target_link_libraries(hardening_tests PRIVATE ws2_32)
    target_compile_definitions(hardening_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(hardening_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(hardening_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 8. Acceptance Gap Test Suite (acceptance_gap_tests)
# -------------------------------------------------------------------------
add_executable(acceptance_gap_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/acceptance_gap_tests.cpp
)

target_include_directories(acceptance_gap_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(acceptance_gap_tests PRIVATE marketsim_services)

if(WIN32)
    target_link_libraries(acceptance_gap_tests PRIVATE ws2_32)
    target_compile_definitions(acceptance_gap_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(acceptance_gap_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(acceptance_gap_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 9. Real-Time Market Data Test Suite (market_data_tests)
# -------------------------------------------------------------------------
add_executable(market_data_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/market_data_tests.cpp
)

target_include_directories(market_data_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(market_data_tests PRIVATE marketsim_services)

if(WIN32)
    target_link_libraries(market_data_tests PRIVATE ws2_32)
    target_compile_definitions(market_data_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(market_data_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(market_data_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 9b. Angel One Live Authentication Test Utility (angelone_auth_test)
# -------------------------------------------------------------------------
add_executable(angelone_auth_test
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/angelone_auth_test.cpp
)

target_include_directories(angelone_auth_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(angelone_auth_test PRIVATE marketsim_services)

if(WIN32)
    target_link_libraries(angelone_auth_test PRIVATE ws2_32 winhttp iphlpapi bcrypt)
    target_compile_definitions(angelone_auth_test PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(angelone_auth_test PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(angelone_auth_test PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 10. Quantitative Analytics & What-If Test Suite (analytics_tests)
# -------------------------------------------------------------------------
add_executable(analytics_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/../TESTS/analytics_tests.cpp
)

target_include_directories(analytics_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(analytics_tests PRIVATE marketsim_services)

if(WIN32)
    target_link_libraries(analytics_tests PRIVATE ws2_32)
    target_compile_definitions(analytics_tests PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

target_compile_options(analytics_tests PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(analytics_tests PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# 7. Copy MinGW runtime DLLs next to executables on Windows/MinGW builds
# -------------------------------------------------------------------------
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(MINGW_RUNTIME_DLLS
        libgcc_s_seh-1.dll
        libstdc++-6.dll
        libwinpthread-1.dll
    )
    get_filename_component(compiler_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(target_name marketsim_backend db_smoke_tests phase2b_tests http_api_tests hardening_tests acceptance_gap_tests market_data_tests analytics_tests)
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
