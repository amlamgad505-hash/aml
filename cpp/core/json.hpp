// =====================================================================
//  json.hpp — minimal JSON reader/writer for the SOCIALY HTTP core.
//
//  Deliberately built on the assignment's own DynamicArray so the JSON
//  plumbing does not smuggle in STL containers that the project forbids.
// =====================================================================
#pragma once

#include "prelude.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace jsonlite {

// ---------------------------------------------------------------------
// Value model
// ---------------------------------------------------------------------
struct JVal;

struct JMember {
    std::string key;
    JVal* val = nullptr;
    JMember() {}
};

struct JVal {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;

    bool b = false;
    double num = 0;
    std::string str;
    DynamicArray<JVal*>* arr = nullptr;
    DynamicArray<JMember*>* obj = nullptr;

    JVal() {}
    JVal(const JVal&) = delete;
    JVal& operator=(const JVal&) = delete;

    ~JVal() {
        if (arr) {
            for (int i = 0; i < arr->size(); i++) delete (*arr)[i];
            delete arr;
            arr = nullptr;
        }
        if (obj) {
            for (int i = 0; i < obj->size(); i++) delete (*obj)[i];
            delete obj;
            obj = nullptr;
        }
    }

    bool isObj() const { return type == OBJ; }
    bool isStr() const { return type == STR; }
    bool isNum() const { return type == NUM; }

    // --- object helpers ---------------------------------------------
    JVal* get(const std::string& k) const {
        if (type != OBJ || !obj) return nullptr;
        for (int i = 0; i < obj->size(); i++)
            if ((*obj)[i]->key == k) return (*obj)[i]->val;
        return nullptr;
    }

    std::string strOr(const std::string& k, const std::string& dflt = "") const {
        JVal* v = get(k);
        return (v && v->type == STR) ? v->str : dflt;
    }

    double numOr(const std::string& k, double dflt = 0) const {
        JVal* v = get(k);
        return (v && v->type == NUM) ? v->num : dflt;
    }

    int intOr(const std::string& k, int dflt = 0) const {
        return (int)numOr(k, (double)dflt);
    }

    bool boolOr(const std::string& k, bool dflt = false) const {
        JVal* v = get(k);
        return (v && v->type == BOOL) ? v->b : dflt;
    }

    bool has(const std::string& k) const { return get(k) != nullptr; }

    // --- array helpers ----------------------------------------------
    int size() const {
        if (type == ARR && arr) return arr->size();
        if (type == OBJ && obj) return obj->size();
        return 0;
    }
    JVal* at(int i) const {
        if (type != ARR || !arr || i < 0 || i >= arr->size()) return nullptr;
        return (*arr)[i];
    }
};

// ---------------------------------------------------------------------
// Recursive-descent parser
// ---------------------------------------------------------------------
class JParser {
public:
    static JVal* parse(const std::string& text, std::string* errOut) {
        JParser p(text);
        p.skipWs();
        JVal* v = p.value(0);
        if (!p.ok) {
            if (errOut) *errOut = p.err.empty() ? "invalid JSON" : p.err;
            delete v;
            return nullptr;
        }
        p.skipWs();
        if (p.i != p.s.size()) {
            if (errOut) *errOut = "trailing characters after JSON value";
            delete v;
            return nullptr;
        }
        return v;
    }

private:
    const std::string& s;
    size_t i = 0;
    bool ok = true;
    std::string err;

    explicit JParser(const std::string& t) : s(t) {}

    void fail(const char* msg) {
        if (ok) {
            ok = false;
            err = msg;
        }
    }

    void skipWs() {
        while (i < s.size()) {
            char c = s[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') i++;
            else break;
        }
    }

    bool lit(const char* word) {
        size_t n = strlen(word);
        if (s.compare(i, n, word) != 0) return false;
        i += n;
        return true;
    }

    JVal* value(int depth) {
        if (depth > 64) {
            fail("JSON nested too deeply");
            return nullptr;
        }
        if (!ok) return nullptr;
        skipWs();
        if (i >= s.size()) {
            fail("unexpected end of JSON");
            return nullptr;
        }
        char c = s[i];
        if (c == '{') return object(depth);
        if (c == '[') return array(depth);
        if (c == '"') {
            JVal* v = new JVal();
            v->type = JVal::STR;
            if (!readString(v->str)) {
                delete v;
                return nullptr;
            }
            return v;
        }
        if (c == 't') {
            if (!lit("true")) { fail("bad literal"); return nullptr; }
            JVal* v = new JVal();
            v->type = JVal::BOOL;
            v->b = true;
            return v;
        }
        if (c == 'f') {
            if (!lit("false")) { fail("bad literal"); return nullptr; }
            JVal* v = new JVal();
            v->type = JVal::BOOL;
            v->b = false;
            return v;
        }
        if (c == 'n') {
            if (!lit("null")) { fail("bad literal"); return nullptr; }
            return new JVal();
        }
        if (c == '-' || (c >= '0' && c <= '9')) return number();
        fail("unexpected character");
        return nullptr;
    }

    JVal* number() {
        size_t start = i;
        if (i < s.size() && s[i] == '-') i++;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
        if (i < s.size() && s[i] == '.') {
            i++;
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            i++;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++;
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
        }
        if (i == start) {
            fail("bad number");
            return nullptr;
        }
        std::string tok = s.substr(start, i - start);
        JVal* v = new JVal();
        v->type = JVal::NUM;
        v->num = strtod(tok.c_str(), nullptr);
        return v;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out += (char)cp;
        } else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool hex4(unsigned& out) {
        if (i + 4 > s.size()) return false;
        out = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i + k];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') out |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        i += 4;
        return true;
    }

    bool readString(std::string& out) {
        if (i >= s.size() || s[i] != '"') {
            fail("expected string");
            return false;
        }
        i++;
        out.clear();
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c == '\\') {
                if (i >= s.size()) break;
                char e = s[i++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!hex4(cp)) {
                            fail("bad \\u escape");
                            return false;
                        }
                        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() &&
                            s[i] == '\\' && s[i + 1] == 'u') {
                            size_t save = i;
                            i += 2;
                            unsigned lo = 0;
                            if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                i = save;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        fail("bad escape");
                        return false;
                }
            } else {
                out += c;
            }
        }
        fail("unterminated string");
        return false;
    }

    JVal* array(int depth) {
        i++;  // [
        JVal* v = new JVal();
        v->type = JVal::ARR;
        v->arr = new DynamicArray<JVal*>();
        skipWs();
        if (i < s.size() && s[i] == ']') {
            i++;
            return v;
        }
        while (ok) {
            JVal* item = value(depth + 1);
            if (!ok) break;
            v->arr->push_back(item);
            skipWs();
            if (i < s.size() && s[i] == ',') {
                i++;
                continue;
            }
            if (i < s.size() && s[i] == ']') {
                i++;
                return v;
            }
            fail("expected , or ] in array");
        }
        delete v;
        return nullptr;
    }

    JVal* object(int depth) {
        i++;  // {
        JVal* v = new JVal();
        v->type = JVal::OBJ;
        v->obj = new DynamicArray<JMember*>();
        skipWs();
        if (i < s.size() && s[i] == '}') {
            i++;
            return v;
        }
        while (ok) {
            skipWs();
            std::string key;
            if (!readString(key)) break;
            skipWs();
            if (i >= s.size() || s[i] != ':') {
                fail("expected : in object");
                break;
            }
            i++;
            JVal* item = value(depth + 1);
            if (!ok) break;
            JMember* m = new JMember();
            m->key = key;
            m->val = item;
            v->obj->push_back(m);
            skipWs();
            if (i < s.size() && s[i] == ',') {
                i++;
                continue;
            }
            if (i < s.size() && s[i] == '}') {
                i++;
                return v;
            }
            fail("expected , or } in object");
        }
        delete v;
        return nullptr;
    }
};

// ---------------------------------------------------------------------
// Escaping + builder
// ---------------------------------------------------------------------
inline std::string escape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    out += '"';
    for (size_t k = 0; k < in.size(); k++) {
        unsigned char c = (unsigned char)in[k];
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    out += '"';
    return out;
}

// Streaming JSON writer. Tracks commas with a stack of "first element" flags.
class JBuilder {
public:
    JBuilder& beginObj() {
        pre();
        out += '{';
        first.push_back(true);
        return *this;
    }
    JBuilder& endObj() {
        out += '}';
        if (!first.empty()) first.pop_back();
        return *this;
    }
    JBuilder& beginArr() {
        pre();
        out += '[';
        first.push_back(true);
        return *this;
    }
    JBuilder& endArr() {
        out += ']';
        if (!first.empty()) first.pop_back();
        return *this;
    }

    JBuilder& key(const std::string& k) {
        pre();
        out += escape(k);
        out += ':';
        pendingKey = true;
        return *this;
    }

    JBuilder& val(const std::string& v) {
        pre();
        out += escape(v);
        return *this;
    }
    JBuilder& val(const char* v) {
        pre();
        out += escape(std::string(v ? v : ""));
        return *this;
    }
    JBuilder& val(int v) {
        pre();
        out += std::to_string(v);
        return *this;
    }
    JBuilder& val(long long v) {
        pre();
        out += std::to_string(v);
        return *this;
    }
    JBuilder& val(double v) {
        pre();
        if (!std::isfinite(v)) {
            out += "null";
            return *this;
        }
        char buf[40];
        snprintf(buf, sizeof buf, "%.2f", v);
        out += buf;
        return *this;
    }
    JBuilder& val(bool v) {
        pre();
        out += v ? "true" : "false";
        return *this;
    }
    JBuilder& null() {
        pre();
        out += "null";
        return *this;
    }

    JBuilder& kv(const std::string& k, const std::string& v) { return key(k).val(v); }
    JBuilder& kv(const std::string& k, const char* v) { return key(k).val(v); }
    JBuilder& kv(const std::string& k, int v) { return key(k).val(v); }
    JBuilder& kv(const std::string& k, long long v) { return key(k).val(v); }
    JBuilder& kv(const std::string& k, double v) { return key(k).val(v); }
    JBuilder& kv(const std::string& k, bool v) { return key(k).val(v); }

    // Embed an already-serialized JSON fragment.
    JBuilder& raw(const std::string& fragment) {
        pre();
        out += fragment;
        return *this;
    }

    const std::string& str() const { return out; }

private:
    std::string out;
    DynamicArray<bool> first;
    bool pendingKey = false;

    void pre() {
        if (pendingKey) {
            pendingKey = false;
            return;
        }
        if (!first.empty()) {
            int top = first.size() - 1;
            if (!first[top]) out += ',';
            first[top] = false;
        }
    }
};

}  // namespace jsonlite
