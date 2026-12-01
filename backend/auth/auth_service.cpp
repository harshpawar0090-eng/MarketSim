// backend/auth/auth_service.cpp
//
// Authentication service implementation.
// v3 Hardening changes:
//  - Sessions stored by SHA-256(token) hash, raw token never persisted.
//  - Login automatically upgrades legacy PBKDF2 hashes to 600,000 iterations.

#include "auth_service.h"
#include "crypto.h"
#include "../db/transaction.h"
#include "../vendor/sqlite/sqlite3.h"

#include <ctime>
#include <iostream>
#include <stdexcept>

namespace marketsim::auth {

bool AuthService::isSetupComplete(db::Database& db) const {
    return db.queryScalarInt(
        "SELECT COUNT(*) FROM app_user WHERE id = 1;", 0) > 0;
}

UserRecord AuthService::createUser(db::Database& db,
                                   const std::string& username,
                                   const std::string& email,
                                   const std::string& password) {
    if (isSetupComplete(db)) {
        throw std::runtime_error("Application user already exists. "
                                 "Only one user is supported.");
    }
    if (username.empty()) throw std::runtime_error("Username cannot be empty.");
    if (password.size() < 8)
        throw std::runtime_error("Password must be at least 8 characters.");

    std::string hash = hashPassword(password);
    int64_t now = static_cast<int64_t>(std::time(nullptr));

    db::Transaction txn(db);

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO app_user(id, username, email, password_hash, created_at, is_active) "
        "VALUES(1, ?, ?, ?, ?, 1);";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK)
        throw std::runtime_error(std::string("Prepare createUser: ") + sqlite3_errmsg(db.getHandle()));

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_STATIC);
    if (!email.empty())
        sqlite3_bind_text(stmt, 2, email.c_str(), -1, SQLITE_STATIC);
    else
        sqlite3_bind_null(stmt, 2);
    sqlite3_bind_text(stmt, 3, hash.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 4, now);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("Insert app_user failed: ")
                                 + sqlite3_errmsg(db.getHandle()));
    }

    txn.commit();

    return UserRecord{1, username, email, hash, now, true};
}

std::optional<SessionRecord> AuthService::login(db::Database& db,
                                                const std::string& username,
                                                const std::string& password) {
    // Load user
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT id, username, email, password_hash, created_at, is_active "
        "FROM app_user WHERE username = ? LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return std::nullopt;

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_STATIC);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return std::nullopt; // unknown user
    }

    int64_t userId   = sqlite3_column_int64(stmt, 0);
    std::string uname = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    const char* eptr  = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    std::string email = eptr ? eptr : "";
    std::string storedHash = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    bool isActive = sqlite3_column_int(stmt, 5) != 0;
    sqlite3_finalize(stmt);

    if (!isActive) return std::nullopt;

    // Verify password (slow operation outside transaction)
    if (!verifyPassword(password, storedHash)) return std::nullopt;

    // Upgrade legacy hash if needed (600k iterations vs 100k)
    if (needsRehash(storedHash)) {
        try {
            std::string newHash = hashPassword(password);
            sqlite3_stmt* upStmt = nullptr;
            const char* upSql = "UPDATE app_user SET password_hash = ? WHERE id = 1;";
            int urc = sqlite3_prepare_v2(db.getHandle(), upSql, -1, &upStmt, nullptr);
            if (urc == SQLITE_OK) {
                sqlite3_bind_text(upStmt, 1, newHash.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(upStmt);
                sqlite3_finalize(upStmt);
                std::cout << "[Auth] Password hash upgraded to " << kCurrentIterations << " iterations.\n";
            }
        } catch (...) {
            // Non-fatal: login still succeeds even if rehash fails
        }
    }

    // Create session: generate raw token, store SHA-256(token) in DB.
    // The raw token is returned to the client and NEVER stored.
    std::string rawToken  = generateSessionToken();
    std::string tokenHash = sha256Hex(rawToken);

    int64_t now       = static_cast<int64_t>(std::time(nullptr));
    int64_t expiresAt = now + kSessionLifetimeSeconds;

    stmt = nullptr;
    const char* ssql =
        "INSERT INTO sessions(token_hash, user_id, created_at, expires_at, revoked) "
        "VALUES(?, ?, ?, ?, 0);";
    rc = sqlite3_prepare_v2(db.getHandle(), ssql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return std::nullopt;

    sqlite3_bind_text(stmt, 1, tokenHash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, userId);
    sqlite3_bind_int64(stmt, 3, now);
    sqlite3_bind_int64(stmt, 4, expiresAt);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return std::nullopt;

    // Return the raw token; it will not be retrievable from the DB later.
    return SessionRecord{rawToken, userId, now, expiresAt, false};
}

bool AuthService::logout(db::Database& db, const std::string& rawToken) {
    std::string tokenHash = sha256Hex(rawToken);

    sqlite3_stmt* stmt = nullptr;
    const char* sql = "UPDATE sessions SET revoked = 1 WHERE token_hash = ?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, tokenHash.c_str(), -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return rc == SQLITE_DONE && sqlite3_changes(db.getHandle()) > 0;
}

std::optional<UserRecord> AuthService::validateSession(db::Database& db,
                                                       const std::string& rawToken) const {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    std::string tokenHash = sha256Hex(rawToken);

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT u.id, u.username, u.email, u.password_hash, u.created_at, u.is_active "
        "FROM sessions s JOIN app_user u ON u.id = s.user_id "
        "WHERE s.token_hash = ? AND s.revoked = 0 AND s.expires_at > ? "
        "LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return std::nullopt;

    sqlite3_bind_text(stmt, 1, tokenHash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, now);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return std::nullopt;
    }

    UserRecord u;
    u.id           = sqlite3_column_int64(stmt, 0);
    u.username     = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    const char* ep = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    u.email        = ep ? ep : "";
    u.passwordHash = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    u.createdAt    = sqlite3_column_int64(stmt, 4);
    u.isActive     = sqlite3_column_int(stmt, 5) != 0;
    sqlite3_finalize(stmt);

    return u;
}

void AuthService::cleanExpiredSessions(db::Database& db) {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "DELETE FROM sessions WHERE revoked = 1 OR expires_at <= ?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return;
    sqlite3_bind_int64(stmt, 1, now);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

} // namespace marketsim::auth
