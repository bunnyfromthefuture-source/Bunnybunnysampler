// Minimal JSON reader (no external dependencies). Enough for the Samples94 map.
#pragma once
#include <string>
#include <algorithm>
#include <vector>
#include <utility>
#include <cstdlib>
#include <cstring>

namespace s94
{
struct Json
{
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double num = 0;
    bool boolean = false;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* find (const char* key) const
    {
        for (auto& kv : obj) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    double getNum (const char* key, double def = 0) const
    { auto* j = find (key); return (j && j->type == Number) ? j->num : def; }
    int getInt (const char* key, int def = 0) const { return (int) getNum (key, def); }
    bool getBool (const char* key, bool def = false) const
    { auto* j = find (key); return (j && j->type == Bool) ? j->boolean : def; }
    std::string getStr (const char* key, const std::string& def = {}) const
    { auto* j = find (key); return (j && j->type == String) ? j->str : def; }
    const std::vector<Json>& getArr (const char* key) const
    { static const std::vector<Json> empty; auto* j = find (key); return (j && j->type == Array) ? j->arr : empty; }

    // ---- parser ------------------------------------------------------------
    static bool parse (const char* text, size_t len, Json& out)
    {
        Parser p { text, text + len };
        p.ws();
        if (! p.value (out)) return false;
        return true;
    }

private:
    struct Parser
    {
        const char* c; const char* e;
        void ws() { while (c < e && (*c == ' ' || *c == '\n' || *c == '\r' || *c == '\t')) ++c; }
        static void putUtf8 (std::string& s, unsigned cp)
        {
            if (cp < 0x80) s += (char) cp;
            else if (cp < 0x800) { s += (char) (0xC0 | (cp >> 6)); s += (char) (0x80 | (cp & 63)); }
            else if (cp < 0x10000) { s += (char) (0xE0 | (cp >> 12)); s += (char) (0x80 | ((cp >> 6) & 63)); s += (char) (0x80 | (cp & 63)); }
            else { s += (char) (0xF0 | (cp >> 18)); s += (char) (0x80 | ((cp >> 12) & 63)); s += (char) (0x80 | ((cp >> 6) & 63)); s += (char) (0x80 | (cp & 63)); }
        }
        bool str (std::string& s)
        {
            if (c >= e || *c != '"') return false;
            ++c;
            while (c < e && *c != '"')
            {
                if (*c == '\\')
                {
                    if (++c >= e) return false;
                    switch (*c)
                    {
                        case 'n': s += '\n'; break; case 't': s += '\t'; break; case 'r': s += '\r'; break;
                        case 'b': s += '\b'; break; case 'f': s += '\f'; break;
                        case 'u':
                        {
                            if (e - c < 5) return false;
                            unsigned cp = (unsigned) strtoul (std::string (c + 1, c + 5).c_str(), nullptr, 16);
                            putUtf8 (s, cp); c += 4; break;
                        }
                        default: s += *c; break;
                    }
                    ++c;
                }
                else s += *c++;
            }
            if (c >= e) return false;
            ++c;
            return true;
        }
        bool value (Json& v)
        {
            ws();
            if (c >= e) return false;
            if (*c == '{')
            {
                v.type = Object; ++c; ws();
                if (c < e && *c == '}') { ++c; return true; }
                for (;;)
                {
                    ws(); std::string k; if (! str (k)) return false;
                    ws(); if (c >= e || *c != ':') return false; ++c;
                    Json child; if (! value (child)) return false;
                    v.obj.emplace_back (std::move (k), std::move (child));
                    ws(); if (c >= e) return false;
                    if (*c == ',') { ++c; continue; }
                    if (*c == '}') { ++c; return true; }
                    return false;
                }
            }
            if (*c == '[')
            {
                v.type = Array; ++c; ws();
                if (c < e && *c == ']') { ++c; return true; }
                for (;;)
                {
                    Json child; if (! value (child)) return false;
                    v.arr.push_back (std::move (child));
                    ws(); if (c >= e) return false;
                    if (*c == ',') { ++c; continue; }
                    if (*c == ']') { ++c; return true; }
                    return false;
                }
            }
            if (*c == '"') { v.type = String; return str (v.str); }
            if (e - c >= 4 && ! strncmp (c, "true", 4)) { v.type = Bool; v.boolean = true; c += 4; return true; }
            if (e - c >= 5 && ! strncmp (c, "false", 5)) { v.type = Bool; v.boolean = false; c += 5; return true; }
            if (e - c >= 4 && ! strncmp (c, "null", 4)) { v.type = Null; c += 4; return true; }
            char* end = nullptr;
            std::string tmp (c, (size_t) std::min<ptrdiff_t> (e - c, 40));
            double d = strtod (tmp.c_str(), &end);
            if (end == tmp.c_str()) return false;
            c += (end - tmp.c_str());
            v.type = Number; v.num = d;
            return true;
        }
    };
};
} // namespace s94
