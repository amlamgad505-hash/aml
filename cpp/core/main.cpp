// =====================================================================
//  main.cpp — entry point of the SOCIALY native core.
//
//  Build:  make -C cpp/core
//  Run:    ./cpp/core/socialy_core            (HTTP on 0.0.0.0:8081)
//          ./cpp/core/socialy_core --console  (original assignment menu)
//          ./cpp/core/socialy_core --selftest (scripted regression run)
// =====================================================================
#include "prelude.hpp"

#include "http.hpp"
#include "routes.hpp"
#include "service.hpp"
#include "store.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

// ---------------------------------------------------------------------
// Scripted regression: exercises the original structures through the
// web service without touching a socket. Used by `make selftest`.
// ---------------------------------------------------------------------
static int selfTest() {
    socialy::SocialyService svc(nullptr);
    int failures = 0;
    auto check = [&failures](const char* name, bool cond) {
        printf("%s %s\n", cond ? "PASS" : "FAIL", name);
        if (!cond) failures++;
    };

    int sara = svc.createUser("sara", "Sara", "password123", nullptr, "member@socialy.test");
    int ahmed = svc.createUser("ahmed", "Ahmed", "password123", nullptr, "member@socialy.test");
    int mona = svc.createUser("mona", "Mona", "password123", nullptr, "member@socialy.test");
    int omar = svc.createUser("omar", "Omar", "password123", nullptr, "member@socialy.test");
    check("signup creates 4 users", svc.users.size() == 4);
    check("hash table finds handle", svc.userByHandle("SARA") != nullptr);
    check("duplicate handle rejected", [] {
        socialy::SocialyService s(nullptr);
        s.createUser("dup", "Dup", "password123", nullptr, "member@socialy.test");
        try {
            s.createUser("dup", "Dup2", "password123", nullptr, "member@socialy.test");
            return false;
        } catch (const web::ApiError& e) {
            return e.status == 409;
        }
    }());

    svc.addFriend(sara, "ahmed");
    svc.addFriend(ahmed, "mona");
    svc.addFriend(mona, "omar");
    check("graph edge added", svc.areFriends(sara, ahmed));
    check("graph is symmetric", svc.areFriends(ahmed, sara));
    check("self friend rejected", [&] {
        try {
            svc.addFriend(sara, "sara");
            return false;
        } catch (const web::ApiError& e) {
            return e.status == 422;
        }
    }());

    int p1 = svc.createPost(sara, "First post from Sara", "test");
    int p2 = svc.createPost(ahmed, "Ahmed writes too", "test");
    svc.toggleLike(ahmed, p1, true);
    svc.toggleLike(mona, p1, true);
    svc.addComment(ahmed, p1, "Nice one");
    check("post ids are distinct", p1 != p2);
    check("linked list of likes", svc.postById(p1)->likes.size() == 2);
    check("comment stored", svc.postById(p1)->comments.size() == 1);

    DynamicArray<socialy::WebPost*> feed;
    svc.feed(ahmed, 20, feed);
    bool feedHasFriendPost = false;
    for (int i = 0; i < feed.size(); i++)
        if (feed[i]->id == p1) feedHasFriendPost = true;
    check("feed contains friend post", feedHasFriendPost);

    DynamicArray<socialy::WebPost*> trend;
    svc.trending(3, trend);
    check("max heap ranks liked post first", trend.size() > 0 && trend[0]->id == p1);

    DynamicArray<socialy::WebUser*> pop;
    svc.popular(4, pop);
    check("popular users non-empty", pop.size() == 4);

    socialy::SocialyService::DegreeResult deg;
    svc.degrees(sara, omar, deg);
    check("BFS finds 3-step path", deg.connected && deg.steps == 3);
    check("BFS path endpoints", deg.path.size() == 4 && deg.path[0] == "sara" &&
                                    deg.path[deg.path.size() - 1] == "omar");

    DynamicArray<socialy::SocialyService::Component*> comps;
    svc.components(comps);
    check("DFS finds single component", comps.size() == 1 && comps[0]->handles->size() == 4);

    DynamicArray<std::string> ac;
    svc.autocomplete("sa", 5, ac);
    check("trie autocomplete finds sara", ac.size() == 1 && ac[0] == "sara");

    DynamicArray<std::string> dir;
    svc.directory(dir);
    check("BST directory is sorted", dir.size() == 4 && dir[0] == "ahmed" && dir[3] == "sara");

    socialy::SocialyService::SortResult sorted;
    svc.sortUsersByFriends(true, sorted);
    check("bubble sort ran passes", sorted.passes > 0);
    check("bubble sort ranks by friends", sorted.scores[0] >= sorted.scores[sorted.scores.size() - 1]);

    socialy::SocialyService::SearchResult found;
    svc.searchUsers("sar", found);
    check("linear search counts comparisons", found.comparisons == 4);
    check("linear search finds one", found.users.size() == 1);

    int before = svc.postById(p1)->comments.size();
    std::string msg = svc.undo(ahmed);
    check("undo removed the comment", svc.postById(p1)->comments.size() == before - 1);
    check("undo message mentions post", msg.find("#") != std::string::npos);

    svc.editPost(sara, p1, "Edited content");
    check("edit post works", svc.postById(p1)->content == "Edited content");
    svc.undo(sara);
    check("undo restores edit", svc.postById(p1)->content == "First post from Sara");

    svc.deletePost(ahmed, p2);
    check("delete post hides it", svc.postById(p2) == nullptr);

    int who = svc.login("sara", "password123");
    check("login returns the right id", who == sara);
    check("wrong password rejected", [&] {
        try {
            svc.login("sara", "wrongpass");
            return false;
        } catch (const web::ApiError& e) {
            return e.status == 401;
        }
    }());

    svc.removeFriend(sara, "ahmed");
    check("remove friend drops edge", !svc.areFriends(sara, ahmed));
    svc.undo(sara);
    check("undo restores friendship", svc.areFriends(sara, ahmed));

    svc.toggleLike(ahmed, p1, false);
    check("unlike removes like", svc.postById(p1)->likes.size() == 1);

    printf("\n%s — %d failure(s)\n", failures == 0 ? "SELFTEST OK" : "SELFTEST FAILED", failures);
    return failures == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
    std::string arg1 = argc > 1 ? std::string(argv[1]) : std::string();

    if (arg1 == "--console") return socialy_legacy_main();
    if (arg1 == "--selftest") return selfTest();

    int port = 8081;
    if (const char* p = getenv("CORE_PORT")) port = atoi(p);
    if (arg1 == "--port" && argc > 2) port = atoi(argv[2]);

    // Persistence: PostgreSQL when DATABASE_URL is set, otherwise the embedded
    // SQLite database that ships with the app (default data/socialy.db).
    data::Store pg;
    data::SqliteStore lite;
    data::Db* db = nullptr;
    const char* dsn = getenv("DATABASE_URL");
    if (dsn && *dsn) {
        if (!pg.connect(dsn)) {
            fprintf(stderr, "[core] DATABASE_URL is set but connecting failed: %s\n", pg.error().c_str());
            return 1;
        }
        db = &pg;
    } else {
        const char* path = getenv("SOCIALY_DB");
        std::string file = (path && *path) ? path : "data/socialy.db";
        if (!lite.connect(file)) {
            fprintf(stderr, "[core] could not open %s: %s\n", file.c_str(), lite.error().c_str());
            return 1;
        }
        db = &lite;
    }

    socialy::SocialyService svc(db);
    svc.load();

    web::Server server;
    socialy::registerRoutes(server, svc);

    fprintf(stderr, "[core] SOCIALY core ready — storage=%s\n", svc.storageMode().c_str());
    if (!server.listenAndServe(port)) return 1;
    return 0;
}
