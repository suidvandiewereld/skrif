#pragma once
#include "library.h"

namespace skrif {

struct SearchResult {
    std::vector<uint32_t> slots;
    std::vector<uint32_t> posStart;
    std::vector<uint8_t> pos;
    bool original = false;
    int translation = 0;
    int perBook[kBooks] = {};
    int total = 0;
    std::string query;

    int count() const { return int(slots.size()); }
    Arr<uint8_t> positions(int i) const { return Arr<uint8_t>{pos.data() + posStart[i], posStart[i + 1] - posStart[i]}; }
    int find(uint32_t slot) const;
};

void keepBooks(const Canon& c, const std::vector<uint8_t>& books, SearchResult& r);

class Searcher {
public:
    explicit Searcher(const Library& lib) : lib_(lib) {}
    SearchResult run(std::string_view query, int translation);
    std::vector<int> lexByLemma(std::string_view folded);
    std::vector<int> lexByText(std::string_view folded, int limit);
    SearchResult lemma(const std::vector<int>& entries, std::string_view label);
    void limit(std::vector<uint8_t> books) { books_ = std::move(books); }

private:
    struct Term {
        std::vector<uint32_t> post;
        bool original = false;
    };
    Term word(std::string_view raw, int translation);
    Term phrase(const std::vector<std::string>& words, int translation);
    void prepare();
    const Library& lib_;
    std::vector<uint8_t> books_;
    std::multimap<std::string, int> lemmaMap_;
    bool prepared_ = false;
};

}
