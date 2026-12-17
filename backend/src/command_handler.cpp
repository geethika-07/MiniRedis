#include "command_handler.h"
#include "tokenizer.h"

#include <algorithm>
#include <cctype>
#include <limits>

namespace {
std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

bool parseInteger(const std::string& text, long long& result) {
    if (text.empty()) return false;
    std::size_t used = 0;
    try {
        result = std::stoll(text, &used);
        return used == text.size();
    } catch (...) {
        return false;
    }
}
}

std::string CommandHandler::execute(const std::string& line) {
    ++totalCommands_;
    std::vector<std::string> args;
    std::string error;
    if (!tokenize(line, args, error)) return error;
    if (args.empty()) return "ERROR: empty command";

    const auto command = upper(args[0]);
    auto wrongCount = [] { return std::string("ERROR: wrong number of arguments"); };
    if (command == "PING") {
        if (args.size() != 1) return wrongCount();
        return "PONG";
    }
    if (command == "QUIT") {
        if (args.size() != 1) return wrongCount();
        return "OK";
    }
    if (command == "SET") {
        if (args.size() != 3) return wrongCount();
        store_.set(args[1], args[2]);
        return "OK";
    }
    if (command == "GET") {
        if (args.size() != 2) return wrongCount();
        const auto value = store_.get(args[1]);
        return value ? *value : "ERROR: missing key";
    }
    if (command == "DEL") {
        if (args.size() != 2) return wrongCount();
        return store_.del(args[1]) ? "1" : "0";
    }
    if (command == "EXISTS") {
        if (args.size() != 2) return wrongCount();
        return store_.exists(args[1]) ? "1" : "0";
    }
    if (command == "EXPIRE") {
        if (args.size() != 3) return wrongCount();
        long long seconds = 0;
        if (!parseInteger(args[2], seconds)) return "ERROR: non-integer seconds";
        return store_.expire(args[1], seconds) ? "1" : "0";
    }
    return "ERROR: unknown command '" + args[0] + "'";
}
