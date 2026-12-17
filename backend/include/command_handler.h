#pragma once

#include "store.h"

#include <atomic>
#include <string>

// Parses and executes supported text commands against a Store.
class CommandHandler {
public:
    explicit CommandHandler(Store& store) : store_(store) {}
    std::string execute(const std::string& line);
    std::uint64_t totalCommands() const { return totalCommands_.load(); }

private:
    Store& store_;
    std::atomic<std::uint64_t> totalCommands_{0};
};
