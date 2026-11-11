#include "transaction.h"
#include "database.h"

#include <iostream>

namespace marketsim::db {

Transaction::Transaction(Database& db)
    : db_(&db)
    , active_(false)
    , committed_(false) {
    if (db_) {
        db_->beginTransaction();
        active_ = true;
    }
}

Transaction::~Transaction() {
    if (active_ && db_) {
        try {
            db_->rollbackTransaction();
        } catch (const std::exception& e) {
            std::cerr << "[Transaction::~Transaction] Warning: rollback failed: " << e.what() << "\n";
        } catch (...) {
            std::cerr << "[Transaction::~Transaction] Warning: rollback failed with unknown error\n";
        }
        active_ = false;
    }
}

Transaction::Transaction(Transaction&& other) noexcept
    : db_(other.db_)
    , active_(other.active_)
    , committed_(other.committed_) {
    other.db_ = nullptr;
    other.active_ = false;
    other.committed_ = false;
}

Transaction& Transaction::operator=(Transaction&& other) noexcept {
    if (this != &other) {
        if (active_ && db_) {
            try {
                db_->rollbackTransaction();
            } catch (...) {}
        }
        db_ = other.db_;
        active_ = other.active_;
        committed_ = other.committed_;

        other.db_ = nullptr;
        other.active_ = false;
        other.committed_ = false;
    }
    return *this;
}

void Transaction::commit() {
    if (!active_ || !db_) {
        throw std::runtime_error("Cannot commit: transaction is not active");
    }
    db_->commitTransaction();
    active_ = false;
    committed_ = true;
}

void Transaction::rollback() {
    if (!active_ || !db_) {
        return; // No-op if already finished
    }
    db_->rollbackTransaction();
    active_ = false;
    committed_ = false;
}

} // namespace marketsim::db
