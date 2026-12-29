// Json.cpp - Port-added: a small JSON reader (see Json.h).

#include "Json.h"
#include "../platform/platform.h"   // plat_file_read_all
#include "../DebugPrint.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

const JsonValue& NullValue()
{
    static const JsonValue v;
    return v;
}

struct Parser {
    const char* p;
    const char* end;
    const char* begin;
    std::string err;

    bool Fail(const char* what)
    {
        if (err.empty()) {
            char buf[96];
            snprintf(buf, sizeof(buf), "%s at byte %d", what, (int)(p - begin));
            err = buf;
        }
        return false;
    }

    void SkipSpace()
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    }

    static void PutUtf8(std::string& s, unsigned cp)
    {
        if (cp < 0x80) {
            s += (char)cp;
        } else if (cp < 0x800) {
            s += (char)(0xC0 | (cp >> 6));
            s += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += (char)(0xE0 | (cp >> 12));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        } else {
            s += (char)(0xF0 | (cp >> 18));
            s += (char)(0x80 | ((cp >> 12) & 0x3F));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool Hex4(unsigned& out)
    {
        if (end - p < 4) return Fail("short \\u escape");
        out = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p++;
            int v = (c >= '0' && c <= '9') ? c - '0'
                  : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                  : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (v < 0) return Fail("bad \\u escape");
            out = (out << 4) | (unsigned)v;
        }
        return true;
    }

    bool ParseString(std::string& s)
    {
        p++;   // opening quote
        while (true) {
            if (p >= end) return Fail("unterminated string");
            char c = *p++;
            if (c == '"') return true;
            if ((unsigned char)c < 0x20) return Fail("control character in string");
            if (c != '\\') {
                s += c;
                continue;
            }
            if (p >= end) return Fail("unterminated escape");
            char e = *p++;
            switch (e) {
            case '"': s += '"'; break;
            case '\\': s += '\\'; break;
            case '/': s += '/'; break;
            case 'b': s += '\b'; break;
            case 'f': s += '\f'; break;
            case 'n': s += '\n'; break;
            case 'r': s += '\r'; break;
            case 't': s += '\t'; break;
            case 'u': {
                unsigned cp;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    unsigned lo;
                    if (!Hex4(lo)) return false;
                    if (lo >= 0xDC00 && lo < 0xE000) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                }
                PutUtf8(s, cp);
                break;
            }
            default:
                return Fail("unknown escape");
            }
        }
    }

    bool ParseValue(JsonValue& v, int depth)
    {
        if (depth > 64) return Fail("nesting too deep");
        SkipSpace();
        if (p >= end) return Fail("unexpected end");
        char c = *p;
        if (c == '{') {
            v.type = JsonValue::Object;
            p++;
            SkipSpace();
            if (p < end && *p == '}') { p++; return true; }
            while (true) {
                SkipSpace();
                if (p >= end || *p != '"') return Fail("expected key");
                std::string key;
                if (!ParseString(key)) return false;
                SkipSpace();
                if (p >= end || *p != ':') return Fail("expected ':'");
                p++;
                JsonValue& member = v.object[key];
                member = JsonValue();
                if (!ParseValue(member, depth + 1)) return false;
                SkipSpace();
                if (p < end && *p == ',') { p++; continue; }
                if (p < end && *p == '}') { p++; return true; }
                return Fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            v.type = JsonValue::Array;
            p++;
            SkipSpace();
            if (p < end && *p == ']') { p++; return true; }
            while (true) {
                v.array.push_back(JsonValue());
                if (!ParseValue(v.array.back(), depth + 1)) return false;
                SkipSpace();
                if (p < end && *p == ',') { p++; continue; }
                if (p < end && *p == ']') { p++; return true; }
                return Fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            v.type = JsonValue::String;
            return ParseString(v.string);
        }
        if (end - p >= 4 && memcmp(p, "true", 4) == 0) {
            v.type = JsonValue::Bool; v.boolean = true; p += 4; return true;
        }
        if (end - p >= 5 && memcmp(p, "false", 5) == 0) {
            v.type = JsonValue::Bool; v.boolean = false; p += 5; return true;
        }
        if (end - p >= 4 && memcmp(p, "null", 4) == 0) {
            v.type = JsonValue::Null; p += 4; return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* s = p;
            if (*p == '-') p++;
            while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' ||
                               *p == '+' || *p == '-')) {
                p++;
            }
            std::string num(s, (size_t)(p - s));
            char* stop = NULL;
            v.type = JsonValue::Number;
            v.number = strtod(num.c_str(), &stop);
            if (stop == num.c_str()) return Fail("bad number");
            return true;
        }
        return Fail("unexpected character");
    }
};

}  // namespace

const JsonValue& JsonValue::operator[](const char* key) const
{
    if (type != Object || key == NULL) return NullValue();
    std::map<std::string, JsonValue>::const_iterator it = object.find(key);
    return it != object.end() ? it->second : NullValue();
}

const JsonValue& JsonValue::at(size_t i) const
{
    if (type != Array || i >= array.size()) return NullValue();
    return array[i];
}

bool Json_Parse(const char* text, size_t size, JsonValue& out, std::string* error)
{
    Parser ps;
    ps.begin = text;
    ps.p = text;
    ps.end = text + size;
    if (size >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF) {
        ps.p += 3;
    }
    out = JsonValue();
    bool ok = ps.ParseValue(out, 0);
    if (ok) {
        ps.SkipSpace();
        if (ps.p != ps.end) ok = ps.Fail("trailing characters");
    }
    if (!ok && error != NULL) *error = ps.err;
    return ok;
}

void Json_AppendString(std::string& out, const std::string& s)
{
    out += '"';
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                snprintf(b, sizeof(b), "\\u%04x", c);
                out += b;
            } else {
                out += (char)c;
            }
        }
    }
    out += '"';
}

bool Json_ParseFile(const char* path, JsonValue& out)
{
    size_t size = 0;
    void* data = plat_file_read_all(path, &size);
    if (data == NULL) return false;
    std::string err;
    const bool ok = Json_Parse((const char*)data, size, out, &err);
    free(data);
    if (!ok) dbg_printf("[json] %s: %s\n", path, err.c_str());
    return ok;
}
