#pragma once

#include <cstdint>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// A thread-safe in-memory store. Expiration timestamps use epoch milliseconds.
class Store {
public:
    struct SnapshotEntry {
        std::string key;
        std::string value;
        long long remainingSeconds; // -1 means the key has no expiry.
    };

    void set(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool del(const std::string& key);
    bool exists(const std::string& key);
    bool expire(const std::string& key, long long seconds);
    std::size_t keyCount();
    std::vector<SnapshotEntry> snapshot();

private:
    struct Entry {
        std::string value;
        std::int64_t expiresAtMs = 0; // zero means no expiration
    };

    using Clock = std::chrono::system_clock;
    static std::int64_t nowMs();
    static bool isExpired(const Entry& entry, std::int64_t now);
    void removeExpiredLocked(std::int64_t now);

    mutable std::mutex mutex_;
    std::unordered_map<std::string, Entry> entries_;
};
