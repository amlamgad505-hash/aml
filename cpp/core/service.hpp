// =====================================================================
//  service.hpp — SocialyService: the web re-host of the original console
//  SocialNetwork class.
//
//  The original SocialNetwork (cpp/original/social_network_ds.cpp) is a
//  cout-coupled console facade: every operation prints and several take
//  std::string usernames. It cannot be reused verbatim behind HTTP, so it
//  is re-hosted here as a value-returning service. Critically, the DATA
//  STRUCTURES it was built on are the original classes, unmodified:
//
//    DynamicArray  -> users / posts / params / heap storage
//    LinkedList    -> friendships (graph adjacency), likes, comments, posts
//    Stack         -> per-user undo history (LIFO)
//    Queue         -> BFS frontier, per-user notification inbox (FIFO)
//    HashTable     -> handle->id, id->array-index, session token->user
//    MaxHeap       -> feed, trending, popular, suggestions
//    BST           -> alphabetical member directory
//    Trie          -> username autocomplete
//    Graph         -> friendship edges (adjacency lists)
//    BFS / DFS     -> degrees of separation / connected components
//    BubbleSort    -> member + post leaderboards (runs the original code)
//    LinearSearch  -> user + post search (comparison-counted)
// =====================================================================
#pragma once

#include "prelude.hpp"
#include "http.hpp"
#include "json.hpp"
#include "store.hpp"
#include "util.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>
#include <string>

namespace socialy {

using jsonlite::JBuilder;

// ---------------------------------------------------------------------
// Domain records
// ---------------------------------------------------------------------
struct WebComment {
    int id = 0;
    int user = 0;
    std::string text;
    long long at = 0;
    WebComment() {}
};

struct WebPost {
    int id = 0;
    int author = 0;
    std::string content;
    long long at = 0;
    long long edited = 0;
    int image = 0;  // sn_media id
    bool deleted = false;
    LinkedList<int> likes;
    LinkedList<WebComment> comments;
    WebPost() {}
};

struct WebUser {
    int id = 0;
    std::string handle;
    std::string name;
    std::string bio;
    std::string email;
    int avatar = 0;  // sn_media id
    int cover = 0;   // sn_media id
    std::string pwHash;
    std::string pwSalt;
    int hue = 0;
    long long at = 0;
    LinkedList<int> friends;  // graph adjacency list
    LinkedList<int> posts;    // post ids, newest first
    WebUser() {}
};

// Undo journal entry (Stack element)
struct WebAction {
    int type = 0;
    int a = 0;
    int b = 0;
    int c = 0;
    std::string s;
    WebAction() {}
};

// Notification (Queue element)
struct WebNote {
    int id = 0;
    int type = 0;  // 1 friend, 2 like, 3 comment, 4 friend request
    int actor = 0;
    int post = 0;
    std::string text;
    long long at = 0;
    WebNote() {}
};

// Friend request row (sn_requests). status: 0 pending, 1 accepted, 2 rejected
struct WebRequest {
    int id = 0;
    int from = 0;
    int to = 0;
    long long at = 0;
    WebRequest() {}
};

struct UndoBucket {
    int uid = 0;
    Stack<WebAction>* st = nullptr;
    UndoBucket() {}
};

struct NoteBucket {
    int uid = 0;
    Queue<WebNote>* q = nullptr;
    NoteBucket() {}
};

// ---------------------------------------------------------------------
// Small utilities
// ---------------------------------------------------------------------
inline long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

inline std::string toHex(const unsigned char* data, size_t n) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; i++) {
        out += digits[(data[i] >> 4) & 0xF];
        out += digits[data[i] & 0xF];
    }
    return out;
}

// Captures whatever the ORIGINAL structures print to cout (Trie::collect,
// BST::printSorted, SocialNetwork::bubbleSort instrumentation) so their
// real console output can be surfaced in the web UI.
template <typename F>
inline std::string captureCout(F fn) {
    std::ostringstream cap;
    std::streambuf* old = std::cout.rdbuf(cap.rdbuf());
    fn();
    std::cout.rdbuf(old);
    return cap.str();
}

inline void splitLines(const std::string& text, DynamicArray<std::string>& out) {
    std::string cur;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\n') {
            std::string t = web::trimCopy(cur);
            if (!t.empty()) out.push_back(t);
            cur.clear();
        } else {
            cur += text[i];
        }
    }
    std::string t = web::trimCopy(cur);
    if (!t.empty()) out.push_back(t);
}

// ---------------------------------------------------------------------
// SocialyService
// ---------------------------------------------------------------------
class SocialyService {
public:
    explicit SocialyService(data::Db* s) : store(s) {}
    ~SocialyService() { clear(); }

    // ================= persistence ==================================
    // Call exactly once, on a freshly constructed service.
    void load() {
        if (!store || !store->on()) {
            storage = "memory";
            fprintf(stderr, "[core] storage: in-memory (set DATABASE_URL to persist)\n");
            return;
        }
        if (!store->ensureSchema()) {
            storage = "memory";
            fprintf(stderr, "[core] storage: schema init failed, running in-memory\n");
            return;
        }
        storage = store->kind();

        data::Store::Params p;
        DynamicArray<data::Store::Row*>* rows = store->query(
            "SELECT id, handle, name, bio, pw_hash, pw_salt, hue, created_at, email, avatar_media, cover_media "
            "FROM sn_users ORDER BY id",
            p, 11);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            WebUser* u = new WebUser();
            u->id = atoi(r->cells[0].c_str());
            u->handle = r->cells[1];
            u->name = r->cells[2];
            u->bio = r->cells[3];
            u->pwHash = r->cells[4];
            u->pwSalt = r->cells[5];
            u->hue = atoi(r->cells[6].c_str());
            u->at = atoll(r->cells[7].c_str());
            u->email = r->cells[8];
            u->avatar = atoi(r->cells[9].c_str());
            u->cover = atoi(r->cells[10].c_str());
            users.push_back(u);
            userIndex.put(std::to_string(u->id), users.size() - 1);
            handleIndex.put(u->handle, u->id);
            handleTrie.insert(u->handle);
            handleBst.insert(u->handle);
            if (u->id >= nextUserId) nextUserId = u->id + 1;
        }
        data::Store::freeRows(rows);

        data::Store::Params pf;
        rows = store->query("SELECT a, b FROM sn_friends", pf, 2);
        for (int i = 0; i < rows->size(); i++) {
            int a = atoi((*rows)[i]->cells[0].c_str());
            int b = atoi((*rows)[i]->cells[1].c_str());
            if (userById(a) && userById(b) && !userById(a)->friends.contains(b)) {
                userById(a)->friends.push_back(b);
                userById(b)->friends.push_back(a);
            }
        }
        data::Store::freeRows(rows);

        data::Store::Params pp;
        rows = store->query(
            "SELECT id, author, content, created_at, edited_at, image_media, deleted "
            "FROM sn_posts ORDER BY id",
            pp, 7);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            WebPost* po = new WebPost();
            po->id = atoi(r->cells[0].c_str());
            po->author = atoi(r->cells[1].c_str());
            po->content = r->cells[2];
            po->at = atoll(r->cells[3].c_str());
            po->edited = atoll(r->cells[4].c_str());
            po->image = atoi(r->cells[5].c_str());
            po->deleted = atoi(r->cells[6].c_str()) != 0;
            posts.push_back(po);
            postIndex.put(std::to_string(po->id), posts.size() - 1);
            if (po->id >= nextPostId) nextPostId = po->id + 1;
            WebUser* au = userById(po->author);
            if (au && !po->deleted) au->posts.push_front(po->id);  // ascending insert => newest first
        }
        data::Store::freeRows(rows);

        data::Store::Params pl;
        rows = store->query("SELECT post, uid FROM sn_likes ORDER BY created_at", pl, 2);
        for (int i = 0; i < rows->size(); i++) {
            WebPost* po = postById(atoi((*rows)[i]->cells[0].c_str()));
            int uid = atoi((*rows)[i]->cells[1].c_str());
            if (po && !po->likes.contains(uid)) po->likes.push_back(uid);
        }
        data::Store::freeRows(rows);

        data::Store::Params pc;
        data::Store::Params ps;
        data::Store::Params pr;
        data::Store::Params pn;
        rows = store->query("SELECT id, post, uid, text, created_at FROM sn_comments ORDER BY id", pc, 5);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            WebPost* po = postById(atoi(r->cells[1].c_str()));
            WebComment c;
            c.id = atoi(r->cells[0].c_str());
            c.user = atoi(r->cells[2].c_str());
            c.text = r->cells[3];
            c.at = atoll(r->cells[4].c_str());
            if (po) po->comments.push_back(c);
            if (c.id >= nextCommentId) nextCommentId = c.id + 1;
        }
        data::Store::freeRows(rows);

        // Sessions, pending friend requests and unread notifications live in the
        // database too, so a restart keeps people signed in and keeps requests.
        rows = store->query("SELECT token, uid FROM sn_sessions", ps, 2);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            int uid = atoi(r->cells[1].c_str());
            if (userById(uid)) sessions.put(r->cells[0], uid);
        }
        data::Store::freeRows(rows);

        rows = store->query(
            "SELECT id, from_uid, to_uid, created_at FROM sn_requests WHERE status=0 ORDER BY id",
            pr, 4);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            WebRequest* q = new WebRequest();
            q->id = atoi(r->cells[0].c_str());
            q->from = atoi(r->cells[1].c_str());
            q->to = atoi(r->cells[2].c_str());
            q->at = atoll(r->cells[3].c_str());
            if (!userById(q->from) || !userById(q->to)) {
                delete q;
                continue;
            }
            requests.push_back(q);
            requestIndex.put(std::to_string(q->id), requests.size() - 1);
            if (q->id >= nextRequestId) nextRequestId = q->id + 1;
        }
        data::Store::freeRows(rows);

        rows = store->query(
            "SELECT id, uid, type, actor, post, text, created_at FROM sn_notes ORDER BY id",
            pn, 7);
        for (int i = 0; i < rows->size(); i++) {
            data::Store::Row* r = (*rows)[i];
            int uid = atoi(r->cells[1].c_str());
            if (!userById(uid)) continue;
            WebNote n;
            n.id = atoi(r->cells[0].c_str());
            n.type = atoi(r->cells[2].c_str());
            n.actor = atoi(r->cells[3].c_str());
            n.post = atoi(r->cells[4].c_str());
            n.text = r->cells[5];
            n.at = atoll(r->cells[6].c_str());
            noteBucket(uid)->q->enqueue(n);
        }
        data::Store::freeRows(rows);

        fprintf(stderr, "[core] storage: %s — %d users, %d posts, %d pending requests\n",
                storage.c_str(), users.size(), posts.size(), requests.size());
    }

    // Frees owned records. The original DynamicArray/HashTable/Trie/BST
    // deliberately delete their copy constructors and expose no clear(),
    // so we pop elements and never reassign the containers themselves.
    void clear() {
        for (int i = 0; i < users.size(); i++) delete users[i];
        while (!users.empty()) users.pop_back();
        for (int i = 0; i < posts.size(); i++) delete posts[i];
        while (!posts.empty()) posts.pop_back();
        for (int i = 0; i < undoBuckets.size(); i++) {
            delete undoBuckets[i]->st;
            delete undoBuckets[i];
        }
        while (!undoBuckets.empty()) undoBuckets.pop_back();
        for (int i = 0; i < noteBuckets.size(); i++) {
            delete noteBuckets[i]->q;
            delete noteBuckets[i];
        }
        while (!noteBuckets.empty()) noteBuckets.pop_back();
        for (int i = 0; i < requests.size(); i++) delete requests[i];
        while (!requests.empty()) requests.pop_back();
        nextUserId = 1;
        nextPostId = 1;
        nextCommentId = 1;
        nextRequestId = 1;
    }

    const std::string& storageMode() const { return storage; }

    // ================= lookups ======================================
    WebUser* userById(int id) {
        if (id <= 0) return nullptr;
        int idx = userIndex.get(std::to_string(id));
        if (idx < 0 || idx >= users.size()) return nullptr;
        return users[idx];
    }

    WebUser* userByHandle(const std::string& handle) {
        std::string h = web::lowerAscii(handle);
        int id = handleIndex.get(h);
        if (id < 0) return nullptr;
        return userById(id);
    }

    WebPost* postById(int id) {
        if (id <= 0) return nullptr;
        int idx = postIndex.get(std::to_string(id));
        if (idx < 0 || idx >= posts.size()) return nullptr;
        WebPost* p = posts[idx];
        return p->deleted ? nullptr : p;
    }

    // ================= auth =========================================
    static std::string hashPassword(const std::string& pw, const std::string& salt) {
        unsigned char out[32];
        PKCS5_PBKDF2_HMAC(pw.c_str(), (int)pw.size(),
                          (const unsigned char*)salt.data(), (int)salt.size(),
                          120000, EVP_sha256(), 32, out);
        return toHex(out, 32);
    }

    static std::string randomHex(size_t bytes) {
        unsigned char buf[64];
        if (bytes > sizeof buf) bytes = sizeof buf;
        if (RAND_bytes(buf, (int)bytes) != 1) {
            for (size_t i = 0; i < bytes; i++) buf[i] = (unsigned char)(rand() & 0xFF);
        }
        return toHex(buf, bytes);
    }

    int sessionUser(web::Request& req) {
        std::string token = req.cookie("socialy_session");
        if (token.empty()) return 0;
        int uid = sessions.get(token);
        if (uid > 0 && userById(uid)) return uid;
        // Not in this process's HashTable (e.g. after a restart): ask the database.
        if (store && store->on()) {
            data::Store::Params p;
            p.add(token);
            DynamicArray<data::Store::Row*>* rows =
                store->query("SELECT uid FROM sn_sessions WHERE token=$1", p, 1);
            int found = rows->size() > 0 ? atoi((*rows)[0]->cells[0].c_str()) : 0;
            data::Store::freeRows(rows);
            if (found > 0 && userById(found)) {
                sessions.put(token, found);
                return found;
            }
        }
        return 0;
    }

    int requireUser(web::Request& req) {
        int uid = sessionUser(req);
        if (!uid) throw web::ApiError(401, "Please sign in to continue.");
        return uid;
    }

    std::string startSession(int uid, web::Response& res) {
        std::string token = randomHex(32);
        sessions.put(token, uid);
        if (store && store->on()) {
            data::Store::Params p;
            p.add(token).add(uid).add(nowMs());
            store->run("DELETE FROM sn_sessions WHERE token = '" + token + "'");
            store->insertReturningId(
                "INSERT INTO sn_sessions (token, uid, created_at) VALUES ($1,$2,$3)", p);
        }
        res.setCookie = "socialy_session=" + token + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=2592000";
        return token;
    }

    void endSession(web::Request& req, web::Response& res) {
        std::string token = req.cookie("socialy_session");
        if (!token.empty()) {
            sessions.put(token, -1);  // HashTable has no remove(): revoke with a sentinel
            if (store && store->on()) {
                data::Store::Params p;
                p.add(token);
                store->insertReturningId("DELETE FROM sn_sessions WHERE token = $1", p);
            }
        }
        res.setCookie = "socialy_session=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0";
    }

    // ================= validation ===================================
    static void validateHandle(const std::string& handle) {
        if (handle.size() < 3 || handle.size() > 20)
            throw web::ApiError(422, "Username must be 3-20 characters.", "handle");
        for (size_t i = 0; i < handle.size(); i++) {
            char c = handle[i];
            bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
            if (!ok) throw web::ApiError(422, "Use lowercase letters, numbers, _ or . only.", "handle");
        }
        if (handle[0] == '.' || handle[handle.size() - 1] == '.')
            throw web::ApiError(422, "Username cannot start or end with a dot.", "handle");
    }

    static std::string validatePassword(const std::string& pw) {
        if (pw.size() < 8) throw web::ApiError(422, "Password must be at least 8 characters.", "password");
        if (pw.size() > 128) throw web::ApiError(422, "Password is too long.", "password");
        return pw;
    }

    static std::string validateContent(const std::string& raw, size_t maxLen) {
        std::string c = web::trimCopy(raw);
        if (c.empty()) throw web::ApiError(422, "Write something first.", "content");
        if (c.size() > maxLen) throw web::ApiError(422, "That is too long.", "content");
        return c;
    }

    // RFC-shaped enough for a real signup form: one @, a dotted domain, no spaces.
    static void validateEmail(const std::string& email) {
        if (email.empty()) throw web::ApiError(422, "Email is required.", "email");
        if (email.size() > 254) throw web::ApiError(422, "That email is too long.", "email");
        size_t at = email.find('@');
        if (at == std::string::npos || at == 0 || at + 3 >= email.size())
            throw web::ApiError(422, "Enter a valid email address.", "email");
        if (email.find('@', at + 1) != std::string::npos)
            throw web::ApiError(422, "Enter a valid email address.", "email");
        std::string domain = email.substr(at + 1);
        if (domain.find('.') == std::string::npos || domain.front() == '.' || domain.back() == '.')
            throw web::ApiError(422, "Enter a valid email address.", "email");
        for (size_t i = 0; i < email.size(); i++) {
            char c = email[i];
            bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '@' || c == '.' || c == '_' || c == '-' || c == '+' || c == '%';
            if (!ok) throw web::ApiError(422, "Enter a valid email address.", "email");
        }
    }

    // ================= accounts =====================================
    int createUser(const std::string& handleRaw, const std::string& nameRaw,
                   const std::string& password, std::string* errOut,
                   const std::string& emailRaw = "") {
        std::string handle = web::lowerAscii(web::trimCopy(handleRaw));
        std::string name = web::trimCopy(nameRaw);

        validateHandle(handle);
        if (name.empty()) name = handle;
        if (name.size() > 40) throw web::ApiError(422, "Display name is too long.", "name");
        validatePassword(password);
        std::string email = web::lowerAscii(web::trimCopy(emailRaw));
        validateEmail(email);
        if (userByHandle(handle)) throw web::ApiError(409, "That username is already taken.", "handle");
        for (int i = 0; i < users.size(); i++)
            if (!users[i]->email.empty() && web::lowerAscii(users[i]->email) == email)
                throw web::ApiError(409, "That email is already registered.", "email");

        std::string salt = randomHex(16);
        std::string hash = hashPassword(password, salt);
        int hue = (int)(hash[0] * 7 + hash[1]) % 360;

        int id = nextUserId;
        if (store && store->on()) {
            data::Store::Params p;
            p.add(handle).add(name).add(hash).add(salt).add(hue).add(nowMs()).add(email);
            int newId = store->insertReturningId(
                "INSERT INTO sn_users (handle, name, pw_hash, pw_salt, hue, created_at, email) "
                "VALUES ($1,$2,$3,$4,$5,$6,$7) RETURNING id", p);
            if (newId < 0) {
                if (errOut) *errOut = store->error();
                throw web::ApiError(503, "Could not save the account. Try again.");
            }
            id = newId;
        }
        if (id >= nextUserId) nextUserId = id + 1;

        WebUser* u = new WebUser();
        u->id = id;
        u->handle = handle;
        u->name = name;
        u->pwHash = hash;
        u->pwSalt = salt;
        u->hue = hue;
        u->at = nowMs();
        users.push_back(u);
        userIndex.put(std::to_string(id), users.size() - 1);
        handleIndex.put(handle, id);
        handleTrie.insert(handle);
        handleBst.insert(handle);
        return id;
    }

    int login(const std::string& handleRaw, const std::string& password) {
        WebUser* u = userByHandle(web::lowerAscii(web::trimCopy(handleRaw)));
        if (!u) throw web::ApiError(401, "Wrong username or password.");
        std::string attempt = hashPassword(password, u->pwSalt);
        if (attempt.size() != u->pwHash.size() ||
            CRYPTO_memcmp(attempt.data(), u->pwHash.data(), attempt.size()) != 0)
            throw web::ApiError(401, "Wrong username or password.");
        return u->id;
    }

    void updateProfile(int uid, const std::string& nameRaw, const std::string& bioRaw) {
        WebUser* u = userById(uid);
        if (!u) throw web::ApiError(404, "Account not found.");
        std::string name = web::trimCopy(nameRaw);
        std::string bio = web::trimCopy(bioRaw);
        if (name.empty()) throw web::ApiError(422, "Display name is required.", "name");
        if (name.size() > 40) throw web::ApiError(422, "Display name is too long.", "name");
        if (bio.size() > 200) throw web::ApiError(422, "Bio is limited to 200 characters.", "bio");
        u->name = name;
        u->bio = bio;
        if (store && store->on()) {
            data::Store::Params p;
            p.add(name).add(bio).add(uid);
            store->insertReturningId("UPDATE sn_users SET name=$1, bio=$2 WHERE id=$3", p);
        }
    }

    // Settings page: identity + email + avatar/cover in one validated write.
    void updateProfileFull(int uid, const std::string& nameRaw, const std::string& bioRaw,
                           const std::string& emailRaw, int avatarId, int coverId) {
        WebUser* u = userById(uid);
        if (!u) throw web::ApiError(404, "Account not found.");
        std::string name = web::trimCopy(nameRaw);
        std::string bio = web::trimCopy(bioRaw);
        if (name.empty()) throw web::ApiError(422, "Display name is required.", "name");
        if (name.size() > 40) throw web::ApiError(422, "Display name is too long.", "name");
        if (bio.size() > 200) throw web::ApiError(422, "Bio is limited to 200 characters.", "bio");

        std::string email = web::lowerAscii(web::trimCopy(emailRaw));
        if (email.empty()) email = u->email;
        if (email != u->email) {
            validateEmail(email);
            for (int i = 0; i < users.size(); i++)
                if (users[i]->id != uid && !users[i]->email.empty() &&
                    web::lowerAscii(users[i]->email) == email)
                    throw web::ApiError(409, "That email is already registered.", "email");
        }
        if (avatarId > 0 && !mediaOwnedBy(avatarId, uid))
            throw web::ApiError(403, "That image is not yours to use.");
        if (coverId > 0 && !mediaOwnedBy(coverId, uid))
            throw web::ApiError(403, "That image is not yours to use.");

        u->name = name;
        u->bio = bio;
        u->email = email;
        if (avatarId > 0) u->avatar = avatarId;
        if (avatarId < 0) u->avatar = 0;
        if (coverId > 0) u->cover = coverId;
        if (coverId < 0) u->cover = 0;

        if (store && store->on()) {
            data::Store::Params p;
            p.add(u->name).add(u->bio).add(u->email).add(u->avatar).add(u->cover).add(uid);
            store->insertReturningId(
                "UPDATE sn_users SET name=$1, bio=$2, email=$3, avatar_media=$4, cover_media=$5 WHERE id=$6",
                p);
        }
    }

    void changePassword(int uid, const std::string& current, const std::string& next) {
        WebUser* u = userById(uid);
        if (!u) throw web::ApiError(404, "Account not found.");
        std::string attempt = hashPassword(current, u->pwSalt);
        if (attempt.size() != u->pwHash.size() ||
            CRYPTO_memcmp(attempt.data(), u->pwHash.data(), attempt.size()) != 0)
            throw web::ApiError(401, "Current password is incorrect.", "current");
        validatePassword(next);
        if (next == current) throw web::ApiError(422, "Choose a different password.", "password");
        std::string salt = randomHex(16);
        std::string hash = hashPassword(next, salt);
        if (store && store->on()) {
            data::Store::Params p;
            p.add(hash).add(salt).add(uid);
            store->insertReturningId("UPDATE sn_users SET pw_hash=$1, pw_salt=$2 WHERE id=$3", p);
        }
        u->pwHash = hash;
        u->pwSalt = salt;
    }

    // ================= media (profile pictures, covers, post images) =
    bool mediaOwnedBy(int id, int uid) {
        if (!store || !store->on() || id <= 0) return false;
        data::Store::Params p;
        p.add(id);
        DynamicArray<data::Store::Row*>* rows =
            store->query("SELECT owner FROM sn_media WHERE id=$1", p, 1);
        bool ok = rows->size() > 0 && atoi((*rows)[0]->cells[0].c_str()) == uid;
        data::Store::freeRows(rows);
        return ok;
    }

    int saveMedia(int uid, const std::string& mime, const std::string& b64) {
        if (!store || !store->on()) throw web::ApiError(503, "Image storage needs the database.");
        bool okMime = mime == "image/png" || mime == "image/jpeg" || mime == "image/webp" ||
                      mime == "image/gif";
        if (!okMime) throw web::ApiError(422, "Use a PNG, JPEG, WebP or GIF image.", "image");
        std::string raw;
        if (!base64Decode(b64, raw)) throw web::ApiError(422, "Image data is not valid base64.", "image");
        if (raw.size() < 32) throw web::ApiError(422, "That image looks empty.", "image");
        if (raw.size() > 3 * 1024 * 1024) throw web::ApiError(413, "Images are limited to 3 MB.");
        data::Store::Params p;
        p.add(uid).add(mime).add(b64).add(nowMs());
        int id = store->insertReturningId(
            "INSERT INTO sn_media (owner, mime, data, created_at) VALUES ($1,$2,$3,$4) RETURNING id", p);
        if (id < 0) throw web::ApiError(503, "Could not store the image.");
        return id;
    }

    bool getMedia(int id, std::string& mime, std::string& b64) {
        if (!store || !store->on() || id <= 0) return false;
        data::Store::Params p;
        p.add(id);
        DynamicArray<data::Store::Row*>* rows =
            store->query("SELECT mime, data FROM sn_media WHERE id=$1", p, 2);
        bool found = rows->size() > 0;
        if (found) {
            mime = (*rows)[0]->cells[0];
            b64 = (*rows)[0]->cells[1];
        }
        data::Store::freeRows(rows);
        return found;
    }

    // ================= friendships (graph) ==========================
    void addFriend(int me, const std::string& handleRaw) {
        WebUser* other = userByHandle(handleRaw);
        if (!other) throw web::ApiError(404, "No such member.");
        if (other->id == me) throw web::ApiError(422, "You cannot befriend yourself.");
        WebUser* self = userById(me);
        if (self->friends.contains(other->id)) throw web::ApiError(409, "You are already friends.");

        if (store && store->on()) {
            int a = me < other->id ? me : other->id;
            int b = me < other->id ? other->id : me;
            data::Store::Params p;
            p.add(a).add(b).add(nowMs());
            store->insertReturningId(
                "INSERT INTO sn_friends (a,b,created_at) VALUES ($1,$2,$3) "
                "ON CONFLICT (a,b) DO NOTHING RETURNING a", p);
        }
        self->friends.push_back(other->id);
        other->friends.push_back(me);
        record(me, 1, me, other->id);
        notify(other->id, 1, me, 0, self->name + " added you as a friend");
    }

    void removeFriend(int me, const std::string& handleRaw) {
        WebUser* other = userByHandle(handleRaw);
        if (!other) throw web::ApiError(404, "No such member.");
        WebUser* self = userById(me);
        if (!self->friends.contains(other->id)) throw web::ApiError(409, "You are not friends.");

        if (store && store->on()) {
            int a = me < other->id ? me : other->id;
            int b = me < other->id ? other->id : me;
            data::Store::Params p;
            p.add(a).add(b);
            store->insertReturningId("DELETE FROM sn_friends WHERE a=$1 AND b=$2", p);
        }
        self->friends.remove(other->id);
        other->friends.remove(me);
        record(me, 2, me, other->id);
    }

    // ================= friend requests ==============================
    WebRequest* requestById(int id) {
        if (id <= 0) return nullptr;
        int idx = requestIndex.get(std::to_string(id));
        if (idx < 0 || idx >= requests.size()) return nullptr;
        return requests[idx];
    }

    bool pendingOutgoing(int from, int to) {
        for (int i = 0; i < requests.size(); i++)
            if (requests[i]->from == from && requests[i]->to == to) return true;
        return false;
    }

    void dropRequest(int id) {
        int idx = requestIndex.get(std::to_string(id));
        if (idx < 0 || idx >= requests.size()) return;
        requestIndex.put(std::to_string(id), -1);
        WebRequest* dead = requests[idx];
        int last = requests.size() - 1;
        if (idx != last) {
            requests[idx] = requests[last];
            requestIndex.put(std::to_string(requests[idx]->id), idx);
        }
        requests.pop_back();
        delete dead;
    }

    int sendRequest(int me, const std::string& handleRaw) {
        WebUser* other = userByHandle(handleRaw);
        if (!other) throw web::ApiError(404, "No such member.");
        if (other->id == me) throw web::ApiError(422, "You cannot add yourself.");
        WebUser* self = userById(me);
        if (!self) throw web::ApiError(404, "Account not found.");
        if (self->friends.contains(other->id)) throw web::ApiError(409, "You are already friends.");
        if (pendingOutgoing(me, other->id))
            throw web::ApiError(409, "You already sent them a request.");

        // They asked first: treat this as an acceptance, never a mirror row.
        for (int i = 0; i < requests.size(); i++) {
            if (requests[i]->from == other->id && requests[i]->to == me) {
                int existing = requests[i]->id;
                acceptRequest(me, existing);
                return existing;
            }
        }

        int id = nextRequestId;
        if (store && store->on()) {
            data::Store::Params p;
            p.add(me).add(other->id).add(nowMs());
            int newId = store->insertReturningId(
                "INSERT INTO sn_requests (from_uid, to_uid, status, created_at) VALUES ($1,$2,0,$3) "
                "ON CONFLICT (from_uid, to_uid) DO UPDATE SET status=0 RETURNING id",
                p);
            if (newId < 0) throw web::ApiError(503, "Could not save the request. Try again.");
            id = newId;
        }
        if (id >= nextRequestId) nextRequestId = id + 1;

        WebRequest* r = requestById(id);
        if (!r) {
            r = new WebRequest();
            r->id = id;
            requests.push_back(r);
            requestIndex.put(std::to_string(id), requests.size() - 1);
        }
        r->from = me;
        r->to = other->id;
        r->at = nowMs();
        notify(other->id, 4, me, 0, self->name + " sent you a friend request");
        return id;
    }

    void acceptRequest(int me, int id) {
        WebRequest* r = requestById(id);
        if (!r) throw web::ApiError(404, "Request not found.");
        if (r->to != me) throw web::ApiError(403, "This request was not sent to you.");
        WebUser* from = userById(r->from);
        WebUser* to = userById(r->to);
        if (!from || !to) throw web::ApiError(404, "Request not found.");

        if (store && store->on()) {
            data::Store::Params p;
            p.add(id);
            store->insertReturningId("DELETE FROM sn_requests WHERE id=$1", p);
            int a = from->id < to->id ? from->id : to->id;
            int b = from->id < to->id ? to->id : from->id;
            data::Store::Params f;
            f.add(a).add(b).add(nowMs());
            store->insertReturningId(
                "INSERT INTO sn_friends (a,b,created_at) VALUES ($1,$2,$3) "
                "ON CONFLICT (a,b) DO NOTHING RETURNING a",
                f);
        }
        if (!from->friends.contains(to->id)) {
            from->friends.push_back(to->id);
            to->friends.push_back(from->id);
        }
        dropRequest(id);
        record(me, 1, me, from->id);  // the Stack can undo an accepted friendship
        notify(from->id, 1, me, 0, to->name + " accepted your friend request");
    }

    void rejectRequest(int me, int id) {
        WebRequest* r = requestById(id);
        if (!r) throw web::ApiError(404, "Request not found.");
        if (r->to != me) throw web::ApiError(403, "This request was not sent to you.");
        if (store && store->on()) {
            data::Store::Params p;
            p.add(id);
            store->insertReturningId("UPDATE sn_requests SET status=2 WHERE id=$1", p);
        }
        dropRequest(id);
    }

    void cancelRequest(int me, int id) {
        WebRequest* r = requestById(id);
        if (!r) throw web::ApiError(404, "Request not found.");
        if (r->from != me) throw web::ApiError(403, "You can only cancel your own requests.");
        if (store && store->on()) {
            data::Store::Params p;
            p.add(id);
            store->insertReturningId("DELETE FROM sn_requests WHERE id=$1", p);
        }
        dropRequest(id);
    }

    bool areFriends(int a, int b) {
        WebUser* u = userById(a);
        return u && u->friends.contains(b);
    }

    // ================= posts ========================================
    int createPost(int me, const std::string& raw, const std::string& where, int imageId = 0) {
        std::string content = web::trimCopy(raw);
        if (!(content.empty() && imageId > 0)) content = validateContent(raw, 600);
        if (content.size() > 600) throw web::ApiError(422, "That is too long.", "content");
        if (imageId > 0 && !mediaOwnedBy(imageId, me))
            throw web::ApiError(403, "That image is not yours to attach.");
        int id = nextPostId;
        if (store && store->on()) {
            data::Store::Params p;
            p.add(me).add(content).add(nowMs()).add(0).add(imageId);
            int newId = store->insertReturningId(
                "INSERT INTO sn_posts (author, content, created_at, edited_at, image_media) "
                "VALUES ($1,$2,$3,$4,$5) RETURNING id",
                p);
            if (newId < 0) throw web::ApiError(503, "Could not save the post. Try again.");
            id = newId;
        }
        if (id >= nextPostId) nextPostId = id + 1;

        WebPost* po = new WebPost();
        po->id = id;
        po->author = me;
        po->content = content;
        po->image = imageId;
        po->at = nowMs();
        posts.push_back(po);
        postIndex.put(std::to_string(id), posts.size() - 1);
        userById(me)->posts.push_front(id);
        record(me, 5, me, id);
        (void)where;
        return id;
    }

    void editPost(int me, int postId, const std::string& raw) {
        WebPost* po = postById(postId);
        if (!po) throw web::ApiError(404, "Post not found.");
        if (po->author != me) throw web::ApiError(403, "You can only edit your own posts.");
        std::string content = validateContent(raw, 600);

        if (store && store->on()) {
            data::Store::Params p;
            p.add(content).add(nowMs()).add(postId);
            store->insertReturningId("UPDATE sn_posts SET content=$1, edited_at=$2 WHERE id=$3", p);
        }
        record(me, 7, me, postId, po->content);
        po->content = content;
        po->edited = nowMs();
    }

    // Soft delete: the row survives so the Stack-based undo can restore it.
    void softDeletePost(int me, int postId) {
        WebPost* po = postById(postId);
        if (!po) throw web::ApiError(404, "Post not found.");
        if (po->author != me) throw web::ApiError(403, "You can only delete your own posts.");

        if (store && store->on()) {
            data::Store::Params p;
            p.add(postId);
            store->insertReturningId("UPDATE sn_posts SET deleted=1 WHERE id=$1", p);
        }
        po->deleted = true;
        WebUser* au = userById(po->author);
        if (au) au->posts.remove(postId);
    }

    void deletePost(int me, int postId) {
        softDeletePost(me, postId);
        record(me, 9, me, postId);
    }

    bool toggleLike(int me, int postId, bool wantLike) {
        WebPost* po = postById(postId);
        if (!po) throw web::ApiError(404, "Post not found.");
        bool liked = po->likes.contains(me);
        if (wantLike == liked) return liked;

        if (store && store->on()) {
            data::Store::Params p;
            if (wantLike) {
                p.add(postId).add(me).add(nowMs());
                store->insertReturningId(
                    "INSERT INTO sn_likes (post, uid, created_at) VALUES ($1,$2,$3) "
                    "ON CONFLICT (post,uid) DO NOTHING RETURNING post", p);
            } else {
                p.add(postId).add(me);
                store->insertReturningId("DELETE FROM sn_likes WHERE post=$1 AND uid=$2", p);
            }
        }
        if (wantLike) {
            po->likes.push_back(me);
            record(me, 3, me, postId);
            if (po->author != me) notify(po->author, 2, me, postId, userById(me)->name + " liked your post");
        } else {
            po->likes.remove(me);
            record(me, 4, me, postId);
        }
        return wantLike;
    }

    int addComment(int me, int postId, const std::string& raw) {
        WebPost* po = postById(postId);
        if (!po) throw web::ApiError(404, "Post not found.");
        std::string text = validateContent(raw, 300);

        int id = nextCommentId;
        if (store && store->on()) {
            data::Store::Params p;
            p.add(postId).add(me).add(text).add(nowMs());
            int newId = store->insertReturningId(
                "INSERT INTO sn_comments (post, uid, text, created_at) "
                "VALUES ($1,$2,$3,$4) RETURNING id", p);
            if (newId < 0) throw web::ApiError(503, "Could not save the comment. Try again.");
            id = newId;
        }
        if (id >= nextCommentId) nextCommentId = id + 1;

        WebComment c;
        c.id = id;
        c.user = me;
        c.text = text;
        c.at = nowMs();
        po->comments.push_back(c);
        record(me, 8, me, postId, "", id);
        if (po->author != me) notify(po->author, 3, me, postId, userById(me)->name + " commented on your post");
        return id;
    }

    void deleteComment(int me, int commentId) {
        // Find the comment and its post.
        for (int i = 0; i < posts.size(); i++) {
            WebPost* po = posts[i];
            if (po->deleted) continue;
            for (auto* n = po->comments.head; n; n = n->next) {
                if (n->val.id == commentId) {
                    if (n->val.user != me && po->author != me)
                        throw web::ApiError(403, "You cannot delete this comment.");
                    if (store && store->on()) {
                        data::Store::Params p;
                        p.add(commentId);
                        store->insertReturningId("DELETE FROM sn_comments WHERE id=$1", p);
                    }
                    removeCommentNode(po, commentId);
                    return;
                }
            }
        }
        throw web::ApiError(404, "Comment not found.");
    }

    // ================= undo (Stack) =================================
    void record(int uid, int type, int a, int b, const std::string& s = "", int c = 0) {
        UndoBucket* bucket = undoBucket(uid);
        if (bucket->st->size() >= 100) return;  // bounded history
        WebAction act;
        act.type = type;
        act.a = a;
        act.b = b;
        act.c = c;
        act.s = s;
        bucket->st->push(act);
    }

    std::string undo(int me) {
        UndoBucket* bucket = undoBucket(me);
        if (bucket->st->empty()) throw web::ApiError(409, "Nothing left to undo.");
        WebAction act = bucket->st->pop();
        WebUser* self = userById(me);

        switch (act.type) {
            case 1: {  // added a friend
                WebUser* other = userById(act.b);
                if (other && self->friends.contains(other->id)) {
                    self->friends.remove(other->id);
                    other->friends.remove(me);
                    if (store && store->on()) {
                        int a = me < other->id ? me : other->id;
                        int b = me < other->id ? other->id : me;
                        data::Store::Params p;
                        p.add(a).add(b);
                        store->insertReturningId("DELETE FROM sn_friends WHERE a=$1 AND b=$2", p);
                    }
                }
                return "Undid: friendship with @" + (other ? other->handle : std::string("?"));
            }
            case 2: {  // removed a friend
                WebUser* other = userById(act.b);
                if (other && !self->friends.contains(other->id)) {
                    self->friends.push_back(other->id);
                    other->friends.push_back(me);
                    if (store && store->on()) {
                        int a = me < other->id ? me : other->id;
                        int b = me < other->id ? other->id : me;
                        data::Store::Params p;
                        p.add(a).add(b).add(nowMs());
                        store->insertReturningId(
                            "INSERT INTO sn_friends (a,b,created_at) VALUES ($1,$2,$3) "
                            "ON CONFLICT (a,b) DO NOTHING RETURNING a", p);
                    }
                }
                return "Undid: removal of @" + (other ? other->handle : std::string("?"));
            }
            case 3: {  // liked a post
                WebPost* po = postById(act.b);
                if (po && po->likes.contains(me)) {
                    po->likes.remove(me);
                    if (store && store->on()) {
                        data::Store::Params p;
                        p.add(act.b).add(me);
                        store->insertReturningId("DELETE FROM sn_likes WHERE post=$1 AND uid=$2", p);
                    }
                }
                return "Undid: your like on post #" + std::to_string(act.b);
            }
            case 4: {  // unliked a post
                WebPost* po = postById(act.b);
                if (po && !po->likes.contains(me)) {
                    po->likes.push_back(me);
                    if (store && store->on()) {
                        data::Store::Params p;
                        p.add(act.b).add(me).add(nowMs());
                        store->insertReturningId(
                            "INSERT INTO sn_likes (post, uid, created_at) VALUES ($1,$2,$3) "
                            "ON CONFLICT (post,uid) DO NOTHING RETURNING post", p);
                    }
                }
                return "Undid: removed like on post #" + std::to_string(act.b);
            }
            case 5: {  // created a post
                WebPost* po = postById(act.b);
                if (po) softDeletePost(me, act.b);
                return "Undid: post #" + std::to_string(act.b) + " was removed";
            }
            case 9: {  // deleted a post -> restore it
                int idx = postIndex.get(std::to_string(act.b));
                WebPost* po = (idx >= 0 && idx < posts.size()) ? posts[idx] : nullptr;
                if (po && po->deleted) {
                    po->deleted = false;
                    WebUser* au = userById(po->author);
                    if (au && !au->posts.contains(po->id)) au->posts.push_front(po->id);
                    if (store && store->on()) {
                        data::Store::Params p;
                        p.add(po->id);
                        store->insertReturningId("UPDATE sn_posts SET deleted=0 WHERE id=$1", p);
                    }
                }
                return "Undid: post #" + std::to_string(act.b) + " is back";
            }
            case 7: {  // edited a post
                WebPost* po = postById(act.b);
                if (po) {
                    po->content = act.s;
                    po->edited = nowMs();
                    if (store && store->on()) {
                        data::Store::Params p;
                        p.add(po->content).add(po->edited).add(po->id);
                        store->insertReturningId("UPDATE sn_posts SET content=$1, edited_at=$2 WHERE id=$3", p);
                    }
                }
                return "Undid: restored the previous text of post #" + std::to_string(act.b);
            }
            case 8: {  // commented
                WebPost* po = postById(act.b);
                if (po) removeCommentNode(po, act.c);
                if (store && store->on()) {
                    data::Store::Params p;
                    p.add(act.c);
                    store->insertReturningId("DELETE FROM sn_comments WHERE id=$1", p);
                }
                return "Undid: your comment on post #" + std::to_string(act.b);
            }
            default:
                return "Undid the last action";
        }
    }

    int undoDepth(int uid) { return undoBucket(uid)->st->size(); }

    // ================= notifications (Queue) ========================
    void notify(int uid, int type, int actor, int post, const std::string& text) {
        NoteBucket* b = noteBucket(uid);
        if (b->q->size() >= 50) b->q->dequeue();  // keep the inbox bounded
        WebNote n;
        n.type = type;
        n.actor = actor;
        n.post = post;
        n.text = text;
        n.at = nowMs();
        if (store && store->on()) {
            data::Store::Params p;
            p.add(uid).add(type).add(actor).add(post).add(text).add(n.at);
            int id = store->insertReturningId(
                "INSERT INTO sn_notes (uid, type, actor, post, text, created_at) "
                "VALUES ($1,$2,$3,$4,$5,$6) RETURNING id",
                p);
            if (id > 0) n.id = id;
        }
        b->q->enqueue(n);
    }

    std::string drainNotifications(int uid) {
        NoteBucket* b = noteBucket(uid);
        JBuilder jb;
        jb.beginObj();
        jb.key("notifications");
        jb.beginArr();
        while (!b->q->empty()) {
            WebNote n = b->q->dequeue();
            if (n.id > 0 && store && store->on()) {
                data::Store::Params p;
                p.add(n.id);
                store->insertReturningId("DELETE FROM sn_notes WHERE id=$1", p);
            }
            jb.beginObj();
            jb.kv("id", n.id);
            jb.kv("type", n.type);
            jb.kv("text", n.text);
            jb.kv("post", n.post);
            jb.kv("at", (long long)n.at);
            jb.key("actor");
            WebUser* a = userById(n.actor);
            if (a) emitUserBrief(jb, a, uid);
            else jb.null();
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        return jb.str();
    }

    // ================= ranking (MaxHeap) ============================
    // The original MaxHeap compares score only, so ties are unstable. We
    // encode a deterministic tie-break into the score and keep the payload
    // (array index) in HeapItem::id — no change to MaxHeap itself.
    static int ranked(int base, int id) { return base * 1000000 + id; }

    void feed(int me, int limit, DynamicArray<WebPost*>& out) {
        MaxHeap heap;
        WebUser* self = userById(me);

        // own posts + friends' posts (graph adjacency traversal)
        for (auto* n = self->posts.head; n; n = n->next) {
            WebPost* po = postById(n->val);
            if (po) heap.insert(ranked(po->id, po->id), postSlot(po));
        }
        for (auto* f = self->friends.head; f; f = f->next) {
            WebUser* fr = userById(f->val);
            if (!fr) continue;
            for (auto* n = fr->posts.head; n; n = n->next) {
                WebPost* po = postById(n->val);
                if (po) heap.insert(ranked(po->id, po->id), postSlot(po));
            }
        }
        for (int i = 0; i < limit && !heap.empty(); i++) {
            HeapItem it = heap.extractMax();
            out.push_back(posts[it.id]);
        }
    }

    void trending(int limit, DynamicArray<WebPost*>& out) {
        MaxHeap heap;
        for (int i = 0; i < posts.size(); i++) {
            WebPost* po = posts[i];
            if (po->deleted) continue;
            int score = po->likes.size() * 10 + po->comments.size();
            heap.insert(ranked(score, po->id), i);
        }
        for (int i = 0; i < limit && !heap.empty(); i++) out.push_back(posts[heap.extractMax().id]);
    }

    void popular(int limit, DynamicArray<WebUser*>& out) {
        MaxHeap heap;
        for (int i = 0; i < users.size(); i++)
            heap.insert(ranked(users[i]->friends.size(), users[i]->id), i);
        for (int i = 0; i < limit && !heap.empty(); i++) out.push_back(users[heap.extractMax().id]);
    }

    struct Suggestion {
        WebUser* user = nullptr;
        int mutual = 0;
    };

    void suggestions(int me, int limit, DynamicArray<Suggestion>& out) {
        WebUser* self = userById(me);
        int n = users.size();
        DynamicArray<int> mutual;
        for (int i = 0; i < n; i++) mutual.push_back(0);

        // friends-of-friends, counted per candidate (graph two-hop walk)
        for (auto* f = self->friends.head; f; f = f->next) {
            WebUser* fr = userById(f->val);
            if (!fr) continue;
            for (auto* ff = fr->friends.head; ff; ff = ff->next) {
                int cand = ff->val;
                if (cand == me || self->friends.contains(cand)) continue;
                int idx = userIndex.get(std::to_string(cand));
                if (idx >= 0 && idx < n) mutual[idx] = mutual[idx] + 1;
            }
        }

        MaxHeap heap;
        for (int i = 0; i < n; i++)
            if (mutual[i] > 0) heap.insert(ranked(mutual[i], users[i]->id), i);
        for (int i = 0; i < limit && !heap.empty(); i++) {
            HeapItem it = heap.extractMax();
            Suggestion s;
            s.user = users[it.id];
            s.mutual = mutual[it.id];
            out.push_back(s);
        }
    }

    // ================= BFS (Queue) ==================================
    struct DegreeResult {
        bool connected = false;
        int steps = -1;
        DynamicArray<std::string> path;
        DegreeResult() {}
        DegreeResult(const DegreeResult&) = delete;
        DegreeResult& operator=(const DegreeResult&) = delete;
    };

    void degrees(int from, int to, DegreeResult& res) {
        int n = users.size();
        DynamicArray<int> parent;
        DynamicArray<bool> seen;
        for (int i = 0; i < n; i++) {
            parent.push_back(-1);
            seen.push_back(false);
        }
        int startIdx = userIndex.get(std::to_string(from));
        int targetIdx = userIndex.get(std::to_string(to));
        if (startIdx < 0 || targetIdx < 0) return;

        Queue<int> q;  // ORIGINAL Queue
        q.enqueue(startIdx);
        seen[startIdx] = true;

        while (!q.empty()) {
            int cur = q.dequeue();
            if (cur == targetIdx) break;
            WebUser* u = users[cur];
            for (auto* f = u->friends.head; f; f = f->next) {
                int fi = userIndex.get(std::to_string(f->val));
                if (fi < 0 || seen[fi]) continue;
                seen[fi] = true;
                parent[fi] = cur;
                q.enqueue(fi);
            }
        }

        if (!seen[targetIdx]) return;

        DynamicArray<int> rev;
        for (int cur = targetIdx; cur != -1; cur = parent[cur]) rev.push_back(cur);
        for (int i = rev.size() - 1; i >= 0; i--) res.path.push_back(users[rev[i]]->handle);
        res.connected = true;
        res.steps = rev.size() - 1;
    }

    // ================= DFS (Stack) ==================================
    struct Component {
        DynamicArray<std::string>* handles = nullptr;
        Component() : handles(new DynamicArray<std::string>()) {}
        ~Component() { delete handles; }
        Component(const Component&) = delete;
        Component& operator=(const Component&) = delete;
    };

    void components(DynamicArray<Component*>& out, int maxGroups = 24, int maxMembers = 60) {
        int n = users.size();
        DynamicArray<bool> seen;
        for (int i = 0; i < n; i++) seen.push_back(false);

        for (int s = 0; s < n && out.size() < maxGroups; s++) {
            if (seen[s]) continue;
            Component* comp = new Component();
            Stack<int> st;  // ORIGINAL Stack
            st.push(s);
            while (!st.empty()) {
                int cur = st.pop();
                if (seen[cur]) continue;
                seen[cur] = true;
                if (comp->handles->size() < maxMembers) comp->handles->push_back(users[cur]->handle);
                WebUser* u = users[cur];
                for (auto* f = u->friends.head; f; f = f->next) {
                    int fi = userIndex.get(std::to_string(f->val));
                    if (fi >= 0 && !seen[fi]) st.push(fi);
                }
            }
            out.push_back(comp);
        }
    }

    // ================= BST directory ================================
    void directory(DynamicArray<std::string>& handles) {
        std::string printed = captureCout([this]() { handleBst.printSorted(); });
        DynamicArray<std::string> lines;
        splitLines(printed, lines);
        for (int i = 0; i < lines.size(); i++) {
            std::string line = lines[i];
            size_t dot = line.find(". ");
            if (dot != std::string::npos) line = line.substr(dot + 2);
            line = web::trimCopy(line);
            if (!line.empty()) handles.push_back(line);
        }
    }

    // ================= Trie autocomplete ============================
    void autocomplete(const std::string& prefixRaw, int limit, DynamicArray<std::string>& out) {
        std::string prefix = web::lowerAscii(web::trimCopy(prefixRaw));
        if (prefix.empty()) return;
        std::string printed = captureCout([this, prefix, limit]() { handleTrie.autocomplete(prefix, limit); });
        DynamicArray<std::string> lines;
        splitLines(printed, lines);
        for (int i = 0; i < lines.size(); i++) out.push_back(lines[i]);
    }

    // ================= Bubble sort (original code) ==================
    struct SortResult {
        DynamicArray<WebUser*> userOrder;
        DynamicArray<WebPost*> postOrder;
        DynamicArray<int> scores;
        int passes = 0;
        int swaps = 0;
        SortResult() {}
        SortResult(const SortResult&) = delete;
        SortResult& operator=(const SortResult&) = delete;
    };

    void sortUsersByFriends(bool descending, SortResult& r) {
        int n = users.size();
        if (n == 0) return;
        HeapItem* arr = new HeapItem[n];
        for (int i = 0; i < n; i++) arr[i] = HeapItem{users[i]->friends.size(), i};

        std::string printed = captureCout([&]() { SocialNetwork::bubbleSort(arr, n, descending); });
        sscanf(printed.c_str(), "(Bubble sort: %d passes, %d swaps)", &r.passes, &r.swaps);

        for (int i = 0; i < n; i++) {
            r.userOrder.push_back(users[arr[i].id]);
            r.scores.push_back(arr[i].score);
        }
        delete[] arr;
    }

    void sortPostsByLikes(bool descending, SortResult& r) {
        DynamicArray<WebPost*> live;
        for (int i = 0; i < posts.size(); i++)
            if (!posts[i]->deleted) live.push_back(posts[i]);
        int n = live.size();
        if (n == 0) return;
        HeapItem* arr = new HeapItem[n];
        for (int i = 0; i < n; i++) arr[i] = HeapItem{live[i]->likes.size(), i};

        std::string printed = captureCout([&]() { SocialNetwork::bubbleSort(arr, n, descending); });
        sscanf(printed.c_str(), "(Bubble sort: %d passes, %d swaps)", &r.passes, &r.swaps);

        for (int i = 0; i < n; i++) {
            r.postOrder.push_back(live[arr[i].id]);
            r.scores.push_back(arr[i].score);
        }
        delete[] arr;
    }

    // ================= Linear search ================================
    struct SearchResult {
        DynamicArray<WebUser*> users;
        DynamicArray<WebPost*> posts;
        int comparisons = 0;
        SearchResult() {}
        SearchResult(const SearchResult&) = delete;
        SearchResult& operator=(const SearchResult&) = delete;
    };

    void searchUsers(const std::string& qRaw, SearchResult& r) {
        std::string q = web::lowerAscii(web::trimCopy(qRaw));
        if (q.empty()) return;
        for (int i = 0; i < users.size(); i++) {  // linear scan, comparisons counted
            r.comparisons++;
            std::string h = web::lowerAscii(users[i]->handle);
            std::string nm = web::lowerAscii(users[i]->name);
            if (h.find(q) != std::string::npos || nm.find(q) != std::string::npos)
                r.users.push_back(users[i]);
        }
    }

    void searchPosts(const std::string& qRaw, SearchResult& r) {
        std::string q = web::lowerAscii(web::trimCopy(qRaw));
        if (q.empty()) return;
        for (int i = 0; i < posts.size(); i++) {  // linear scan, comparisons counted
            r.comparisons++;
            if (posts[i]->deleted) continue;
            if (web::lowerAscii(posts[i]->content).find(q) != std::string::npos)
                r.posts.push_back(posts[i]);
        }
    }

    // ================= stats ========================================
    struct Stats {
        int users = 0;
        int friendships = 0;
        int posts = 0;
        int likes = 0;
        int comments = 0;
        double avgFriends = 0;
    };

    Stats stats() {
        Stats s;
        s.users = users.size();
        int edges = 0;
        for (int i = 0; i < users.size(); i++) edges += users[i]->friends.size();
        s.friendships = edges / 2;
        s.avgFriends = users.empty() ? 0.0 : (double)edges / users.size();
        for (int i = 0; i < posts.size(); i++) {
            if (posts[i]->deleted) continue;
            s.posts++;
            s.likes += posts[i]->likes.size();
            s.comments += posts[i]->comments.size();
        }
        return s;
    }

    // ================= JSON emitters ================================
    void emitUserBrief(JBuilder& jb, WebUser* u, int viewer) {
        jb.beginObj();
        jb.kv("id", u->id);
        jb.kv("handle", u->handle);
        jb.kv("name", u->name);
        jb.kv("hue", u->hue);
        jb.kv("friends", u->friends.size());
        jb.kv("posts", u->posts.size());
        jb.kv("bio", u->bio);
        jb.kv("avatar", u->avatar);
        jb.kv("cover", u->cover);
        jb.kv("isMe", viewer == u->id);
        jb.kv("isFriend", viewer > 0 && viewer != u->id && u->friends.contains(viewer));
        jb.kv("outgoing", viewer > 0 && pendingOutgoing(viewer, u->id));
        jb.kv("incoming", viewer > 0 && pendingOutgoing(u->id, viewer));
        jb.endObj();
    }

    void emitComment(JBuilder& jb, WebComment& c, int viewer, int postAuthor) {
        WebUser* u = userById(c.user);
        jb.beginObj();
        jb.kv("id", c.id);
        jb.kv("text", c.text);
        jb.kv("at", (long long)c.at);
        jb.kv("mine", c.user == viewer || postAuthor == viewer);
        jb.key("author");
        if (u) emitUserBrief(jb, u, viewer);
        else jb.null();
        jb.endObj();
    }

    void emitPost(JBuilder& jb, WebPost* p, int viewer, bool withComments = false) {
        WebUser* author = userById(p->author);
        jb.beginObj();
        jb.kv("id", p->id);
        jb.kv("content", p->content);
        jb.kv("at", (long long)p->at);
        jb.kv("edited", (long long)p->edited);
        jb.kv("likes", p->likes.size());
        jb.kv("comments", p->comments.size());
        jb.kv("liked", viewer > 0 && p->likes.contains(viewer));
        jb.kv("mine", viewer == p->author);
        jb.kv("image", p->image);
        jb.key("author");
        if (author) emitUserBrief(jb, author, viewer);
        else jb.null();
        if (withComments) {
            jb.key("commentList");
            jb.beginArr();
            for (auto* n = p->comments.head; n; n = n->next) emitComment(jb, n->val, viewer, p->author);
            jb.endArr();
        }
        jb.endObj();
    }

    std::string userJson(WebUser* u, int viewer) {
        JBuilder jb;
        jb.beginObj();
        jb.key("user");
        emitUserBrief(jb, u, viewer);
        jb.kv("joined", (long long)u->at);
        jb.kv("undoDepth", undoDepth(u->id));
        jb.kv("email", viewer == u->id ? u->email : std::string(""));
        jb.kv("avatar", u->avatar);
        jb.kv("cover", u->cover);
        jb.key("incomingRequests");
        jb.beginArr();
        if (viewer == u->id) {
            for (int i = 0; i < requests.size(); i++) {
                if (requests[i]->to != u->id) continue;
                jb.beginObj();
                jb.kv("id", requests[i]->id);
                jb.kv("at", (long long)requests[i]->at);
                jb.key("user");
                emitUserBrief(jb, userById(requests[i]->from), viewer);
                jb.endObj();
            }
        }
        jb.endArr();
        jb.key("outgoingRequests");
        jb.beginArr();
        for (int i = 0; i < requests.size(); i++) {
            if (requests[i]->from != u->id) continue;
            if (viewer != u->id && requests[i]->to != viewer) continue;
            jb.beginObj();
            jb.kv("id", requests[i]->id);
            jb.kv("at", (long long)requests[i]->at);
            jb.key("user");
            emitUserBrief(jb, userById(requests[i]->to), viewer);
            jb.endObj();
        }
        jb.endArr();
        jb.key("friends");
        jb.beginArr();
        for (auto* f = u->friends.head; f; f = f->next) {
            WebUser* fr = userById(f->val);
            if (fr) emitUserBrief(jb, fr, viewer);
        }
        jb.endArr();
        jb.key("posts");
        jb.beginArr();
        for (auto* n = u->posts.head; n; n = n->next) {
            WebPost* po = postById(n->val);
            if (po) emitPost(jb, po, viewer);
        }
        jb.endArr();
        jb.endObj();
        return jb.str();
    }

    // Helpers used by routes
    int requestCount() const { return requests.size(); }
    WebRequest* requestAt(int i) {
        if (i < 0 || i >= requests.size()) return nullptr;
        return requests[i];
    }
    int postSlot(WebPost* p) { return postIndex.get(std::to_string(p->id)); }

    static void removeCommentNode(WebPost* po, int commentId) {
        auto* prev = (LinkedList<WebComment>::Node*)nullptr;
        for (auto* n = po->comments.head; n; n = n->next) {
            if (n->val.id == commentId) {
                if (prev) prev->next = n->next;
                else po->comments.head = n->next;
                if (n == po->comments.tail) po->comments.tail = prev;
                delete n;
                po->comments.count--;
                return;
            }
            prev = n;
        }
    }

    UndoBucket* undoBucket(int uid) {
        for (int i = 0; i < undoBuckets.size(); i++)
            if (undoBuckets[i]->uid == uid) return undoBuckets[i];
        UndoBucket* b = new UndoBucket();
        b->uid = uid;
        b->st = new Stack<WebAction>();
        undoBuckets.push_back(b);
        return b;
    }

    NoteBucket* noteBucket(int uid) {
        for (int i = 0; i < noteBuckets.size(); i++)
            if (noteBuckets[i]->uid == uid) return noteBuckets[i];
        NoteBucket* b = new NoteBucket();
        b->uid = uid;
        b->q = new Queue<WebNote>();
        noteBuckets.push_back(b);
        return b;
    }

    // Public state (routes need counts)
    DynamicArray<WebUser*> users;
    DynamicArray<WebPost*> posts;

private:
    data::Db* store = nullptr;
    std::string storage = "memory";

    HashTable handleIndex;  // handle -> user id
    HashTable userIndex;    // "id" -> array slot
    HashTable postIndex;    // "id" -> array slot
    HashTable sessions;     // token -> user id (-1 = revoked)
    HashTable requestIndex; // request id -> requests slot
    Trie handleTrie;
    BST handleBst;

    DynamicArray<WebRequest*> requests;  // pending friend requests (Queue semantics on accept)
    DynamicArray<UndoBucket*> undoBuckets;
    DynamicArray<NoteBucket*> noteBuckets;

    int nextUserId = 1;
    int nextRequestId = 1;
    int nextPostId = 1;
    int nextCommentId = 1;
};

}  // namespace socialy
