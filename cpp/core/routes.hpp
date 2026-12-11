// =====================================================================
//  routes.hpp — HTTP surface of SOCIALY. Every response is produced by
//  SocialyService, i.e. by the original data structures.
// =====================================================================
#pragma once

#include "http.hpp"
#include "json.hpp"
#include "service.hpp"

namespace socialy {

struct Body {
    jsonlite::JVal* v = nullptr;
    ~Body() { delete v; }
};

inline void requireBody(web::Request& req, Body& b) {
    if (req.body.empty()) throw web::ApiError(400, "Request body is required.");
    std::string err;
    b.v = jsonlite::JParser::parse(req.body, &err);
    if (!b.v) throw web::ApiError(400, "Malformed JSON: " + err);
    if (!b.v->isObj()) throw web::ApiError(400, "Request body must be a JSON object.");
}

inline int clampLimit(const web::Request& req, int dflt, int maxv) {
    int n = atoi(req.query("limit").c_str());
    if (n <= 0) n = dflt;
    if (n > maxv) n = maxv;
    return n;
}

inline void registerRoutes(web::Server& srv, SocialyService& svc) {
    // ---------------- health + meta -------------------------------
    srv.get("/api/v1/healthz", [&svc](web::Request&, web::Response& res) {
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.kv("core", "c++17");
        jb.kv("storage", svc.storageMode());
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/meta", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        SocialyService::Stats st = svc.stats();
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("storage", svc.storageMode());
        jb.kv("signedIn", me > 0);
        jb.kv("undoDepth", me > 0 ? svc.undoDepth(me) : 0);
        jb.key("stats");
        jb.beginObj();
        jb.kv("users", st.users);
        jb.kv("friendships", st.friendships);
        jb.kv("posts", st.posts);
        jb.kv("likes", st.likes);
        jb.kv("comments", st.comments);
        jb.kv("avgFriends", st.avgFriends);
        jb.endObj();
        jb.key("structures");
        jb.beginArr();
        struct Meta { const char* name; const char* feature; const char* complexity; };
        const Meta items[] = {
            {"Dynamic Array", "user + post storage, heap backing", "O(1) amortised append"},
            {"Linked List", "friendships, likes, comments, post index", "O(1) insert, O(n) scan"},
            {"Stack", "undo history (LIFO) and DFS frontier", "O(1) push / pop"},
            {"Queue", "BFS frontier and notification inbox", "O(1) enqueue / dequeue"},
            {"Hash Table", "handle lookup, id index, sessions", "O(1) average"},
            {"Max Heap", "feed, trending, popular, suggestions", "O(log n) insert"},
            {"Binary Search Tree", "alphabetical member directory", "O(log n) balanced"},
            {"Trie", "username autocomplete", "O(m) per prefix"},
            {"Graph", "friend edges (adjacency lists)", "O(V+E) traversal"},
            {"BFS", "degrees of separation", "O(V+E)"},
            {"DFS", "connected components", "O(V+E)"},
            {"Bubble Sort", "member / post leaderboards", "O(n^2)"},
            {"Linear Search", "user and post search", "O(n)"},
        };
        for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
            jb.beginObj();
            jb.kv("name", items[i].name);
            jb.kv("feature", items[i].feature);
            jb.kv("complexity", items[i].complexity);
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- auth ----------------------------------------
    srv.post("/api/v1/auth/signup", [&svc](web::Request& req, web::Response& res) {
        Body b;
        requireBody(req, b);
        int id = svc.createUser(b.v->strOr("handle"), b.v->strOr("name"), b.v->strOr("password"), nullptr,
                              b.v->strOr("email"));
        svc.startSession(id, res);
        res.sendJson(svc.userJson(svc.userById(id), id), 201);
    });

    srv.post("/api/v1/auth/login", [&svc](web::Request& req, web::Response& res) {
        Body b;
        requireBody(req, b);
        int id = svc.login(b.v->strOr("handle"), b.v->strOr("password"));
        svc.startSession(id, res);
        res.sendJson(svc.userJson(svc.userById(id), id));
    });

    srv.post("/api/v1/auth/logout", [&svc](web::Request& req, web::Response& res) {
        svc.endSession(req, res);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/me", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        res.sendJson(svc.userJson(svc.userById(me), me));
    });

    srv.patch("/api/v1/me", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        svc.updateProfileFull(me, b.v->strOr("name"), b.v->strOr("bio"), b.v->strOr("email"),
                              b.v->intOr("avatar", 0), b.v->intOr("cover", 0));
        res.sendJson(svc.userJson(svc.userById(me), me));
    });

    srv.post("/api/v1/me/password", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        svc.changePassword(me, b.v->strOr("current"), b.v->strOr("next"));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- discovery (literal routes first) ------------
    srv.get("/api/v1/users/search", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        SocialyService::SearchResult r;
        svc.searchUsers(req.query("q"), r);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("comparisons", r.comparisons);
        jb.key("users");
        jb.beginArr();
        for (int i = 0; i < r.users.size(); i++) svc.emitUserBrief(jb, r.users[i], me);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/users/autocomplete", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        DynamicArray<std::string> handles;
        svc.autocomplete(req.query("q"), 8, handles);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("users");
        jb.beginArr();
        for (int i = 0; i < handles.size(); i++) {
            WebUser* u = svc.userByHandle(handles[i]);
            if (u) svc.emitUserBrief(jb, u, me);
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/users/popular", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        DynamicArray<WebUser*> top;
        svc.popular(clampLimit(req, 5, 20), top);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("users");
        jb.beginArr();
        for (int i = 0; i < top.size(); i++) svc.emitUserBrief(jb, top[i], me);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/users/directory", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        DynamicArray<std::string> handles;
        svc.directory(handles);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("users");
        jb.beginArr();
        for (int i = 0; i < handles.size(); i++) {
            WebUser* u = svc.userByHandle(handles[i]);
            if (u) svc.emitUserBrief(jb, u, me);
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/graph/components", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        DynamicArray<SocialyService::Component*> comps;
        svc.components(comps);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("total", (int)comps.size());
        jb.key("groups");
        jb.beginArr();
        for (int i = 0; i < comps.size(); i++) {
            jb.beginObj();
            jb.kv("size", comps[i]->handles->size());
            jb.key("members");
            jb.beginArr();
            for (int k = 0; k < comps[i]->handles->size(); k++) {
                WebUser* u = svc.userByHandle((*comps[i]->handles)[k]);
                if (u) svc.emitUserBrief(jb, u, me);
            }
            jb.endArr();
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
        for (int i = 0; i < comps.size(); i++) delete comps[i];
    });

    // ---------------- posts (literal routes first) ----------------
    srv.get("/api/v1/posts/trending", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        DynamicArray<WebPost*> top;
        svc.trending(clampLimit(req, 5, 20), top);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("posts");
        jb.beginArr();
        for (int i = 0; i < top.size(); i++) svc.emitPost(jb, top[i], me);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/posts/search", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        SocialyService::SearchResult r;
        svc.searchPosts(req.query("q"), r);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("comparisons", r.comparisons);
        jb.key("posts");
        jb.beginArr();
        for (int i = 0; i < r.posts.size(); i++) svc.emitPost(jb, r.posts[i], me);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/feed", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        DynamicArray<WebPost*> list;
        svc.feed(me, clampLimit(req, 20, 50), list);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("posts");
        jb.beginArr();
        for (int i = 0; i < list.size(); i++) svc.emitPost(jb, list[i], me);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.post("/api/v1/posts", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        int id = svc.createPost(me, b.v->strOr("content"), "web", b.v->intOr("image", 0));
        WebPost* po = svc.postById(id);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("post");
        svc.emitPost(jb, po, me, true);
        jb.endObj();
        res.sendJson(jb.str(), 201);
    });

    srv.patch("/api/v1/posts/:id", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        int id = atoi(req.param(0).c_str());
        svc.editPost(me, id, b.v->strOr("content"));
        WebPost* po = svc.postById(id);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("post");
        svc.emitPost(jb, po, me, true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.del("/api/v1/posts/:id", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.deletePost(me, atoi(req.param(0).c_str()));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.post("/api/v1/posts/:id/like", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        int id = atoi(req.param(0).c_str());
        bool liked = svc.toggleLike(me, id, true);
        WebPost* po = svc.postById(id);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("liked", liked);
        jb.kv("likes", po ? po->likes.size() : 0);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.del("/api/v1/posts/:id/like", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        int id = atoi(req.param(0).c_str());
        bool liked = svc.toggleLike(me, id, false);
        WebPost* po = svc.postById(id);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("liked", liked);
        jb.kv("likes", po ? po->likes.size() : 0);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/posts/:id/comments", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        WebPost* po = svc.postById(atoi(req.param(0).c_str()));
        if (!po) throw web::ApiError(404, "Post not found.");
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("comments");
        jb.beginArr();
        for (auto* n = po->comments.head; n; n = n->next) svc.emitComment(jb, n->val, me, po->author);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.post("/api/v1/posts/:id/comments", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        int id = atoi(req.param(0).c_str());
        svc.addComment(me, id, b.v->strOr("text"));
        WebPost* po = svc.postById(id);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("comments", po ? po->comments.size() : 0);
        jb.key("commentList");
        jb.beginArr();
        if (po)
            for (auto* n = po->comments.head; n; n = n->next) svc.emitComment(jb, n->val, me, po->author);
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str(), 201);
    });

    srv.del("/api/v1/comments/:id", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.deleteComment(me, atoi(req.param(0).c_str()));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- friends -------------------------------------
    srv.get("/api/v1/friends", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        WebUser* self = svc.userById(me);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("friends");
        jb.beginArr();
        for (auto* f = self->friends.head; f; f = f->next) {
            WebUser* u = svc.userById(f->val);
            if (u) svc.emitUserBrief(jb, u, me);
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/friends/suggestions", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        DynamicArray<SocialyService::Suggestion> list;
        svc.suggestions(me, clampLimit(req, 6, 20), list);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("suggestions");
        jb.beginArr();
        for (int i = 0; i < list.size(); i++) {
            jb.beginObj();
            jb.kv("mutual", list[i].mutual);
            jb.key("user");
            svc.emitUserBrief(jb, list[i].user, me);
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- media (profile pictures, covers, post images) --
    srv.post("/api/v1/media", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        std::string mime, b64;
        if (!socialy::splitDataUrl(b.v->strOr("dataUrl"), mime, b64))
            throw web::ApiError(422, "Choose a PNG, JPEG, WebP or GIF image (max ~3 MB).", "dataUrl");
        int id = svc.saveMedia(me, mime, b64);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("id", id);
        jb.endObj();
        res.sendJson(jb.str(), 201);
    });

    srv.get("/api/v1/media/:id", [&svc](web::Request& req, web::Response& res) {
        svc.requireUser(req);
        std::string mime, b64;
        if (!svc.getMedia(atoi(req.param(0).c_str()), mime, b64)) {
            res.status = 404;
            res.sendJson("{\"error\":\"Not found\"}");
            return;
        }
        res.contentType = mime;
        socialy::base64Decode(b64, res.body);
        res.status = 200;
    });

    // ---------------- friend requests -------------------------------
    srv.get("/api/v1/friend-requests", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.key("incoming");
        jb.beginArr();
        for (int i = 0; i < svc.requestCount(); i++) {
            WebRequest* q = svc.requestAt(i);
            if (q->to != me) continue;
            jb.beginObj();
            jb.kv("id", q->id);
            jb.kv("at", (long long)q->at);
            jb.key("user");
            svc.emitUserBrief(jb, svc.userById(q->from), me);
            jb.endObj();
        }
        jb.endArr();
        jb.key("outgoing");
        jb.beginArr();
        for (int i = 0; i < svc.requestCount(); i++) {
            WebRequest* q = svc.requestAt(i);
            if (q->from != me) continue;
            jb.beginObj();
            jb.kv("id", q->id);
            jb.kv("at", (long long)q->at);
            jb.key("user");
            svc.emitUserBrief(jb, svc.userById(q->to), me);
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.post("/api/v1/friend-requests", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        Body b;
        requireBody(req, b);
        int id = svc.sendRequest(me, b.v->strOr("handle"));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.kv("id", id);
        jb.endObj();
        res.sendJson(jb.str(), 201);
    });

    srv.post("/api/v1/friend-requests/:id/accept", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.acceptRequest(me, atoi(req.param(0).c_str()));
        res.sendJson(svc.userJson(svc.userById(me), me));
    });

    srv.post("/api/v1/friend-requests/:id/reject", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.rejectRequest(me, atoi(req.param(0).c_str()));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.del("/api/v1/friend-requests/:id", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.cancelRequest(me, atoi(req.param(0).c_str()));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.post("/api/v1/friends/:handle", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.addFriend(me, req.param(0));
        WebUser* other = svc.userByHandle(req.param(0));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.key("user");
        if (other) svc.emitUserBrief(jb, other, me);
        else jb.null();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.del("/api/v1/friends/:handle", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        svc.removeFriend(me, req.param(0));
        WebUser* other = svc.userByHandle(req.param(0));
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.key("user");
        if (other) svc.emitUserBrief(jb, other, me);
        else jb.null();
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- undo / notifications ------------------------
    srv.post("/api/v1/undo", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        std::string message = svc.undo(me);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("ok", true);
        jb.kv("message", message);
        jb.kv("remaining", svc.undoDepth(me));
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/notifications", [&svc](web::Request& req, web::Response& res) {
        int me = svc.requireUser(req);
        res.sendJson(svc.drainNotifications(me));
    });

    // ---------------- leaderboards (bubble sort) ------------------
    srv.get("/api/v1/leaderboard/users", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        bool desc = req.query("order") != "asc";
        SocialyService::SortResult r;
        svc.sortUsersByFriends(desc, r);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("passes", r.passes);
        jb.kv("swaps", r.swaps);
        jb.kv("descending", desc);
        jb.key("rows");
        jb.beginArr();
        for (int i = 0; i < r.userOrder.size(); i++) {
            jb.beginObj();
            jb.kv("score", r.scores[i]);
            jb.key("user");
            svc.emitUserBrief(jb, r.userOrder[i], me);
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    srv.get("/api/v1/leaderboard/posts", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        bool desc = req.query("order") != "asc";
        SocialyService::SortResult r;
        svc.sortPostsByLikes(desc, r);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("passes", r.passes);
        jb.kv("swaps", r.swaps);
        jb.kv("descending", desc);
        jb.key("rows");
        jb.beginArr();
        for (int i = 0; i < r.postOrder.size(); i++) {
            jb.beginObj();
            jb.kv("score", r.scores[i]);
            jb.key("post");
            svc.emitPost(jb, r.postOrder[i], me);
            jb.endObj();
        }
        jb.endArr();
        jb.endObj();
        res.sendJson(jb.str());
    });

    // ---------------- profile (last: :handle is greedy) -----------
    srv.get("/api/v1/users/:handle", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        WebUser* u = svc.userByHandle(req.param(0));
        if (!u) throw web::ApiError(404, "No member with that username.");
        std::string json = svc.userJson(u, me);
        if (me > 0 && me != u->id) {
            SocialyService::DegreeResult d;
            svc.degrees(me, u->id, d);
            jsonlite::JBuilder jb;
            jb.beginObj();
            jb.kv("degree", d.connected ? d.steps : -1);
            jb.key("path");
            jb.beginArr();
            for (int i = 0; i < d.path.size(); i++) jb.val(d.path[i]);
            jb.endArr();
            jb.endObj();
            std::string extra = jb.str();
            json.pop_back();  // strip trailing '}'
            json += ",\"connection\":";
            json += extra;
            json += "}";
        }
        res.sendJson(json);
    });

    srv.get("/api/v1/users/:handle/degrees", [&svc](web::Request& req, web::Response& res) {
        int me = svc.sessionUser(req);
        WebUser* from = svc.userByHandle(req.param(0));
        WebUser* to = svc.userByHandle(req.query("to"));
        if (!from || !to) throw web::ApiError(404, "Both members must exist.");
        SocialyService::DegreeResult d;
        svc.degrees(from->id, to->id, d);
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("connected", d.connected);
        jb.kv("steps", d.steps);
        jb.key("path");
        jb.beginArr();
        for (int i = 0; i < d.path.size(); i++) jb.val(d.path[i]);
        jb.endArr();
        jb.endObj();
        (void)me;
        res.sendJson(jb.str());
    });
}

}  // namespace socialy
