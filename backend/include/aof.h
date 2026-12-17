#pragma once

#include <string>
#include <vector>

// Owns the append-only log file; callers serialize access with the Store mutex.
class Aof {
public:
    explicit Aof(std::string path);
    void appendSet(const std::string& key, const std::string& value);
    void appendDel(const std::string& key);
    void appendExpireAt(const std::string& key, long long expiresAtMs);
    std::vector<std::string> replayLines(std::size_t& skippedTruncatedLines) const;
    const std::string& path() const { return path_; }

private:
    void appendLine(const std::string& line);
    static std::string quote(const std::string& value);
    std::string path_;
};
