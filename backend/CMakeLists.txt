# backend/CMakeLists.txt
#
# MarketSim backend server — Phase 1 proof-of-concept.
#
# Framework: cpp-httplib (vendor/httplib/httplib.h)
#   - Single-header MIT library, no external dependencies.
#   - Windows / MinGW compatible.
#   - Upgrade path: replace with Drogon once vcpkg is set up for the
#     project's MinGW toolchain (see DECISIONS.md D-005).
#
# Requires: marketsim_core (defined in the parent CMakeLists.txt)
# Output:   marketsim_backend  executable
# -------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.16)

# -------------------------------------------------------------------------
# Source files
# -------------------------------------------------------------------------
set(BACKEND_SOURCES
    server_main.cpp
    api/health_handler.h      # header-only handler; listed for IDE indexing
)

add_executable(marketsim_backend ${BACKEND_SOURCES})

# -------------------------------------------------------------------------
# Include paths
#   - Parent source root → all existing core headers (market/, broker/, etc.)
#   - ${CMAKE_CURRENT_SOURCE_DIR} → backend/ local headers (api/, vendor/)
# -------------------------------------------------------------------------
target_include_directories(marketsim_backend
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..   # project root → marketsim_core headers
)

# -------------------------------------------------------------------------
# Link the existing core library.
# This validates that the backend can reach all existing C++ business logic.
# -------------------------------------------------------------------------
target_link_libraries(marketsim_backend PRIVATE marketsim_core)

# -------------------------------------------------------------------------
# Windows socket support required by cpp-httplib.
# mingw32 provides ws2_32 as a standard system library.
# -------------------------------------------------------------------------
if(WIN32)
    target_link_libraries(marketsim_backend PRIVATE ws2_32)
endif()

# -------------------------------------------------------------------------
# Compiler flags — match the existing project style
# -------------------------------------------------------------------------
target_compile_options(marketsim_backend PRIVATE ${MARKETSIM_WARNINGS})
set_target_properties(marketsim_backend PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# -------------------------------------------------------------------------
# Windows version target.
# cpp-httplib requires Windows 10+ (_WIN32_WINNT >= 0x0A00).
# This is safe: the backend only targets developer machines running Win 10+.
# -------------------------------------------------------------------------
if(WIN32)
    target_compile_definitions(marketsim_backend PRIVATE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
endif()

message(STATUS "MarketSim backend target configured: marketsim_backend")
message(STATUS "  Health endpoint: GET /api/v1/health")

# -------------------------------------------------------------------------
# Copy MinGW runtime DLLs next to the backend exe on Windows/MinGW builds
# so the executable can run without the MinGW bin directory on PATH.
# -------------------------------------------------------------------------
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(MINGW_RUNTIME_DLLS
        libgcc_s_seh-1.dll
        libstdc++-6.dll
        libwinpthread-1.dll
    )
    foreach(dll IN LISTS MINGW_RUNTIME_DLLS)
        get_filename_component(compiler_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        set(dll_src "${compiler_bin_dir}/${dll}")
        if(EXISTS "${dll_src}")
            add_custom_command(TARGET marketsim_backend POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${dll_src}"
                    "$<TARGET_FILE_DIR:marketsim_backend>/${dll}"
                COMMENT "Copying ${dll} to backend output directory"
            )
        endif()
    endforeach()
endif()
