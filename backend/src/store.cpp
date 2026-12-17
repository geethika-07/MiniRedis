#include "store.h"

#include <algorithm>
#include <chrono>
#include <limits>

std::int64_t Store::nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

bool Store::isExpired(const Entry& entry, std::int64_t now) {
    return entry.expiresAtMs != 0 && entry.expiresAtMs <= now;
}

void Store::removeExpiredLocked(std::int64_t now) {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (isExpired(it->second, now)) it = entries_.erase(it);
        else ++it;
    }
}

void Store::set(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_[key] = Entry{value, 0}; // SET replaces both value and prior expiry.
}

std::optional<std::string> Store::get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return std::nullopt;
    if (isExpired(it->second, nowMs())) {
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
        entries_.erase(it);
        return false;
    }
    entries_.erase(it);
    return true;
}

bool Store::exists(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    if (isExpired(it->second, nowMs())) {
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
        entries_.erase(it);
        return false;
    }
    if (seconds <= 0) {
        entries_.erase(it);
        return true;
    }
    const auto maxDelta = std::numeric_limits<std::int64_t>::max() - now;
    const auto delta = seconds > maxDelta / 1000 ? maxDelta : seconds * 1000;
    it->second.expiresAtMs = now + delta;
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
