#include "db_config.h"

#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace marketsim::db {

namespace {

std::filesystem::path getExecutableDirectory() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        return std::filesystem::path(buffer).parent_path();
    }
#endif
    return std::filesystem::current_path();
}

std::filesystem::path findProjectRoot() {
    // 1. Check current working directory first
    try {
        auto cwd = std::filesystem::current_path();
        if (std::filesystem::exists(cwd / "PROJECT_OVERVIEW.md") ||
            std::filesystem::exists(cwd / "cmakelists.txt")) {
            return cwd;
        }
    } catch (...) {}

    // 2. Walk upwards from executable directory
    try {
        auto curr = getExecutableDirectory();
        for (int i = 0; i < 5; ++i) {
            if (std::filesystem::exists(curr / "PROJECT_OVERVIEW.md") ||
                std::filesystem::exists(curr / "cmakelists.txt")) {
                return curr;
            }
            if (!curr.has_parent_path() || curr == curr.parent_path()) {
                break;
            }
            curr = curr.parent_path();
        }
    } catch (...) {}

    // 3. Fallback to current working directory
    return std::filesystem::current_path();
}

} // namespace

std::filesystem::path resolveDatabasePath(const std::string& configured_path) {
    // 1. Memory database
    if (configured_path == ":memory:") {
        return std::filesystem::path(":memory:");
    }

    // 2. Check MARKETSIM_DB_PATH environment override
    const char* env_db_path = std::getenv("MARKETSIM_DB_PATH");
    if (env_db_path && env_db_path[0] != '\0') {
        std::string env_str(env_db_path);
        if (env_str == ":memory:") {
            return std::filesystem::path(":memory:");
        }
        std::filesystem::path p(env_str);
        if (p.is_absolute()) {
            return p.lexically_normal();
        }
        // Relative MARKETSIM_DB_PATH resolved relative to project root
        return (findProjectRoot() / p).lexically_normal();
    }

    // 3. Absolute path configured
    std::filesystem::path target(configured_path);
    if (target.is_absolute()) {
        return target.lexically_normal();
    }

    // 4. Check MARKETSIM_DATA_DIR environment variable
    const char* env_data_dir = std::getenv("MARKETSIM_DATA_DIR");
    if (env_data_dir && env_data_dir[0] != '\0') {
        return (std::filesystem::path(env_data_dir) / target).lexically_normal();
    }

    // 5. Stable location: resolve relative to project root
    auto root = findProjectRoot();
    return (root / target).lexically_normal();
}

} // namespace marketsim::db
