#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace skrif {

struct ClaudeTurn {
    bool user = true;
    std::string text;
};

struct ClaudeRequest {
    std::string model = "claude-opus-5-5";
    std::string effort = "medium";
    std::string system;
    std::string schema;
    std::vector<ClaudeTurn> turns;
    int maxTokens = 16000;
    std::wstring keyFile;
};

struct ClaudeEvent {
    enum Kind { Text, Done, Error };
    Kind kind = Text;
    std::string text;
};

struct ClaudeCredential {
    std::string header, value, source;
    bool found() const { return !value.empty(); }
};

ClaudeCredential claudeQuickCredential(const std::wstring& keyFile);
std::string claudeBody(const ClaudeRequest& request);

class ClaudeStream {
public:
    void feed(const char* data, size_t size, std::vector<ClaudeEvent>& out);
    bool finished() const { return finished_; }
    const std::string& stop() const { return stop_; }

private:
    void line(const std::string& text, std::vector<ClaudeEvent>& out);
    std::string buffer_, stop_;
    bool finished_ = false;
};

std::string claudeErrorText(int status, const std::string& body);

class ClaudeCall {
public:
    ClaudeCall() = default;
    ~ClaudeCall();
    ClaudeCall(const ClaudeCall&) = delete;
    ClaudeCall& operator=(const ClaudeCall&) = delete;
    void start(ClaudeRequest request);
    bool poll(std::vector<ClaudeEvent>& out);
    bool busy() const { return busy_.load(); }
    void cancel();

private:
    void run(ClaudeRequest request);
    void push(ClaudeEvent e);
    std::thread thread_;
    std::mutex m_;
    std::vector<ClaudeEvent> queue_;
    std::atomic<bool> busy_{false}, cancel_{false};
    std::atomic<void*> handle_{nullptr};
};

}
