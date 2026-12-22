#include "http_gateway.h"
#include "json_util.h"
#include "tokenizer.h"

#include "httplib.h"

#include <map>
#include <iostream>
#include <stdexcept>

namespace {
void setJson(httplib::Response& response, int status, const std::string& body) {
    response.status = status;
    response.set_content(body, "application/json; charset=utf-8");
}

void setError(httplib::Response& response, int status, const std::string& message,
              const std::string& raw = {}) {
    std::string body = "{\"ok\":false,\"error\":\"" + escapeJsonString(message) + "\"";
    if (!raw.empty()) body += ",\"raw\":\"" + escapeJsonString(raw) + "\"";
    body += '}';
    setJson(response, status, body);
}

void setResult(httplib::Response& response, const std::string& resultJson,
               const std::string& raw = {}) {
    std::string body = "{\"ok\":true,\"result\":" + resultJson;
    if (!raw.empty()) body += ",\"raw\":\"" + escapeJsonString(raw) + "\"";
    body += '}';
    setJson(response, 200, body);
}

bool parseBody(const httplib::Request& request, std::map<std::string, JsonValue>& fields,
               httplib::Response& response) {
    std::string error;
    if (parseFlatJsonObject(request.body, fields, error)) return true;
    setError(response, 400, error);
    return false;
}

bool stringField(const std::map<std::string, JsonValue>& fields, const std::string& name,
                 std::string& value, httplib::Response& response) {
    const auto found = fields.find(name);
    if (found == fields.end()) {
        setError(response, 400, "Missing required field: " + name);
        return false;
    }
    if (found->second.type != JsonValue::Type::String) {
        setError(response, 400, "Field '" + name + "' must be a string");
        return false;
    }
    value = found->second.value;
    return true;
}

bool validKey(const std::string& key, httplib::Response& response) {
    if (!key.empty()) return true;
    setError(response, 400, "Key must not be empty");
    return false;
}

bool secondsField(const std::map<std::string, JsonValue>& fields, const std::string& name,
                  bool required, long long& seconds, bool& present, httplib::Response& response) {
    const auto found = fields.find(name);
    present = found != fields.end();
    if (!present) {
        if (!required) return true;
        setError(response, 400, "Missing required field: " + name);
        return false;
    }
    if (found->second.type != JsonValue::Type::Number) {
        setError(response, 400, "Field '" + name + "' must be an integer number");
        return false;
    }
    const auto& text = found->second.value;
    if (text.empty() || text[0] == '-' || text.find_first_of(".eE") != std::string::npos) {
        setError(response, 400, "Field '" + name + "' must be a non-negative integer");
        return false;
    }
    try {
        std::size_t used = 0;
        seconds = std::stoll(text, &used);
        if (used != text.size()) throw std::out_of_range("seconds");
    } catch (...) {
        setError(response, 400, "Field '" + name + "' must be a non-negative integer");
        return false;
    }
    return true;
}

std::string commandError(const std::string& raw) {
    constexpr const char* prefix = "ERROR: ";
    return raw.compare(0, 7, prefix) == 0 ? raw.substr(7) : raw;
}
}

HttpGateway::HttpGateway(CommandHandler& commands, Store& store, TcpServer& tcpServer,
                         std::uint16_t port, std::string dataFile)
    : commands_(commands), store_(store), tcpServer_(tcpServer), port_(port),
      dataFile_(std::move(dataFile)), startedAt_(std::chrono::steady_clock::now()),
      server_(new httplib::Server()) {
    configureRoutes();
}

HttpGateway::~HttpGateway() {
    stop();
    delete server_;
}

void HttpGateway::configureRoutes() {
    server_->set_default_headers({
        {"Access-Control-Allow-Origin", "*"},
        {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
        {"Access-Control-Allow-Headers", "Content-Type"}
    });
    server_->Options(R"(/api/.*)", [](const httplib::Request&, httplib::Response& response) {
        response.status = 204;
    });
    server_->set_error_handler([](const httplib::Request&, httplib::Response& response) {
        if (!response.body.empty()) return;
        setError(response, response.status, response.status == 404 ? "Endpoint not found" : "HTTP request failed");
    });
    server_->set_exception_handler([](const httplib::Request&, httplib::Response& response,
                                      std::exception_ptr exception) {
        try {
            if (exception) std::rethrow_exception(exception);
        } catch (const std::exception& error) {
            std::cerr << "HTTP handler error: " << error.what() << '\n';
        } catch (...) {
            std::cerr << "HTTP handler error: unknown exception\n";
        }
        setError(response, 500, "Internal server error");
    });

    server_->Get("/api/stats", [this](const httplib::Request&, httplib::Response& response) {
        const auto uptime = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - startedAt_).count();
        std::string result = "{\"status\":\"online\",\"keyCount\":" +
            std::to_string(store_.keyCount()) + ",\"totalCommands\":" +
            std::to_string(commands_.totalCommands()) + ",\"activeClients\":" +
            std::to_string(tcpServer_.activeClients()) + ",\"uptimeSeconds\":" +
            std::to_string(uptime) + ",\"tcpPort\":" + std::to_string(tcpServer_.port()) +
            ",\"httpPort\":" + std::to_string(port_) + ",\"dataFile\":\"" +
            escapeJsonString(dataFile_) + "\"}";
        setResult(response, result);
    });

    server_->Get("/api/keys", [this](const httplib::Request&, httplib::Response& response) {
        std::string result = "[";
        bool first = true;
        for (const auto& entry : store_.snapshot()) {
            if (!first) result += ',';
            first = false;
            result += "{\"key\":\"" + escapeJsonString(entry.key) + "\",\"value\":\"" +
                escapeJsonString(entry.value) + "\",\"type\":\"string\",\"remainingSeconds\":";
            result += entry.remainingSeconds < 0 ? "null" : std::to_string(entry.remainingSeconds);
            result += '}';
        }
        result += ']';
        setResult(response, result);
    });

    server_->Post("/api/command", [this](const httplib::Request& request, httplib::Response& response) {
        std::map<std::string, JsonValue> fields;
        std::string command;
        if (!parseBody(request, fields, response) || !stringField(fields, "command", command, response)) return;
        if (command.empty()) return setError(response, 400, "Command must not be empty");
        const auto raw = commands_.execute(command);
        if (raw.compare(0, 7, "ERROR: ") == 0)
            return setError(response, 400, commandError(raw), raw);
        setResult(response, "\"" + escapeJsonString(raw) + "\"", raw);
    });

    server_->Post("/api/set", [this](const httplib::Request& request, httplib::Response& response) {
        std::map<std::string, JsonValue> fields;
        if (!parseBody(request, fields, response)) return;
        std::string key, value;
        if (!stringField(fields, "key", key, response) || !stringField(fields, "value", value, response) ||
            !validKey(key, response)) return;
        long long ttl = 0;
        bool hasTtl = false;
        if (!secondsField(fields, "ttlSeconds", false, ttl, hasTtl, response)) return;
        const auto raw = commands_.execute("SET " + quoteToken(key) + " " + quoteToken(value));
        if (raw.compare(0, 7, "ERROR: ") == 0) return setError(response, 500, commandError(raw), raw);
        std::string result = "\"OK\"";
        if (hasTtl) {
            const auto expireRaw = commands_.execute("EXPIRE " + quoteToken(key) + " " + std::to_string(ttl));
            if (expireRaw.compare(0, 7, "ERROR: ") == 0) return setError(response, 500, commandError(expireRaw), expireRaw);
            result = "{\"set\":\"OK\",\"expire\":" + expireRaw + "}";
        }
        setResult(response, result, raw);
    });

    server_->Get("/api/get", [this](const httplib::Request& request, httplib::Response& response) {
        if (!request.has_param("key")) return setError(response, 400, "Missing required query parameter: key");
        const auto key = request.get_param_value("key");
        if (!validKey(key, response)) return;
        const auto raw = commands_.execute("GET " + quoteToken(key));
        if (raw == "ERROR: missing key") return setError(response, 404, "Key not found", raw);
        if (raw.compare(0, 7, "ERROR: ") == 0) return setError(response, 400, commandError(raw), raw);
        setResult(response, "\"" + escapeJsonString(raw) + "\"", raw);
    });

    server_->Post("/api/del", [this](const httplib::Request& request, httplib::Response& response) {
        std::map<std::string, JsonValue> fields;
        std::string key;
        if (!parseBody(request, fields, response) || !stringField(fields, "key", key, response) ||
            !validKey(key, response)) return;
        const auto raw = commands_.execute("DEL " + quoteToken(key));
        setResult(response, raw == "1" ? "1" : "0", raw);
    });

    server_->Get("/api/exists", [this](const httplib::Request& request, httplib::Response& response) {
        if (!request.has_param("key")) return setError(response, 400, "Missing required query parameter: key");
        const auto key = request.get_param_value("key");
        if (!validKey(key, response)) return;
        const auto raw = commands_.execute("EXISTS " + quoteToken(key));
        setResult(response, raw == "1" ? "true" : "false", raw);
    });

    server_->Post("/api/expire", [this](const httplib::Request& request, httplib::Response& response) {
        std::map<std::string, JsonValue> fields;
        if (!parseBody(request, fields, response)) return;
        std::string key;
        if (!stringField(fields, "key", key, response) || !validKey(key, response)) return;
        long long seconds = 0;
        bool present = false;
        if (!secondsField(fields, "seconds", true, seconds, present, response)) return;
        const auto raw = commands_.execute("EXPIRE " + quoteToken(key) + " " + std::to_string(seconds));
        setResult(response, raw == "1" ? "true" : "false", raw);
    });
}

bool HttpGateway::start(std::string& error) {
    if (started_) {
        error = "HTTP gateway is already started";
        return false;
    }
    if (!server_->bind_to_port("127.0.0.1", port_)) {
        error = "Unable to bind HTTP port " + std::to_string(port_);
        return false;
    }
    started_ = true;
    worker_ = std::thread([this] { server_->listen_after_bind(); });
    return true;
}

void HttpGateway::stop() {
    if (!started_) return;
    server_->stop();
    if (worker_.joinable()) worker_.join();
    started_ = false;
}
