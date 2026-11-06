// A small JSON reader for the preset files (no JUCE, so the core tests can use it).
// Objects keep their key order. Numbers are held as double and, when integral, as
// int64. Not for the audio thread: it allocates.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace syd::json
{
struct Value
{
    enum class Type { null, boolean, number, string, array, object };
    Type type = Type::null;
    bool b = false;
    double num = 0;
    bool isInt = false;
    int64_t i = 0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    bool isObject() const noexcept { return type == Type::object; }
    bool isArray() const noexcept { return type == Type::array; }
    bool isString() const noexcept { return type == Type::string; }
    bool isNumber() const noexcept { return type == Type::number; }
    // Member of an object, or nullptr.
    const Value* get (std::string_view key) const noexcept;
};

// Parses a whole document. On error returns false and sets `error` (with the byte offset).
bool parse (std::string_view text, Value& out, std::string& error);
} // namespace syd::json
