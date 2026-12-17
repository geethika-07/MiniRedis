#include "store.h"
#include "tokenizer.h"

#include <chrono>
#include <limits>

Store::Store(const std::string& aofPath) : aof_(aofPath) {
    replay();
    sweeper_ = std::thread(&Store::sweeperLoop, this);
}

Store::~Store() {
    stopSweeper_.store(true);
    sweeperCv_.notify_one();
    if (sweeper_.joinable()) sweeper_.join();
}

std::int64_t Store::nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

bool Store::isExpired(const Entry& entry, std::int64_t now) {
    return entry.expiresAtMs != 0 && entry.expiresAtMs <= now;
}

void Store::removeExpiredLocked(std::int64_t now) {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (isExpired(it->second, now)) {
            aof_.appendDel(it->first);
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }
}

void Store::set(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    aof_.appendSet(key, value);
    entries_[key] = Entry{value, 0}; // A fresh SET clears any previous expiry.
}

std::optional<std::string> Store::get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return std::nullopt;
    if (isExpired(it->second, nowMs())) {
        aof_.appendDel(key);
        entries_.erase(it);
        return std::nullopt;
    }
    return it->second.value;
}

bool Store::del(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    if (isExpired(it->second, nowMs())) {
        aof_.appendDel(key);
        entries_.erase(it);
        return false;
    }
    aof_.appendDel(key);
    entries_.erase(it);
    return true;
}

bool Store::exists(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    if (isExpired(it->second, nowMs())) {
        aof_.appendDel(key);
        entries_.erase(it);
        return false;
    }
    return true;
}

bool Store::expire(const std::string& key, long long seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    const auto now = nowMs();
    if (isExpired(it->second, now)) {
        aof_.appendDel(key);
        entries_.erase(it);
        return false;
    }
    if (seconds <= 0) {
        aof_.appendDel(key);
        entries_.erase(it);
        return true;
    }
    const auto maxDelta = std::numeric_limits<std::int64_t>::max() - now;
    const auto delta = seconds > maxDelta / 1000 ? maxDelta : seconds * 1000;
    const auto expiresAt = now + delta;
    aof_.appendExpireAt(key, expiresAt);
    it->second.expiresAtMs = expiresAt;
    return true;
}

std::size_t Store::keyCount() {
    std::lock_guard<std::mutex> lock(mutex_);
    removeExpiredLocked(nowMs());
    return entries_.size();
}

std::vector<Store::SnapshotEntry> Store::snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = nowMs();
    removeExpiredLocked(now);
    std::vector<SnapshotEntry> result;
    result.reserve(entries_.size());
    for (const auto& pair : entries_) {
        long long remaining = -1;
        if (pair.second.expiresAtMs != 0) {
            const auto milliseconds = pair.second.expiresAtMs - now;
            remaining = (milliseconds + 999) / 1000;
        }
        result.push_back({pair.first, pair.second.value, remaining});
    }
    return result;
}

bool Store::applyReplayLine(const std::string& line) {
    std::vector<std::string> args;
    std::string error;
    if (!tokenize(line, args, error) || args.empty()) return false;
    if (args[0] == "SET" && args.size() == 3) {
        entries_[args[1]] = Entry{args[2], 0};
        return true;
    }
    if (args[0] == "DEL" && args.size() == 2) {
        entries_.erase(args[1]);
        return true;
    }
    if (args[0] == "EXPIREAT" && args.size() == 3) {
        std::size_t used = 0;
        long long timestamp = 0;
        try {
            timestamp = std::stoll(args[2], &used);
        } catch (...) {
            return false;
        }
        if (used != args[2].size()) return false;
        const auto found = entries_.find(args[1]);
        if (found != entries_.end()) {
            if (timestamp <= nowMs()) entries_.erase(found);
            else found->second.expiresAtMs = timestamp;
        }
        return true;
    }
    return false;
}

void Store::replay() {
    std::size_t truncatedLines = 0;
    const auto lines = aof_.replayLines(truncatedLines);
    skippedReplayLines_ += truncatedLines;
    for (const auto& line : lines) {
        if (!applyReplayLine(line)) ++skippedReplayLines_;
    }
    // Remove records that expired during the replay without changing the log.
    const auto now = nowMs();
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (isExpired(it->second, now)) it = entries_.erase(it);
        else ++it;
    }
}

void Store::sweeperLoop() {
    std::unique_lock<std::mutex> waitLock(sweeperMutex_);
    while (!stopSweeper_.load()) {
        if (sweeperCv_.wait_for(waitLock, std::chrono::seconds(1),
                                [this] { return stopSweeper_.load(); })) break;
        waitLock.unlock();
        try {
            std::lock_guard<std::mutex> storeLock(mutex_);
            removeExpiredLocked(nowMs());
        } catch (...) {
            // An I/O failure must not terminate the process from the background thread.
        }
        waitLock.lock();
    }
}
