#include "core/json.h"

#include <cmath>
#include <cstdlib>

namespace syd::json
{
const Value* Value::get (std::string_view key) const noexcept
{
    if (type != Type::object)
        return nullptr;
    for (const auto& kv : obj)
        if (kv.first == key)
            return &kv.second;
    return nullptr;
}

namespace
{
struct Parser
{
    std::string_view s;
    std::size_t pos = 0;
    std::string err;
    int depth = 0;

    bool fail (const char* what)
    {
        if (err.empty())
            err = std::string (what) + " at byte " + std::to_string (pos);
        return false;
    }

    void ws()
    {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r'))
            ++pos;
    }

    bool literal (std::string_view word)
    {
        if (s.substr (pos, word.size()) != word)
            return fail ("unexpected token");
        pos += word.size();
        return true;
    }

    static void putUtf8 (std::string& out, uint32_t c)
    {
        if (c < 0x80)
            out += static_cast<char> (c);
        else if (c < 0x800)
        {
            out += static_cast<char> (0xc0 | (c >> 6));
            out += static_cast<char> (0x80 | (c & 0x3f));
        }
        else if (c < 0x10000)
        {
            out += static_cast<char> (0xe0 | (c >> 12));
            out += static_cast<char> (0x80 | ((c >> 6) & 0x3f));
            out += static_cast<char> (0x80 | (c & 0x3f));
        }
        else
        {
            out += static_cast<char> (0xf0 | (c >> 18));
            out += static_cast<char> (0x80 | ((c >> 12) & 0x3f));
            out += static_cast<char> (0x80 | ((c >> 6) & 0x3f));
            out += static_cast<char> (0x80 | (c & 0x3f));
        }
    }

    bool hex4 (uint32_t& c)
    {
        if (pos + 4 > s.size())
            return fail ("short \\u escape");
        c = 0;
        for (int k = 0; k < 4; ++k)
        {
            const char h = s[pos++];
            c <<= 4;
            if (h >= '0' && h <= '9')
                c |= static_cast<uint32_t> (h - '0');
            else if (h >= 'a' && h <= 'f')
                c |= static_cast<uint32_t> (h - 'a' + 10);
            else if (h >= 'A' && h <= 'F')
                c |= static_cast<uint32_t> (h - 'A' + 10);
            else
                return fail ("bad \\u escape");
        }
        return true;
    }

    bool string (std::string& out)
    {
        if (pos >= s.size() || s[pos] != '"')
            return fail ("expected a string");
        ++pos;
        while (pos < s.size() && s[pos] != '"')
        {
            const char ch = s[pos++];
            if (static_cast<unsigned char> (ch) < 0x20)
                return fail ("control character in a string");
            if (ch != '\\')
            {
                out += ch;
                continue;
            }
            if (pos >= s.size())
                return fail ("unterminated escape");
            const char e = s[pos++];
            switch (e)
            {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u':
                {
                    uint32_t c = 0;
                    if (! hex4 (c))
                        return false;
                    if (c >= 0xd800 && c < 0xdc00 && s.substr (pos, 2) == "\\u")
                    {
                        pos += 2;
                        uint32_t lo = 0;
                        if (! hex4 (lo))
                            return false;
                        if (lo < 0xdc00 || lo >= 0xe000)
                            return fail ("bad surrogate pair");
                        c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
                    }
                    putUtf8 (out, c);
                    break;
                }
                default: return fail ("bad escape");
            }
        }
        if (pos >= s.size())
            return fail ("unterminated string");
        ++pos;
        return true;
    }

    bool number (Value& v)
    {
        const std::size_t start = pos;
        if (pos < s.size() && s[pos] == '-')
            ++pos;
        bool frac = false;
        while (pos < s.size())
        {
            const char c = s[pos];
            if (c >= '0' && c <= '9')
                ++pos;
            else if (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-')
            {
                frac = true;
                ++pos;
            }
            else
                break;
        }
        const std::string text (s.substr (start, pos - start));
        if (text.empty() || text == "-")
            return fail ("bad number");
        char* end = nullptr;
        v.type = Value::Type::number;
        v.num = std::strtod (text.c_str(), &end);
        if (end != text.c_str() + text.size() || ! std::isfinite (v.num))
            return fail ("bad number");
        if (! frac && v.num >= -9.0e15 && v.num <= 9.0e15)
        {
            v.isInt = true;
            v.i = std::strtoll (text.c_str(), nullptr, 10);
        }
        return true;
    }

    bool value (Value& v)
    {
        if (++depth > 64)
            return fail ("nesting too deep");
        ws();
        if (pos >= s.size())
            return fail ("unexpected end");
        const char c = s[pos];
        bool ok = true;
        if (c == '{')
        {
            v.type = Value::Type::object;
            ++pos;
            ws();
            if (pos < s.size() && s[pos] == '}')
                ++pos;
            else
                for (;;)
                {
                    ws();
                    std::pair<std::string, Value> kv;
                    if (! string (kv.first))
                        return false;
                    ws();
                    if (pos >= s.size() || s[pos] != ':')
                        return fail ("expected ':'");
                    ++pos;
                    if (! value (kv.second))
                        return false;
                    v.obj.push_back (std::move (kv));
                    ws();
                    if (pos < s.size() && s[pos] == ',')
                    {
                        ++pos;
                        continue;
                    }
                    if (pos < s.size() && s[pos] == '}')
                    {
                        ++pos;
                        break;
                    }
                    return fail ("expected ',' or '}'");
                }
        }
        else if (c == '[')
        {
            v.type = Value::Type::array;
            ++pos;
            ws();
            if (pos < s.size() && s[pos] == ']')
                ++pos;
            else
                for (;;)
                {
                    Value item;
                    if (! value (item))
                        return false;
                    v.arr.push_back (std::move (item));
                    ws();
                    if (pos < s.size() && s[pos] == ',')
                    {
                        ++pos;
                        continue;
                    }
                    if (pos < s.size() && s[pos] == ']')
                    {
                        ++pos;
                        break;
                    }
                    return fail ("expected ',' or ']'");
                }
        }
        else if (c == '"')
        {
            v.type = Value::Type::string;
            ok = string (v.str);
        }
        else if (c == 't')
        {
            v.type = Value::Type::boolean;
            v.b = true;
            ok = literal ("true");
        }
        else if (c == 'f')
        {
            v.type = Value::Type::boolean;
            ok = literal ("false");
        }
        else if (c == 'n')
            ok = literal ("null");
        else
            ok = number (v);
        --depth;
        return ok;
    }
};
} // namespace

bool parse (std::string_view text, Value& out, std::string& error)
{
    Parser p;
    p.s = text;
    out = Value {};
    if (! p.value (out))
    {
        error = p.err;
        return false;
    }
    p.ws();
    if (p.pos != text.size())
    {
        p.fail ("trailing characters");
        error = p.err;
        return false;
    }
    return true;
}
} // namespace syd::json
