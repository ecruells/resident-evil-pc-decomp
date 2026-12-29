// Json.h - Port-added: a small JSON reader for the locale files
//
// Only what docs/LOCALIZATION.md's files need: a DOM of objects, arrays,
// strings (UTF-8, with \uXXXX and surrogate pairs decoded to UTF-8), numbers,
// booleans and null. Read-only; no writer. A UTF-8 BOM at the start is
// skipped (Windows editors add one). On a syntax error Json_Parse returns
// false and says where in `error`.
#pragma once
#include <map>
#include <string>
#include <vector>

struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<JsonValue> array;
    std::map<std::string, JsonValue> object;

    bool IsNull() const { return type == Null; }
    bool IsString() const { return type == String; }
    bool IsArray() const { return type == Array; }
    bool IsObject() const { return type == Object; }
    bool IsNumber() const { return type == Number; }

    // The member `key` of an object, or a shared null value.
    const JsonValue& operator[](const char* key) const;
    // Element `i` of an array, or a shared null value.
    const JsonValue& at(size_t i) const;
    // The string, or `fallback` when this is not a string.
    const char* str(const char* fallback = "") const
    {
        return type == String ? string.c_str() : fallback;
    }
};

bool Json_Parse(const char* text, size_t size, JsonValue& out, std::string* error = NULL);

// Reads and parses a whole file (path already normalized). False when the file
// is missing or not valid JSON; a parse error is logged with the path.
bool Json_ParseFile(const char* path, JsonValue& out);

// Appends `s` (UTF-8) to `out` as a quoted JSON string. Non-ASCII is kept as
// UTF-8; quotes, backslashes and control characters are escaped.
void Json_AppendString(std::string& out, const std::string& s);
