#pragma once

#include <map>
#include <string>

struct JsonValue {
    enum class Type { String, Number };
    Type type = Type::String;
    std::string value;
};

// Parses a JSON object whose values are strings or JSON numbers only.
bool parseFlatJsonObject(const std::string& json, std::map<std::string, JsonValue>& values,
                         std::string& error);

// Escapes a UTF-8 string for use as a JSON string value.
std::string escapeJsonString(const std::string& value);
