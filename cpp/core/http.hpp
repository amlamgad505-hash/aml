// =====================================================================
//  http.hpp — a small HTTP/1.1 server written from scratch (POSIX sockets
//  + poll). No third-party networking library: the assignment forbids
//  leaning on containers/abstractions we did not implement, so the core
//  owns its own request parsing and routing.
// =====================================================================
#pragma once

#include "prelude.hpp"
#include "json.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace web {

// ---------------------------------------------------------------------
// Percent decoding
// ---------------------------------------------------------------------
inline std::string urlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        char c = in[i];
        if (c == '+') {
            out += ' ';
        } else if (c == '%' && i + 2 < in.size()) {
            auto hex = [](char h) -> int {
                if (h >= '0' && h <= '9') return h - '0';
                if (h >= 'a' && h <= 'f') return h - 'a' + 10;
                if (h >= 'A' && h <= 'F') return h - 'A' + 10;
                return -1;
            };
            int hi = hex(in[i + 1]), lo = hex(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += (char)((hi << 4) | lo);
                i += 2;
            } else {
                out += c;
            }
        } else {
            out += c;
        }
    }
    return out;
}

inline std::string lowerAscii(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); i++) {
        char c = r[i];
        if (c >= 'A' && c <= 'Z') r[i] = (char)(c - 'A' + 'a');
    }
    return r;
}

inline std::string trimCopy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

// ---------------------------------------------------------------------
// Request / Response
// ---------------------------------------------------------------------
struct Request {
    std::string method;
    std::string path;
    std::string rawQuery;
    std::string body;
    std::string remoteAddr;

    DynamicArray<std::string> pathParams;
    DynamicArray<std::string> headerNames;
    DynamicArray<std::string> headerVals;

    std::string header(const std::string& name) const {
        std::string want = lowerAscii(name);
        for (int i = 0; i < headerNames.size(); i++)
            if (lowerAscii(headerNames[i]) == want) return headerVals[i];
        return "";
    }

    std::string param(int i) const {
        if (i < 0 || i >= pathParams.size()) return "";
        return pathParams[i];
    }

    std::string query(const std::string& name) const {
        std::string want = lowerAscii(name);
        size_t pos = 0;
        while (pos <= rawQuery.size()) {
            size_t amp = rawQuery.find('&', pos);
            std::string pair = rawQuery.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
            if (!pair.empty()) {
                size_t eq = pair.find('=');
                std::string k = lowerAscii(urlDecode(pair.substr(0, eq)));
                if (k == want)
                    return eq == std::string::npos ? std::string() : urlDecode(pair.substr(eq + 1));
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
        return "";
    }

    std::string cookie(const std::string& name) const {
        std::string raw = header("cookie");
        size_t pos = 0;
        while (pos < raw.size()) {
            size_t semi = raw.find(';', pos);
            std::string part = trimCopy(raw.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos));
            size_t eq = part.find('=');
            if (eq != std::string::npos && part.substr(0, eq) == name) return part.substr(eq + 1);
            if (semi == std::string::npos) break;
            pos = semi + 1;
        }
        return "";
    }
};

struct Response {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body = "{}";
    std::string setCookie;

    void sendJson(const std::string& s, int code = 200) {
        status = code;
        contentType = "application/json; charset=utf-8";
        body = s;
    }

    void fail(int code, const std::string& message, const std::string& field = "") {
        jsonlite::JBuilder jb;
        jb.beginObj();
        jb.kv("error", message);
        if (!field.empty()) jb.kv("field", field);
        jb.endObj();
        status = code;
        contentType = "application/json; charset=utf-8";
        body = jb.str();
    }
};

struct ApiError {
    int status;
    std::string message;
    std::string field;
    ApiError(int s, const std::string& m, const std::string& f = "") : status(s), message(m), field(f) {}
};

// ---------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------
using Handler = std::function<void(Request&, Response&)>;

class Server {
public:
    void get(const std::string& p, Handler h) { add("GET", p, h); }
    void post(const std::string& p, Handler h) { add("POST", p, h); }
    void patch(const std::string& p, Handler h) { add("PATCH", p, h); }
    void del(const std::string& p, Handler h) { add("DELETE", p, h); }

    bool listenAndServe(int port) {
        signal(SIGPIPE, SIG_IGN);

        int srv = socket(AF_INET, SOCK_STREAM, 0);
        if (srv < 0) {
            fprintf(stderr, "[core] socket() failed: %s\n", strerror(errno));
            return false;
        }
        int one = 1;
        setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons((uint16_t)port);

        if (bind(srv, (sockaddr*)&addr, sizeof addr) < 0) {
            fprintf(stderr, "[core] bind(%d) failed: %s\n", port, strerror(errno));
            close(srv);
            return false;
        }
        if (listen(srv, 128) < 0) {
            fprintf(stderr, "[core] listen failed: %s\n", strerror(errno));
            close(srv);
            return false;
        }

        fprintf(stderr, "[core] SOCIALY C++ core listening on 0.0.0.0:%d (%d routes)\n", port, routes.size());
        fflush(stderr);

        for (;;) {
            pollfd pfd{srv, POLLIN, 0};
            int pr = poll(&pfd, 1, 1000);
            if (pr < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (pr == 0) continue;

            sockaddr_in cli{};
            socklen_t clen = sizeof cli;
            int fd = accept(srv, (sockaddr*)&cli, &clen);
            if (fd < 0) {
                if (errno == EINTR || errno == EAGAIN) continue;
                continue;
            }
            char ip[64] = {0};
            inet_ntop(AF_INET, &cli.sin_addr, ip, sizeof ip);
            serveOne(fd, ip);
            close(fd);
        }
        close(srv);
        return true;
    }

private:
    struct Route {
        std::string method;
        std::string pattern;
        Handler handler;
    };
    DynamicArray<Route*> routes;

    void add(const std::string& m, const std::string& p, Handler h) {
        Route* r = new Route();
        r->method = m;
        r->pattern = p;
        r->handler = h;
        routes.push_back(r);
    }

    static void split(const std::string& path, DynamicArray<std::string>& out) {
        std::string cur;
        for (size_t i = 0; i < path.size(); i++) {
            if (path[i] == '/') {
                if (!cur.empty()) {
                    out.push_back(cur);
                    cur.clear();
                }
            } else {
                cur += path[i];
            }
        }
        if (!cur.empty()) out.push_back(cur);
    }

    bool matchRoute(const std::string& method, const std::string& path, Request& req, Handler& out) {
        DynamicArray<std::string> actual;
        split(path, actual);

        for (int i = 0; i < routes.size(); i++) {
            Route* r = routes[i];
            if (r->method != method) continue;

            DynamicArray<std::string> pat;
            split(r->pattern, pat);
            if (pat.size() != actual.size()) continue;

            DynamicArray<std::string> params;
            bool ok = true;
            for (int k = 0; k < pat.size(); k++) {
                if (!pat[k].empty() && pat[k][0] == ':') {
                    params.push_back(urlDecode(actual[k]));
                } else if (pat[k] != actual[k]) {
                    ok = false;
                    break;
                }
            }
            if (!ok) continue;

            for (int k = 0; k < params.size(); k++) req.pathParams.push_back(params[k]);
            out = r->handler;
            return true;
        }
        return false;
    }

    // Reads until the request head is complete, then the declared body.
    bool readRequest(int fd, Request& req, std::string& leftover) {
        std::string buf;
        char chunk[8192];
        size_t headEnd = std::string::npos;

        for (int guard = 0; guard < 256; guard++) {
            pollfd pfd{fd, POLLIN, 0};
            int pr = poll(&pfd, 1, 15000);
            if (pr <= 0) return false;
            ssize_t n = recv(fd, chunk, sizeof chunk, 0);
            if (n <= 0) return false;
            buf.append(chunk, (size_t)n);

            if (headEnd == std::string::npos) {
                headEnd = buf.find("\r\n\r\n");
                if (headEnd == std::string::npos) {
                    if (buf.size() > 64 * 1024) return false;
                    continue;
                }
            }
            if (headEnd != std::string::npos) {
                std::string head = buf.substr(0, headEnd);
                size_t cl = 0;
                size_t p = head.find("content-length:");
                if (p == std::string::npos) p = head.find("Content-Length:");
                if (p != std::string::npos) {
                    size_t eol = head.find("\r\n", p);
                    std::string num = trimCopy(head.substr(p + 15, eol == std::string::npos ? std::string::npos : eol - p - 15));
                    cl = (size_t)strtoull(num.c_str(), nullptr, 10);
                }
                if (cl > 1024 * 1024) return false;
                size_t have = buf.size() - (headEnd + 4);
                if (have >= cl) {
                    parseHead(head, req);
                    req.body = buf.substr(headEnd + 4, cl);
                    leftover = buf.substr(headEnd + 4 + cl);
                    return true;
                }
            }
        }
        return false;
    }

    void parseHead(const std::string& head, Request& req) {
        size_t eol = head.find("\r\n");
        std::string line = eol == std::string::npos ? head : head.substr(0, eol);

        size_t s1 = line.find(' ');
        size_t s2 = s1 == std::string::npos ? std::string::npos : line.find(' ', s1 + 1);
        if (s1 == std::string::npos) {
            req.method = "GET";
            req.path = "/";
        } else {
            req.method = line.substr(0, s1);
            std::string target = s2 == std::string::npos ? line.substr(s1 + 1) : line.substr(s1 + 1, s2 - s1 - 1);
            size_t q = target.find('?');
            if (q == std::string::npos) {
                req.path = target;
            } else {
                req.path = target.substr(0, q);
                req.rawQuery = target.substr(q + 1);
            }
        }
        if (req.path.size() > 1 && req.path[req.path.size() - 1] == '/')
            req.path = req.path.substr(0, req.path.size() - 1);

        size_t pos = (eol == std::string::npos) ? head.size() : eol + 2;
        while (pos < head.size()) {
            size_t e = head.find("\r\n", pos);
            std::string h = head.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
            size_t colon = h.find(':');
            if (colon != std::string::npos) {
                req.headerNames.push_back(trimCopy(h.substr(0, colon)));
                req.headerVals.push_back(trimCopy(h.substr(colon + 1)));
            }
            if (e == std::string::npos) break;
            pos = e + 2;
        }
    }

    static const char* statusText(int code) {
        switch (code) {
            case 200: return "OK";
            case 201: return "Created";
            case 204: return "No Content";
            case 400: return "Bad Request";
            case 401: return "Unauthorized";
            case 403: return "Forbidden";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 409: return "Conflict";
            case 413: return "Payload Too Large";
            case 422: return "Unprocessable Entity";
            case 429: return "Too Many Requests";
            case 500: return "Internal Server Error";
            case 503: return "Service Unavailable";
            default: return "OK";
        }
    }

    void serveOne(int fd, const std::string& ip) {
        Request req;
        req.remoteAddr = ip;
        std::string leftover;
        Response res;

        if (!readRequest(fd, req, leftover)) {
            res.fail(400, "Malformed or incomplete HTTP request.");
            writeResponse(fd, req, res);
            return;
        }

        Handler handler;
        if (!matchRoute(req.method, req.path, req, handler)) {
            res.fail(404, "No route for " + req.method + " " + req.path);
            writeResponse(fd, req, res);
            return;
        }

        try {
            handler(req, res);
        } catch (const ApiError& e) {
            res.fail(e.status, e.message, e.field);
        } catch (const std::exception& e) {
            fprintf(stderr, "[core] handler exception: %s\n", e.what());
            res.fail(500, "Internal error.");
        } catch (...) {
            res.fail(500, "Internal error.");
        }
        writeResponse(fd, req, res);
    }

    void writeResponse(int fd, const Request& req, const Response& res) {
        std::string out;
        out.reserve(res.body.size() + 256);
        out += "HTTP/1.1 ";
        out += std::to_string(res.status);
        out += ' ';
        out += statusText(res.status);
        out += "\r\nContent-Type: ";
        out += res.contentType;
        out += "\r\nContent-Length: ";
        out += std::to_string(res.body.size());
        out += "\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n";
        out += "Cache-Control: no-store\r\n";
        if (!res.setCookie.empty()) {
            out += "Set-Cookie: ";
            out += res.setCookie;
            out += "\r\n";
        }
        if (req.method == "HEAD") out += "Allow: GET, POST, PATCH, DELETE\r\n";
        out += "\r\n";
        if (req.method != "HEAD") out += res.body;

        size_t sent = 0;
        while (sent < out.size()) {
            ssize_t n = send(fd, out.data() + sent, out.size() - sent, MSG_NOSIGNAL);
            if (n <= 0) break;
            sent += (size_t)n;
        }
    }
};

}  // namespace web
