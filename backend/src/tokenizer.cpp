#include "tokenizer.h"

#include <cctype>

bool tokenize(const std::string& line, std::vector<std::string>& tokens, std::string& error) {
    tokens.clear();
    error.clear();
    std::string token;
    bool inQuotes = false;
    bool started = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '\\' && i + 1 < line.size() && line[i + 1] == '"') {
            token.push_back('"');
            ++i;
            started = true;
        } else if (ch == '"') {
            inQuotes = !inQuotes;
            started = true;
        } else if (!inQuotes && std::isspace(static_cast<unsigned char>(ch))) {
            if (started) {
                tokens.push_back(token);
                token.clear();
                started = false;
            }
        } else {
            token.push_back(ch);
            started = true;
        }
    }
    if (inQuotes) {
        tokens.clear();
        error = "ERROR: unterminated quote";
        return false;
    }
    if (started) tokens.push_back(token);
    return true;
}
