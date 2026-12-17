#include "command_handler.h"
#include "tokenizer.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

int main() {
    Store store;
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
    assert(commands.totalCommands() == 12);

    std::vector<std::string> tokens;
    std::string error;
    assert(!tokenize("SET x \"unfinished", tokens, error));
    assert(error == "ERROR: unterminated quote");

    store.set("short", "value");
    assert(store.expire("short", 1));
    assert(store.keyCount() >= 1);
    const auto snapshot = store.snapshot();
    bool foundShort = false;
    for (const auto& entry : snapshot) {
        if (entry.key == "short") {
            foundShort = true;
            assert(entry.value == "value");
            assert(entry.remainingSeconds >= 1);
        }
    }
    assert(foundShort);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    assert(!store.exists("short"));

    std::cout << "All MiniRedis unit tests passed.\n";
    return 0;
}
