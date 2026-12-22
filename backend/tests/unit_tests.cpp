#include "command_handler.h"
#include "tokenizer.h"
#include "tcp_server.h"
#include "json_util.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {
std::filesystem::path tempAof(const std::string& label) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        ("mini-redis-" + label + "-" + std::to_string(stamp) + ".aof");
}

void removeAof(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::remove(path, error);
}

void coreCommandTests() {
    const auto path = tempAof("commands");
    {
        Store store(path.string());
        CommandHandler commands(store);
        assert(commands.execute("ping") == "PONG");
        assert(commands.execute("SET msg \"hello world\"") == "OK");
        assert(commands.execute("get msg") == "hello world");
        assert(commands.execute("SET quote \"say \\\"hi\\\"\"") == "OK");
        assert(commands.execute("GET quote") == "say \"hi\"");
        assert(commands.execute("EXISTS msg") == "1");
        assert(commands.execute("DEL msg") == "1");
        assert(commands.execute("GET absent") == "ERROR: missing key");
        assert(commands.execute("EXPIRE absent 1") == "0");
        assert(commands.execute("EXPIRE quote nope") == "ERROR: non-integer seconds");
        assert(commands.execute("SET onlykey") == "ERROR: wrong number of arguments");
        assert(commands.execute("WAT") == "ERROR: unknown command 'WAT'");
        assert(commands.execute("QUIT") == "OK");
        assert(commands.totalCommands() == 13);
    }

    std::vector<std::string> tokens;
    std::string error;
    assert(!tokenize("SET x \"unfinished", tokens, error));
    assert(error == "ERROR: unterminated quote");
    removeAof(path);
}

void lineBufferTests() {
    LineBuffer buffer;
    std::vector<std::string> lines;
    assert(buffer.append("SET alpha", 9, lines));
    assert(lines.empty()); // A command can be split across receives.
    assert(buffer.append(" beta\r\n\nPING\n", 13, lines));
    assert(lines.size() == 3);
    assert(lines[0] == "SET alpha beta");
    assert(lines[1].empty());
    assert(lines[2] == "PING");

    const std::string tooLong(LineBuffer::MaxLineBytes + 1, 'x');
    assert(!buffer.append(tooLong.data(), tooLong.size(), lines));
}

void jsonAndQuoteTests() {
    const std::string value = "spaces, \"quotes\", slash \\ and\nline\ttab";
    const auto encoded = escapeJsonString(value);
    std::map<std::string, JsonValue> fields;
    std::string error;
    assert(parseFlatJsonObject("{\"value\":\"" + encoded + "\",\"seconds\":60}", fields, error));
    assert(fields.at("value").type == JsonValue::Type::String);
    assert(fields.at("value").value == value);
    assert(fields.at("seconds").type == JsonValue::Type::Number);
    assert(fields.at("seconds").value == "60");
    assert(parseFlatJsonObject("{\"unicode\":\"\\uD83D\\uDE03\"}", fields, error));
    assert(fields.at("unicode").value == "\xF0\x9F\x98\x83");
    assert(!parseFlatJsonObject("{\"x\":true}", fields, error));
    assert(!parseFlatJsonObject("{\"x\":1,\"x\":2}", fields, error));

    std::vector<std::string> tokens;
    const auto line = "SET " + quoteToken("key with spaces") + " " + quoteToken(value);
    assert(tokenize(line, tokens, error));
    assert(tokens.size() == 3);
    assert(tokens[0] == "SET");
    assert(tokens[1] == "key with spaces");
    assert(tokens[2] == value);
}

void restartAndValueTests() {
    const auto path = tempAof("restart");
    const std::string unusual = "spaces, \"quotes\", slash \\ and tabs\tplus\nnewline";
    {
        Store store(path.string());
        store.set("survive", "yes");
        store.set("removed", "old");
        assert(store.del("removed"));
        store.set("with-special", unusual);
        store.set("ttl", "first");
        assert(store.expire("ttl", 1));
        store.set("ttl", "overwritten"); // SET must clear the prior TTL.
        store.set("timed", "still here");
        assert(store.expire("timed", 60));
    }

    {
        Store restored(path.string());
        assert(restored.get("survive") == std::optional<std::string>("yes"));
        assert(!restored.exists("removed"));
        assert(restored.get("with-special") == std::optional<std::string>(unusual));
        assert(restored.get("ttl") == std::optional<std::string>("overwritten"));
        assert(restored.skippedReplayLines() == 0);
        long long remaining = 0;
        for (const auto& entry : restored.snapshot()) {
            if (entry.key == "timed") remaining = entry.remainingSeconds;
        }
        assert(remaining >= 58 && remaining <= 60);
    }

    // Confirm AOF writes use an absolute timestamp, not an EXPIRE duration.
    {
        std::ifstream input(path, std::ios::binary);
        const std::string contents((std::istreambuf_iterator<char>(input)), {});
        assert(contents.find("EXPIREAT \"timed\" ") != std::string::npos);
    }
    removeAof(path);
}

void expiredAndCorruptReplayTests() {
    const auto path = tempAof("corrupt");
    {
        std::ofstream out(path, std::ios::binary);
        out << "SET \"expired\" \"gone\"\n";
        out << "EXPIREAT \"expired\" 1\n";
        out << "SET \"good\" \"still here\"\n";
        out << "SET \"truncated\" \"unterminated\n";
    }
    {
        Store restored(path.string());
        assert(!restored.exists("expired"));
        assert(restored.get("good") == std::optional<std::string>("still here"));
        assert(!restored.exists("truncated"));
        assert(restored.skippedReplayLines() == 1);
    }
    removeAof(path);
}

void lazyAndSweeperTests() {
    const auto lazyPath = tempAof("lazy");
    {
        Store store(lazyPath.string());
        store.set("lazy", "value");
        assert(store.expire("lazy", 1));
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        assert(!store.get("lazy"));
    }
    removeAof(lazyPath);

    const auto sweepPath = tempAof("sweeper");
    const auto started = std::chrono::steady_clock::now();
    {
        Store store(sweepPath.string());
        store.set("sweep", "value");
        assert(store.expire("sweep", 1));
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        // Reading the log proves the background worker wrote DEL without access.
        std::ifstream input(sweepPath, std::ios::binary);
        const std::string contents((std::istreambuf_iterator<char>(input)), {});
        assert(contents.find("DEL \"sweep\"") != std::string::npos);
    }
    // The destructor signals and joins the worker instead of waiting a full interval.
    assert(std::chrono::steady_clock::now() - started < std::chrono::seconds(3));
    removeAof(sweepPath);
}
}

int main() {
    coreCommandTests();
    lineBufferTests();
    jsonAndQuoteTests();
    restartAndValueTests();
    expiredAndCorruptReplayTests();
    lazyAndSweeperTests();
    std::cout << "All MiniRedis unit tests passed.\n";
    return 0;
}
