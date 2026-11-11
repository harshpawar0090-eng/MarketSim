#pragma once

namespace marketsim::db {

class Database;

/// RAII transaction guard for SQLite.
/// Begins an IMMEDIATE transaction on construction.
/// If commit() is not called prior to destruction, automatically rolls back.
class Transaction {
public:
    explicit Transaction(Database& db);
    ~Transaction();

    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    Transaction(Transaction&& other) noexcept;
    Transaction& operator=(Transaction&& other) noexcept;

    /// Commits the active transaction. Throws if commit fails.
    void commit();

    /// Explicitly rolls back the transaction.
    void rollback();

    /// Returns true if transaction is currently active (not yet committed or rolled back).
    bool isActive() const noexcept { return active_; }

    /// Returns true if transaction was committed successfully.
    bool isCommitted() const noexcept { return committed_; }

private:
    Database* db_{nullptr};
    bool active_{false};
    bool committed_{false};
};

} // namespace marketsim::db
