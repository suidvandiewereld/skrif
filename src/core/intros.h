#pragma once
#include "canon.h"
#include <string>
#include <vector>

namespace skrif {

struct BookIntro {
    struct Part {
        Span span;
        std::string title;
    };
    std::string author, date, theme, purpose;
    std::vector<Part> outline;
    std::vector<std::string> synopsis;
    bool present = false;
};

struct TextRef {
    size_t start = 0, length = 0;
    Span span;
};

class Intros {
public:
    void load(const std::wstring& dir, const Canon& canon, std::vector<std::string>* problems = nullptr);
    const BookIntro& book(int b) const { return books_[b]; }
    int count() const;

private:
    BookIntro books_[kBooks];
};

std::vector<TextRef> findRefs(const Canon& canon, std::string_view text, int contextBook);

}
