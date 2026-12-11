// =====================================================================
//  store.hpp — PostgreSQL write-through persistence for the C++ core.
//
//  The in-memory graph/hash/trie/BST/heap state is authoritative at
//  runtime (that is the assignment's subject); PostgreSQL keeps users,
//  friendships, posts, likes, comments and sessions durable across
//  restarts. If DATABASE_URL is absent the core runs fully in memory and
//  says so through /api/v1/meta, so the site is never a mock.
// =====================================================================
#pragma once

#include "prelude.hpp"

#include <cstdio>
#include <string>

#include <libpq-fe.h>

namespace data {

class Store {
public:
    ~Store() { disconnect(); }

    bool connect(const std::string& dsn) {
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

    bool on() const { return conn != nullptr; }

    void disconnect() {
        if (conn) {
            PQfinish(conn);
            conn = nullptr;
        }
    }

    const std::string& error() const { return lastError; }

    // --- parameterised statement ------------------------------------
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

    struct Row {
        DynamicArray<std::string> cells;
    };

    // Executes and returns rows (ownership passes to the caller).
    DynamicArray<Row*>* query(const std::string& sql, Params& p, int cols) {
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

    // Executes a statement, returns the first column of the first row as
    // an integer (INSERT ... RETURNING id), or -1.
    int insertReturningId(const std::string& sql, Params& p) {
        DynamicArray<Row*>* rows = query(sql, p, 1);
        int id = -1;
        if (rows->size() > 0) id = atoi((*rows)[0]->cells[0].c_str());
        freeRows(rows);
        return id;
    }

    bool run(const std::string& sql) {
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

    static void freeRows(DynamicArray<Row*>* rows) {
        if (!rows) return;
        for (int i = 0; i < rows->size(); i++) delete (*rows)[i];
        delete rows;
    }

    bool ensureSchema() {
        if (!conn) return false;
        const char* stmts[] = {
            "CREATE TABLE IF NOT EXISTS sn_users ("
            " id SERIAL PRIMARY KEY, handle TEXT UNIQUE NOT NULL, name TEXT NOT NULL,"
            " bio TEXT NOT NULL DEFAULT '', pw_hash TEXT NOT NULL, pw_salt TEXT NOT NULL,"
            " hue INTEGER NOT NULL DEFAULT 0, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_friends ("
            " a INTEGER NOT NULL, b INTEGER NOT NULL, created_at BIGINT NOT NULL,"
            " PRIMARY KEY (a, b))",

            "CREATE TABLE IF NOT EXISTS sn_posts ("
            " id SERIAL PRIMARY KEY, author INTEGER NOT NULL, content TEXT NOT NULL,"
            " created_at BIGINT NOT NULL, edited_at BIGINT NOT NULL DEFAULT 0)",

            "CREATE TABLE IF NOT EXISTS sn_likes ("
            " post INTEGER NOT NULL, uid INTEGER NOT NULL, created_at BIGINT NOT NULL,"
            " PRIMARY KEY (post, uid))",

            "CREATE TABLE IF NOT EXISTS sn_comments ("
            " id SERIAL PRIMARY KEY, post INTEGER NOT NULL, uid INTEGER NOT NULL,"
            " text TEXT NOT NULL, created_at BIGINT NOT NULL)",

            "CREATE TABLE IF NOT EXISTS sn_sessions ("
            " token TEXT PRIMARY KEY, uid INTEGER NOT NULL, created_at BIGINT NOT NULL)",

            "CREATE INDEX IF NOT EXISTS sn_posts_author_idx ON sn_posts(author)",
            "CREATE INDEX IF NOT EXISTS sn_comments_post_idx ON sn_comments(post)",
            "CREATE INDEX IF NOT EXISTS sn_likes_post_idx ON sn_likes(post)",
            "CREATE INDEX IF NOT EXISTS sn_friends_b_idx ON sn_friends(b)",
        };
        bool ok = true;
        for (size_t i = 0; i < sizeof(stmts) / sizeof(stmts[0]); i++) ok = run(stmts[i]) && ok;
        return ok;
    }

private:
    PGconn* conn = nullptr;
    std::string lastError;
};

}  // namespace data
