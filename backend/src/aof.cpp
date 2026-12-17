#include "aof.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>

Aof::Aof(std::string path) : path_(std::move(path)) {
    const std::filesystem::path filePath(path_);
    if (filePath.has_parent_path()) std::filesystem::create_directories(filePath.parent_path());
    std::ofstream create(path_, std::ios::app);
    if (!create) throw std::runtime_error("Unable to open append-only file: " + path_);
}

std::string Aof::quote(const std::string& value) {
    std::string result = "\"";
    for (char ch : value) {
        switch (ch) {
        case '\\': result += "\\\\"; break;
        case '"': result += "\\\""; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default: result += ch; break;
        }
    }
    result += '"';
    return result;
}

void Aof::appendLine(const std::string& line) {
    std::ofstream output(path_, std::ios::app | std::ios::binary);
    if (!output) throw std::runtime_error("Unable to append to file: " + path_);
    output << line << '\n';
    output.flush();
    if (!output) throw std::runtime_error("Unable to flush append-only file: " + path_);
}

void Aof::appendSet(const std::string& key, const std::string& value) {
    appendLine("SET " + quote(key) + " " + quote(value));
}

void Aof::appendDel(const std::string& key) {
    appendLine("DEL " + quote(key));
}

void Aof::appendExpireAt(const std::string& key, long long expiresAtMs) {
    appendLine("EXPIREAT " + quote(key) + " " + std::to_string(expiresAtMs));
}

std::vector<std::string> Aof::replayLines(std::size_t& skippedTruncatedLines) const {
    skippedTruncatedLines = 0;
    std::ifstream input(path_, std::ios::binary);
    if (!input) throw std::runtime_error("Unable to read append-only file: " + path_);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        // A final record without its newline may be only partially written.
        if (input.eof()) {
            ++skippedTruncatedLines;
            break;
        }
        lines.push_back(line);
    }
    return lines;
}
