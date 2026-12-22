#include "json_util.h"

#include <cctype>
#include <cstdint>

namespace {
class Parser {
public:
    explicit Parser(const std::string& input) : input_(input) {}

    bool parse(std::map<std::string, JsonValue>& values, std::string& error) {
        skipSpace();
        if (!consume('{')) return fail(error, "Expected a JSON object");
        skipSpace();
        if (consume('}')) return finish(values, error);
        while (position_ < input_.size()) {
            std::string key;
            if (!parseString(key)) return fail(error, "Expected a quoted property name");
            skipSpace();
            if (!consume(':')) return fail(error, "Expected ':' after property name");
            skipSpace();
            JsonValue value;
            if (peek() == '"') {
                value.type = JsonValue::Type::String;
                if (!parseString(value.value)) return fail(error, "Invalid JSON string value");
            } else {
                value.type = JsonValue::Type::Number;
                if (!parseNumber(value.value)) return fail(error, "Expected a string or number value");
            }
            if (!values.emplace(std::move(key), std::move(value)).second)
                return fail(error, "Duplicate JSON property");
            skipSpace();
            if (consume('}')) return finish(values, error);
            if (!consume(',')) return fail(error, "Expected ',' or '}'");
            skipSpace();
        }
        return fail(error, "Unterminated JSON object");
    }

private:
    char peek() const { return position_ < input_.size() ? input_[position_] : '\0'; }
    bool consume(char expected) {
        if (peek() != expected) return false;
        ++position_;
        return true;
    }
    void skipSpace() {
        while (position_ < input_.size() &&
               std::isspace(static_cast<unsigned char>(input_[position_]))) ++position_;
    }
    bool fail(std::string& error, const std::string& message) const {
        error = message;
        return false;
    }
    bool finish(std::map<std::string, JsonValue>&, std::string& error) {
        skipSpace();
        return position_ == input_.size() ? true : fail(error, "Unexpected content after JSON object");
    }
    static void appendUtf8(std::string& output, std::uint32_t codepoint) {
        if (codepoint <= 0x7f) output.push_back(static_cast<char>(codepoint));
        else if (codepoint <= 0x7ff) {
            output.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else if (codepoint <= 0xffff) {
            output.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else {
            output.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
    }
    bool hex4(std::uint32_t& value) {
        if (position_ + 4 > input_.size()) return false;
        value = 0;
        for (int i = 0; i < 4; ++i) {
            const char ch = input_[position_++];
            value <<= 4;
            if (ch >= '0' && ch <= '9') value |= static_cast<unsigned>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') value |= static_cast<unsigned>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') value |= static_cast<unsigned>(ch - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool parseString(std::string& result) {
        if (!consume('"')) return false;
        result.clear();
        while (position_ < input_.size()) {
            const unsigned char ch = static_cast<unsigned char>(input_[position_++]);
            if (ch == '"') return true;
            if (ch < 0x20) return false;
            if (ch != '\\') {
                result.push_back(static_cast<char>(ch));
                continue;
            }
            if (position_ >= input_.size()) return false;
            const char escaped = input_[position_++];
            switch (escaped) {
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'b': result.push_back('\b'); break;
            case 'f': result.push_back('\f'); break;
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': {
                std::uint32_t codepoint = 0;
                if (!hex4(codepoint)) return false;
                if (codepoint >= 0xd800 && codepoint <= 0xdbff) {
                    if (position_ + 2 > input_.size() || input_[position_] != '\\' || input_[position_ + 1] != 'u') return false;
                    position_ += 2;
                    std::uint32_t low = 0;
                    if (!hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
                    codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
                } else if (codepoint >= 0xdc00 && codepoint <= 0xdfff) return false;
                appendUtf8(result, codepoint);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool parseNumber(std::string& number) {
        const auto begin = position_;
        consume('-');
        if (consume('0')) {
            if (std::isdigit(static_cast<unsigned char>(peek()))) return false;
        } else {
            if (peek() < '1' || peek() > '9') return false;
            while (std::isdigit(static_cast<unsigned char>(peek()))) ++position_;
        }
        if (consume('.')) {
            if (!std::isdigit(static_cast<unsigned char>(peek()))) return false;
            while (std::isdigit(static_cast<unsigned char>(peek()))) ++position_;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++position_;
            if (peek() == '+' || peek() == '-') ++position_;
            if (!std::isdigit(static_cast<unsigned char>(peek()))) return false;
            while (std::isdigit(static_cast<unsigned char>(peek()))) ++position_;
        }
        number = input_.substr(begin, position_ - begin);
        return !number.empty();
    }

    const std::string& input_;
    std::size_t position_ = 0;
};
}

bool parseFlatJsonObject(const std::string& json, std::map<std::string, JsonValue>& values,
                         std::string& error) {
    values.clear();
    error.clear();
    return Parser(json).parse(values, error);
}

std::string escapeJsonString(const std::string& value) {
    static const char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size());
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (ch < 0x20) {
                result += "\\u00";
                result.push_back(hex[(ch >> 4) & 0x0f]);
                result.push_back(hex[ch & 0x0f]);
            } else result.push_back(static_cast<char>(ch));
        }
    }
    return result;
}
