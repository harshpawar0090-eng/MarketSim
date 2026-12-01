# MarketSim — Security Architecture & Threat Model

This document details the security controls implemented in MarketSim, distinguishes implemented controls from future hardening recommendations, and presents a structured threat model. **No actual credentials, keys, or secrets are included.**

---

## 1. Implemented Security Controls

### 1.1 Password Hashing & Migration (`backend/auth/crypto.h`, `crypto.cpp`)
- **Algorithm**: PBKDF2-HMAC-SHA256 implemented via Windows CNG (`bcrypt.dll` / `BCryptDeriveKeyPBKDF2`).
- **Work Factor**: `kCurrentIterations = 600,000` iterations with a fresh 16-byte cryptographic random salt per password.
- **Storage Format**: `pbkdf2-sha256$<iterations>$<base64_salt>$<base64_hash>`.
- **Legacy Migration**: `kLegacyIterations = 100,000` hashes (`$pbkdf2-sha256$100000$...`) are verified and flagged via `needsRehash()` so login automatically upgrades the stored hash to 600,000 iterations.
- **Timing Attack Mitigation**: `verifyPassword()` uses constant-time comparison.

### 1.2 Session Management & Token Storage (`backend/auth/auth_service.cpp`, `backend/db/schema.cpp`)
- **Token Generation**: 32 random bytes from `BCryptGenRandom` (`BCRYPT_USE_SYSTEM_PREFERRED_RNG`), encoded as a 64-character hex string.
- **Token Storage (v3 Schema)**: Raw bearer tokens are returned to the client **only once** at setup/login. SQLite `sessions.token_hash` stores only `sha256Hex(rawToken)`.
- **Revocation & Expiry**: `logout()` sets `revoked = 1`; `validateSession()` checks `revoked = 0` and `expires_at > now`.
- **Single-User Guard**: `app_user` and `account` enforce `CHECK(id = 1)` at the SQLite schema level, and `POST /api/v1/auth/setup` returns `409 Conflict` once initialized.

### 1.3 API Protection & Authorization (`backend/auth/session_middleware.h`)
- **Protected Routes**: Account, Portfolio, Orders, Trades, Analytics, `POST /api/v1/market/tick`, `POST /api/v1/market/mode`, `POST /api/v1/market/live/subscribe`, `GET /api/v1/auth/me`, and `POST /api/v1/auth/logout` all call `auth::requireAuth(...)`.
- **Public Read-Only Routes**: Health checks, `auth/setup-status`, `market/stocks`, `market/index`, `market/indices`, `market/session`, `market/mode` (`GET`), `market/live-status`, and `/ws/quotes` do not require bearer tokens.
- **Thread-Safe Access**: All mutable state handlers acquire `std::lock_guard<std::mutex>` on `app.getMutex()`.

### 1.4 Input Validation & Database Integrity
- **Request Validation**: `auth_handler.h` enforces non-empty `username`, `password.length() >= 8`, and `initial_capital_inr > 0`; `orders_handler.h` validates `symbol`, `side`, `quantity > 0`, `order_type`, and required limit/trigger prices.
- **SQL Injection Prevention**: Database repositories and `schema.cpp` use parameterized `sqlite3_prepare_v2` + `sqlite3_bind_*` calls for user-supplied values.
- **Idempotency**: `orders.idempotency_key` (`UNIQUE`) prevents duplicate order submission on client retries.
- **Financial Durability**: `PRAGMA foreign_keys = ON;`, `PRAGMA journal_mode = WAL;`, `PRAGMA synchronous = FULL;`, integer-paise storage, and RAII `db::Transaction` (`BEGIN IMMEDIATE` / auto-rollback).

### 1.5 External Broker Credentials & TOTP (`start-marketsim.ps1`, `angelone_live_connection.cpp`)
- **Credential Isolation**: Angel One credentials (`ANGELONE_API_KEY`, `ANGELONE_CLIENT_CODE`, `ANGELONE_PIN`, `ANGELONE_TOTP_SECRET`) are stored in a local `.env` file (excluded from Git), loaded into the **Process**-scoped environment by `start-marketsim.ps1`, and read into memory via `std::getenv`.
- **No Credential Echoing**: `start-marketsim.ps1` explicitly suppresses printing credential values.
- **RFC 6238 TOTP**: Generated in-process from `ANGELONE_TOTP_SECRET` over HTTPS (`WinHTTP`) without external CLI tools.

---

## 2. Threat Model Matrix

| Threat | Affected Component(s) | Existing Mitigation | Remaining Risk / Gap |
|---|---|---|---|
| **Offline password cracking** | `app_user.password_hash` | PBKDF2-SHA256 with 600,000 iterations + 16-byte random salt | Weak user-chosen passwords (only min length 8 enforced; no complexity/breach check) |
| **Database leak exposing active sessions** | `sessions` table | Only SHA-256 `token_hash` stored in DB (v3 schema); raw token never persisted | Bearer token in browser storage could be stolen via XSS if frontend XSS occurs |
| **SQL Injection** | `backend/services/*`, `backend/db/*` | `sqlite3_prepare_v2` + `sqlite3_bind_*` parameterized queries | Any future raw string-concatenated SQL would bypass this if not reviewed |
| **Cleartext local traffic / MITM** | `http://127.0.0.1:8080`, `/ws/quotes` | Binds to `127.0.0.1` loopback by default | No built-in TLS on `httplib::Server`; unsafe if `MARKETSIM_HOST=0.0.0.0` is used on untrusted LANs |
| **Overly permissive CORS** | `backend/server_main.cpp` | Localhost-only binding by default | `Access-Control-Allow-Origin: *` allows any browser origin to send requests to `127.0.0.1:8080` |
| **Brute-force login / DoS** | `/api/v1/auth/login`, `/api/v1/analytics/montecarlo` | 600k PBKDF2 (~100 ms/attempt) naturally throttles login; Monte Carlo bounded to 10,000 sims | No per-IP rate limiting or account lockout counter; unauthenticated `GET` routes unthrottled |
| **Secret leakage in repo/logs** | `.env`, `start-marketsim.ps1`, `angelone_live_connection.cpp` | Process-scoped env loading; no secret printing in startup script | Local `.env` file on disk is plaintext; relies on OS file permissions |
| **Simulated data masquerading as LIVE** | `market_handler.h`, `orders_handler.h`, frontend | `POST /api/v1/market/tick` blocked in `LIVE` mode; `has_live_quote` flags missing ticks | None in `LIVE` mode; `SYNTHETIC` mode intentionally uses simulated prices |

---

## 3. Security Recommendations (Not Yet Implemented)

1. **Restrict CORS Origin**: Replace `Access-Control-Allow-Origin: *` in `backend/server_main.cpp` with an explicit allowlist (e.g., `http://localhost:5173`) configurable via environment variable.
2. **Add Login Rate Limiting**: Track failed `/api/v1/auth/login` attempts with exponential backoff or temporary lockout.
3. **WebSocket Authentication**: Require a valid session token (or short-lived ticket) on `/ws/quotes` if MarketSim is ever exposed beyond `127.0.0.1`.
4. **TLS Reverse Proxy**: Front `marketsim_backend` with Caddy/Nginx TLS if deployed outside localhost.
5. **DPAPI / Windows Credential Manager**: Encrypt `.env` secrets at rest using Windows DPAPI instead of plaintext `.env`.
