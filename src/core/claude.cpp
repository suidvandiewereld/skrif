#include "claude.h"
#include "json.h"
#include "platform.h"
#include <cstdlib>

namespace skrif {

ClaudeCredential claudeQuickCredential(const std::wstring& keyFile) {
    ClaudeCredential c;
    if (const char* key = getenv("ANTHROPIC_API_KEY"); key && *key) return ClaudeCredential{"x-api-key", key, "ANTHROPIC_API_KEY"};
    if (const char* token = getenv("ANTHROPIC_AUTH_TOKEN"); token && *token) return ClaudeCredential{"Authorization", std::string("Bearer ") + token, "ANTHROPIC_AUTH_TOKEN"};
    std::string file = readFile(keyFile);
    size_t end = file.find_first_of("\r\n");
    std::string first = file.substr(0, end);
    while (!first.empty() && (first.back() == ' ' || first.back() == '\t')) first.pop_back();
    while (!first.empty() && (first.front() == ' ' || uint8_t(first.front()) >= 0x80)) first.erase(0, 1);
    if (!first.empty()) return ClaudeCredential{"x-api-key", first, "claude.key"};
    return c;
}

std::string claudeBody(const ClaudeRequest& r) {
    std::string out = "{\"model\":" + jsonQuote(r.model) + ",\"max_tokens\":" + std::to_string(r.maxTokens) + ",\"stream\":true,\"fallbacks\":\"default\"";
    out += ",\"cache_control\":{\"type\":\"ephemeral\"}";
    out += ",\"output_config\":{\"effort\":" + jsonQuote(r.effort);
    if (!r.schema.empty()) out += ",\"format\":{\"type\":\"json_schema\",\"schema\":" + r.schema + "}";
    out += "}";
    if (!r.system.empty()) out += ",\"system\":" + jsonQuote(r.system);
    out += ",\"messages\":[";
    for (size_t i = 0; i < r.turns.size(); ++i) out += std::string(i ? "," : "") + "{\"role\":" + (r.turns[i].user ? "\"user\"" : "\"assistant\"") + ",\"content\":" + jsonQuote(r.turns[i].text) + "}";
    return out + "]}";
}

void ClaudeStream::feed(const char* data, size_t size, std::vector<ClaudeEvent>& out) {
    buffer_.append(data, size);
    size_t start = 0;
    while (true) {
        size_t end = buffer_.find('\n', start);
        if (end == std::string::npos) break;
        std::string one = buffer_.substr(start, end - start);
        if (!one.empty() && one.back() == '\r') one.pop_back();
        line(one, out);
        start = end + 1;
    }
    buffer_.erase(0, start);
}

void ClaudeStream::line(const std::string& text, std::vector<ClaudeEvent>& out) {
    if (text.compare(0, 5, "data:") != 0) return;
    Json j;
    if (!parseJson(std::string_view(text).substr(5), j)) return;
    const std::string& type = j["type"].str();
    if (type == "content_block_delta") {
        if (j["delta"]["type"].str() == "text_delta" && !j["delta"]["text"].str().empty()) out.push_back(ClaudeEvent{ClaudeEvent::Text, j["delta"]["text"].str()});
    } else if (type == "message_delta") {
        if (j["delta"]["stop_reason"].is(Json::String)) stop_ = j["delta"]["stop_reason"].str();
    } else if (type == "message_stop") {
        finished_ = true;
        if (stop_ == "refusal") out.push_back(ClaudeEvent{ClaudeEvent::Error, "Claude declined to continue this exchange."});
        else if (stop_ == "max_tokens") out.push_back(ClaudeEvent{ClaudeEvent::Error, "The reply was cut off at the length limit."});
        else out.push_back(ClaudeEvent{ClaudeEvent::Done, stop_});
    } else if (type == "error") {
        finished_ = true;
        out.push_back(ClaudeEvent{ClaudeEvent::Error, j["error"]["message"].str().empty() ? "The Claude API reported an error." : j["error"]["message"].str()});
    }
}

std::string claudeErrorText(int status, const std::string& body) {
    Json j;
    std::string message = parseJson(body, j) ? j["error"]["message"].str() : std::string();
    if (status == 401) return "The Claude API did not accept the sign-in. Run ant auth login in a terminal, or check ANTHROPIC_API_KEY or user\\claude.key.";
    if (status == 429) return "The Claude API is rate limiting this account. Wait a little and send again." + (message.empty() ? "" : " " + message);
    if (status == 529 || status >= 500) return "The Claude API is overloaded or down (" + std::to_string(status) + "). Send again in a moment.";
    return "The Claude API answered " + std::to_string(status) + (message.empty() ? "." : ": " + message);
}

ClaudeCall::~ClaudeCall() { cancel(); }

void ClaudeCall::start(ClaudeRequest request) {
    cancel();
    cancel_ = false;
    busy_ = true;
    thread_ = std::thread([this, r = std::move(request)]() mutable {
        run(std::move(r));
        busy_ = false;
    });
}

bool ClaudeCall::poll(std::vector<ClaudeEvent>& out) {
    std::lock_guard<std::mutex> lock(m_);
    bool any = !queue_.empty();
    for (ClaudeEvent& e : queue_) out.push_back(std::move(e));
    queue_.clear();
    return any;
}

void ClaudeCall::push(ClaudeEvent e) {
    if (cancel_) return;
    std::lock_guard<std::mutex> lock(m_);
    queue_.push_back(std::move(e));
}

}
