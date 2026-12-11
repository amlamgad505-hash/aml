// =====================================================================
//  store.hpp — the persistence layer of the SOCIALY C++ core.
//
//  Two real SQL engines implement one interface (data::Db):
//
//    SqliteStore — embedded, always available. The default. Creates
//                  <SOCIALY_DB> (default data/socialy.db), WAL journal,
//                  foreign keys on. Data survives process restarts.
//    Store       — PostgreSQL, used when DATABASE_URL is set (Supabase,
//                  Neon, RDS, local postgres). Survives redeploys.
//
//  The in-memory graph / hash table / trie / BST / heap remain the
//  authoritative runtime model (that is the assignment's subject); the
//  database is the durable record every mutation is written through to
//  and every boot is replayed from. No feature is faked in either layer.
// =====================================================================
#pragma once

#include "prelude.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <libpq-fe.h>
#include <sqlite3.h>

namespace data {

struct Row {
    DynamicArray<std::string> cells;
};

// Positional parameters, added in $1..$N order.
struct Params {
    DynamicArray<std::string> vals;
    DynamicArray<bool> nulls;

    Params& add(const std::string& v) {
        vals.push_back(v);
        nulls.push_back(false);
        return *this;
    }
    Params& add(int v) { return add(std::to_string(v)); }
    Params& add(long long v) { return add(std::to_string(v)); }
    Params& addNull() {
        vals.push_back(std::string());
        nulls.push_back(true);
        return *this;
    }
};

// ---------------------------------------------------------------------
//  Backend interface
// ---------------------------------------------------------------------
class Db {
public:
    virtual ~Db() {}
    virtual bool connect(const std::string& dsn) = 0;
    virtual bool on() const = 0;
    virtual const std::string& error() const = 0;
    virtual DynamicArray<Row*>* query(const std::string& sql, Params& p, int cols) = 0;
    virtual int insertReturningId(const std::string& sql, Params& p) = 0;
    virtual bool run(const std::string& sql) = 0;
    virtual bool ensureSchema() = 0;
    virtual std::string kind() const = 0;

    static void freeRows(DynamicArray<Row*>* rows) {
        if (!rows) return;
        for (int i = 0; i < rows->size(); i++) delete (*rows)[i];
        delete rows;
    }
};

// =====================================================================
//  PostgreSQL backend
// =====================================================================
class Store : public Db {
public:
    using Params = data::Params;
    using Row = data::Row;

    ~Store() override { disconnect(); }

    bool connect(const std::string& dsn) override {
        disconnect();
        std::string full = dsn;
        if (full.find("connect_timeout") == std::string::npos) {
            full += (full.find('?') == std::string::npos ? "?" : "&");
            full += "connect_timeout=10";
        }
        conn = PQconnectdb(full.c_str());
        if (!conn || PQstatus(conn) != CONNECTION_OK) {
            lastError = conn ? PQerrorMessage(conn) : "PQconnectdb failed";
            fprintf(stderr, "[core] postgres connect failed: %s\n", lastError.c_str());
            disconnect();
            return false;
        }
        PQsetClientEncoding(conn, "UTF8");
        return true;
    }

    bool on() const override { return conn != nullptr; }
    std::string kind() const override { return "postgres"; }
    const std::string& error() const override { return lastError; }

    void disconnect() {
        if (conn) {
            PQfinish(conn);
            conn = nullptr;
        }
    }

    DynamicArray<Row*>* query(const std::string& sql, Params& p, int cols) override {
        DynamicArray<Row*>* rows = new DynamicArray<Row*>();
        if (!conn) return rows;

        int n = p.vals.size();
        const char** values = new const char*[n > 0 ? n : 1];
        for (int i = 0; i < n; i++) values[i] = p.nulls[i] ? nullptr : p.vals[i].c_str();

        PGresult* r = PQexecParams(conn, sql.c_str(), n, nullptr, values, nullptr, nullptr, 0);
        delete[] values;

        if (!r || (PQresultStatus(r) != PGRES_TUPLES_OK && PQresultStatus(r) != PGRES_COMMAND_OK)) {
            lastError = r ? PQerrorMessage(conn) : "PQexecParams failed";
            fprintf(stderr, "[core] query failed: %s\n  sql: %s\n", lastError.c_str(), sql.c_str());
            if (r) PQclear(r);
            return rows;
        }

        int nrows = PQntuples(r);
        for (int i = 0; i < nrows; i++) {
            Row* row = new Row();
            for (int c = 0; c < cols; c++) {
                if (PQgetisnull(r, i, c))
                    row->cells.push_back(std::string());
                else
                    row->cells.push_back(std::string(PQgetvalue(r, i, c)));
            }
            rows->push_back(row);
        }
        PQclear(r);
        return rows;
    }

    int insertReturningId(const std::string& sql, Params& p) override {
        DynamicArray<Row*>* rows = query(sql, p, 1);
        int id = -1;
        if (rows->size() > 0) id = atoi((*rows)[0]->cells[0].c_str());
        freeRows(rows);
        return id;
    }

    bool run(const std::string& sql) override {
        if (!conn) return false;
        PGresult* r = PQexec(conn, sql.c_str());
        bool ok = r && (PQresultStatus(r) == PGRES_COMMAND_OK || PQresultStatus(r) == PGRES_TUPLES_OK);
        if (!ok) {
            lastError = r ? PQerrorMessage(conn) : "PQexec failed";
            fprintf(stderr, "[core] exec failed: %s\n  sql: %s\n", lastError.c_str(), sql.c_str());
        }
        if (r) PQclear(r);
        return ok;
    }

    bool ensureSchema() override {
        if (!conn) return false;
        const char* stmts[] = {
            "CREATE TABLE IF NOT EXISTS sn_users ("
            " id SERIAL PRIMARY KEY, handle TEXT UNIQUE NOT NULL, name TEXT NOT NULL,"
            " bio TEXT NOT NULL DEFAULT '', pw_hash TEXT NOT NULL, pw_salt TEXT NOT NULL,"
            " hue INTEGER NOT NULL DEFAULT 0, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_friends ("
            " a INTEGER NOT NULL, b INTEGER NOT NULL, created_at BIGINT NOT NULL,"
            " PRIMARY KEY (a, b))",

            "CREATE TABLE IF NOT EXISTS sn_requests ("
            " id SERIAL PRIMARY KEY, from_uid INTEGER NOT NULL, to_uid INTEGER NOT NULL,"
            " status INTEGER NOT NULL DEFAULT 0, created_at BIGINT NOT NULL,"
            " UNIQUE (from_uid, to_uid))",

            "CREATE TABLE IF NOT EXISTS sn_posts ("
            " id SERIAL PRIMARY KEY, author INTEGER NOT NULL, content TEXT NOT NULL,"
            " created_at BIGINT NOT NULL, edited_at BIGINT NOT NULL DEFAULT 0,"
            " image_media INTEGER NOT NULL DEFAULT 0, deleted INTEGER NOT NULL DEFAULT 0)",

            "CREATE TABLE IF NOT EXISTS sn_likes ("
            " post INTEGER NOT NULL, uid INTEGER NOT NULL, created_at BIGINT NOT NULL,"
            " PRIMARY KEY (post, uid))",

            "CREATE TABLE IF NOT EXISTS sn_comments ("
            " id SERIAL PRIMARY KEY, post INTEGER NOT NULL, uid INTEGER NOT NULL,"
            " text TEXT NOT NULL, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_sessions ("
            " token TEXT PRIMARY KEY, uid INTEGER NOT NULL, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_media ("
            " id SERIAL PRIMARY KEY, owner INTEGER NOT NULL, mime TEXT NOT NULL,"
            " data TEXT NOT NULL, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_notes ("
            " id SERIAL PRIMARY KEY, uid INTEGER NOT NULL, type INTEGER NOT NULL,"
            " actor INTEGER NOT NULL, post INTEGER NOT NULL DEFAULT 0,"
            " text TEXT NOT NULL, created_at BIGINT NOT NULL)",

            // columns added by later revisions of the schema
            "ALTER TABLE sn_users ADD COLUMN IF NOT EXISTS email TEXT NOT NULL DEFAULT ''",
            "ALTER TABLE sn_users ADD COLUMN IF NOT EXISTS avatar_media INTEGER NOT NULL DEFAULT 0",
            "ALTER TABLE sn_users ADD COLUMN IF NOT EXISTS cover_media INTEGER NOT NULL DEFAULT 0",

            "CREATE INDEX IF NOT EXISTS sn_posts_author_idx ON sn_posts(author)",
            "CREATE INDEX IF NOT EXISTS sn_comments_post_idx ON sn_comments(post)",
            "CREATE INDEX IF NOT EXISTS sn_likes_post_idx ON sn_likes(post)",
            "CREATE INDEX IF NOT EXISTS sn_friends_b_idx ON sn_friends(b)",
            "CREATE INDEX IF NOT EXISTS sn_requests_to_idx ON sn_requests(to_uid)",
            "CREATE INDEX IF NOT EXISTS sn_notes_uid_idx ON sn_notes(uid)",
            "CREATE UNIQUE INDEX IF NOT EXISTS sn_users_email_idx ON sn_users(lower(email)) WHERE email <> ''",
        };
        bool ok = true;
        for (size_t i = 0; i < sizeof(stmts) / sizeof(stmts[0]); i++) ok = run(stmts[i]) && ok;
        return ok;
    }

private:
    PGconn* conn = nullptr;
    std::string lastError;
};

// =====================================================================
//  SQLite backend
//
//  Accepts the same $-parameterised SQL the service layer already uses,
//  translating $N into positional ? bindings. Values travel as text
//  (SQLite is dynamically typed), media as base64 TEXT so one schema
//  definition works for both engines.
// =====================================================================
class SqliteStore : public Db {
public:
    using Params = data::Params;
    using Row = data::Row;

    ~SqliteStore() override { close(); }

    bool connect(const std::string& path) override {
        close();
        int rc = sqlite3_open_v2(path.c_str(), &db,
                                 SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                 nullptr);
        if (rc != SQLITE_OK) {
            lastError = db ? sqlite3_errmsg(db) : "sqlite3_open_v2 failed";
            fprintf(stderr, "[core] sqlite open failed (%s): %s\n", path.c_str(), lastError.c_str());
            close();
            return false;
        }
        sqlite3_busy_timeout(db, 4000);
        run("PRAGMA journal_mode=WAL");
        run("PRAGMA synchronous=NORMAL");
        run("PRAGMA foreign_keys=ON");
        path_ = path;
        return true;
    }

    bool on() const override { return db != nullptr; }
    std::string kind() const override { return "sqlite"; }
    const std::string& error() const override { return lastError; }

    void close() {
        if (db) {
            sqlite3_close(db);
            db = nullptr;
        }
    }

    bool run(const std::string& sql) override {
        if (!db) return false;
        char* msg = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &msg) != SQLITE_OK) {
            lastError = msg ? msg : "sqlite exec failed";
            fprintf(stderr, "[core] sqlite exec failed: %s\n  sql: %s\n", lastError.c_str(), sql.c_str());
            if (msg) sqlite3_free(msg);
            return false;
        }
        if (msg) sqlite3_free(msg);
        return true;
    }

    DynamicArray<Row*>* query(const std::string& sql, Params& p, int cols) override {
        DynamicArray<Row*>* rows = new DynamicArray<Row*>();
        if (!db) return rows;
        sqlite3_stmt* st = prepare(sql, p);
        if (!st) return rows;
        while (sqlite3_step(st) == SQLITE_ROW) {
            Row* row = new Row();
            for (int c = 0; c < cols; c++) {
                const unsigned char* txt = sqlite3_column_text(st, c);
                row->cells.push_back(txt ? std::string((const char*)txt) : std::string());
            }
            rows->push_back(row);
        }
        sqlite3_finalize(st);
        return rows;
    }

    int insertReturningId(const std::string& sql, Params& p) override {
        if (!db) return -1;
        std::string q = sql;
        bool wantsId = q.find("RETURNING") != std::string::npos;
        sqlite3_stmt* st = prepare(sql, p);
        if (!st) return -1;
        int id = -1;
        if (sqlite3_step(st) == SQLITE_ROW) {
            id = sqlite3_column_int(st, 0);
        } else if (wantsId && sqlite3_libversion_number() < 3035000) {
            // Very old SQLite cannot RETURNING; fall back to the rowid.
            id = (int)sqlite3_last_insert_rowid(db);
        }
        sqlite3_finalize(st);
        return id;
    }

    bool ensureSchema() override {
        if (!db) return false;
        const char* stmts[] = {
            "CREATE TABLE IF NOT EXISTS sn_users ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, handle TEXT UNIQUE NOT NULL,"
            " name TEXT NOT NULL, bio TEXT NOT NULL DEFAULT '', pw_hash TEXT NOT NULL,"
            " pw_salt TEXT NOT NULL, hue INTEGER NOT NULL DEFAULT 0, created_at INTEGER NOT NULL,"
            " email TEXT NOT NULL DEFAULT '', avatar_media INTEGER NOT NULL DEFAULT 0,"
            " cover_media INTEGER NOT NULL DEFAULT 0)",

            "CREATE TABLE IF NOT EXISTS sn_friends ("
            " a INTEGER NOT NULL, b INTEGER NOT NULL, created_at INTEGER NOT NULL,"
            " PRIMARY KEY (a, b))",

            "CREATE TABLE IF NOT EXISTS sn_requests ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, from_uid INTEGER NOT NULL,"
            " to_uid INTEGER NOT NULL, status INTEGER NOT NULL DEFAULT 0,"
            " created_at INTEGER NOT NULL, UNIQUE (from_uid, to_uid))",

            "CREATE TABLE IF NOT EXISTS sn_posts ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, author INTEGER NOT NULL,"
            " content TEXT NOT NULL, created_at INTEGER NOT NULL,"
            " edited_at INTEGER NOT NULL DEFAULT 0, image_media INTEGER NOT NULL DEFAULT 0,"
            " deleted INTEGER NOT NULL DEFAULT 0)",

            "CREATE TABLE IF NOT EXISTS sn_likes ("
            " post INTEGER NOT NULL, uid INTEGER NOT NULL, created_at INTEGER NOT NULL,"
            " PRIMARY KEY (post, uid))",

            "CREATE TABLE IF NOT EXISTS sn_comments ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, post INTEGER NOT NULL,"
            " uid INTEGER NOT NULL, text TEXT NOT NULL, created_at INTEGER NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_sessions ("
            " token TEXT PRIMARY KEY, uid INTEGER NOT NULL, created_at INTEGER NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_media ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, owner INTEGER NOT NULL,"
            " mime TEXT NOT NULL, data TEXT NOT NULL, created_at INTEGER NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_notes ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT, uid INTEGER NOT NULL,"
            " type INTEGER NOT NULL, actor INTEGER NOT NULL, post INTEGER NOT NULL DEFAULT 0,"
            " text TEXT NOT NULL, created_at INTEGER NOT NULL)",

            "CREATE INDEX IF NOT EXISTS sn_posts_author_idx ON sn_posts(author)",
            "CREATE INDEX IF NOT EXISTS sn_comments_post_idx ON sn_comments(post)",
            "CREATE INDEX IF NOT EXISTS sn_likes_post_idx ON sn_likes(post)",
            "CREATE INDEX IF NOT EXISTS sn_friends_b_idx ON sn_friends(b)",
            "CREATE INDEX IF NOT EXISTS sn_requests_to_idx ON sn_requests(to_uid)",
            "CREATE INDEX IF NOT EXISTS sn_notes_uid_idx ON sn_notes(uid)",
        };
        bool ok = true;
        for (size_t i = 0; i < sizeof(stmts) / sizeof(stmts[0]); i++) ok = run(stmts[i]) && ok;

        // Columns added after the first release: ALTER is idempotent-ish here.
        addColumnIfMissing("sn_users", "email", "TEXT NOT NULL DEFAULT ''");
        addColumnIfMissing("sn_users", "avatar_media", "INTEGER NOT NULL DEFAULT 0");
        addColumnIfMissing("sn_users", "cover_media", "INTEGER NOT NULL DEFAULT 0");
        addColumnIfMissing("sn_posts", "image_media", "INTEGER NOT NULL DEFAULT 0");
        addColumnIfMissing("sn_posts", "deleted", "INTEGER NOT NULL DEFAULT 0");
        return ok;
    }

private:
    void addColumnIfMissing(const std::string& table, const std::string& col, const std::string& decl) {
        if (!db) return;
        std::string probe = "SELECT " + col + " FROM " + table + " LIMIT 1";
        char* msg = nullptr;
        bool exists = sqlite3_exec(db, probe.c_str(), nullptr, nullptr, &msg) == SQLITE_OK;
        if (msg) sqlite3_free(msg);
        if (!exists) run("ALTER TABLE " + table + " ADD COLUMN " + col + " " + decl);
    }

    // Rewrites $1..$N into ? and binds the matching parameter values.
    sqlite3_stmt* prepare(const std::string& sql, Params& p) {
        std::string q;
        DynamicArray<int> order;
        for (size_t i = 0; i < sql.size(); i++) {
            if (sql[i] == '$' && i + 1 < sql.size() && sql[i + 1] >= '1' && sql[i + 1] <= '9') {
                int num = 0;
                size_t j = i + 1;
                while (j < sql.size() && sql[j] >= '0' && sql[j] <= '9') {
                    num = num * 10 + (sql[j] - '0');
                    j++;
                }
                order.push_back(num);
                q += '?';
                i = j - 1;
            } else {
                q += sql[i];
            }
        }

        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db, q.c_str(), -1, &st, nullptr) != SQLITE_OK) {
            lastError = sqlite3_errmsg(db);
            fprintf(stderr, "[core] sqlite prepare failed: %s\n  sql: %s\n", lastError.c_str(), q.c_str());
            return nullptr;
        }
        for (int k = 0; k < order.size(); k++) {
            int idx = order[k] - 1;
            if (idx < 0 || idx >= p.vals.size()) continue;
            if (p.nulls[idx])
                sqlite3_bind_null(st, k + 1);
            else
                sqlite3_bind_text(st, k + 1, p.vals[idx].c_str(), (int)p.vals[idx].size(),
                                  SQLITE_TRANSIENT);
        }
        return st;
    }

    sqlite3* db = nullptr;
    std::string path_;
    std::string lastError;
};

}  // namespace data
