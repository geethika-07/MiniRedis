#pragma once

#include "aof.h"

#include <cstdint>
#include <chrono>
#include <condition_variable>
#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// A thread-safe in-memory store. Expiration timestamps use epoch milliseconds.
class Store {
public:
    explicit Store(const std::string& aofPath = "backend/data/mini-redis.aof");
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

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
    std::size_t skippedReplayLines() const { return skippedReplayLines_; }

private:
    struct Entry {
        std::string value;
        std::int64_t expiresAtMs = 0; // zero means no expiration
    };

    using Clock = std::chrono::system_clock;
    static std::int64_t nowMs();
    static bool isExpired(const Entry& entry, std::int64_t now);
    void removeExpiredLocked(std::int64_t now);
    void replay();
    void sweeperLoop();
    bool applyReplayLine(const std::string& line);

    // The Store mutex protects both the map and the ordering of log writes.
    mutable std::mutex mutex_;
    std::unordered_map<std::string, Entry> entries_;
    Aof aof_;
    std::size_t skippedReplayLines_ = 0;
    std::atomic<bool> stopSweeper_{false};
    std::mutex sweeperMutex_;
    std::condition_variable sweeperCv_;
    std::thread sweeper_;
};
