#include "claude.h"

namespace skrif {

void ClaudeCall::cancel() {
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> lock(m_);
    queue_.clear();
}

void ClaudeCall::run(ClaudeRequest) { push(ClaudeEvent{ClaudeEvent::Error, "The debate is not built for this platform yet."}); }

}
