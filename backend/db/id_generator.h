#pragma once
// backend/db/id_generator.h
//
// Persistent SQLite-backed ID sequences for orders and fills.
// IDs are unique across application restarts.
// Uses the id_sequences table (created in schema v3 migration).

#include "database.h"
#include <cstdint>
#include <string>

namespace marketsim::db {

class IdGenerator {
public:
    /// Atomically fetch and increment the order ID sequence.
    /// Returns the next available order ID (starts at 1).
    static int64_t nextOrderId(Database& db);

    /// Atomically fetch and increment the fill ID sequence.
    /// Returns the next available fill ID (starts at 1).
    static int64_t nextFillId(Database& db);

    /// Peeks the current next order ID without incrementing.
    static int64_t peekNextOrderId(Database& db);

    /// Peeks the current next fill ID without incrementing.
    static int64_t peekNextFillId(Database& db);

    /// Advances the sequence to at least the given value if it is higher.
    static void updateNextOrderId(Database& db, int64_t id);
    static void updateNextFillId(Database& db, int64_t id);

    /// Seed the sequences from the maximum existing IDs in the database.
    /// Call once after migration if upgrading from pre-v3 schema.
    static void syncFromExisting(Database& db);

private:
    static int64_t nextId(Database& db, const std::string& name);
    static int64_t peekId(Database& db, const std::string& name);
    static void updateId(Database& db, const std::string& name, int64_t id);
};

} // namespace marketsim::db
