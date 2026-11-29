#pragma once
#include "canon.h"
#include <string>
#include <vector>

namespace skrif {

struct ParallelSection {
    std::string title;
    int group = 0;
    int heading = -1;
    std::vector<std::vector<Span>> cols;
    std::vector<std::string> notes;
    int filled() const;
    int verseTotal() const;
};

struct ParallelHeading {
    std::string title;
    int group = 0;
    int first = 0;
};

struct ParallelGroup {
    std::string title;
    int columns = 0;
    int first = 0, count = 0;
};

class Parallels {
public:
    bool load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems = nullptr);
    int count() const { return int(sections_.size()); }
    const ParallelSection& section(int i) const { return sections_[i]; }
    const std::vector<ParallelGroup>& groups() const { return groups_; }
    const std::vector<ParallelHeading>& headings() const { return headings_; }
    std::vector<int> containing(int vid) const;
    int bestFor(int vid) const;
    bool sameColumns(int a, int b) const;

private:
    std::vector<ParallelSection> sections_;
    std::vector<ParallelGroup> groups_;
    std::vector<ParallelHeading> headings_;
    std::vector<uint32_t> start_;
    std::vector<uint16_t> flat_;
};

struct SynColumn {
    std::vector<uint32_t> keys;
    std::vector<uint32_t> forms;
    std::vector<float> weights;
    std::vector<int> verse;
    int verses = 0;
};

struct Synopsis {
    struct Row {
        std::vector<int> a, b;
    };
    std::vector<std::vector<uint8_t>> matched;
    std::vector<std::vector<uint8_t>> exact;
    std::vector<std::vector<std::vector<int>>> partner;
    std::vector<Row> rows;
};

struct SynSource {
    std::vector<uint32_t> start, len;
    std::vector<int> orig;
    std::vector<int> slots;
};

class Library;
std::vector<int> sectionSlots(const Canon& canon, const std::vector<Span>& spans);
SynColumn buildColumn(const Library& lib, int translation, const std::vector<int>& slots, bool greekTR, SynSource* source);
Synopsis alignColumns(const std::vector<SynColumn>& cols);
float tokenWeight(double frequency, double total);

}
