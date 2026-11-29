#pragma once
#include "canon.h"
#include "tradition.h"
#include <string>
#include <vector>

namespace skrif {

struct Reading {
    std::string key;
    std::vector<std::string> paras;
    std::vector<std::string> cites;
};

struct Locus {
    std::string title;
    int topic = 0;
    std::vector<Span> refs, see;
    std::vector<Reading> readings;
    const Reading* find(std::string_view key) const;
};

struct ReadingTopic {
    std::string title;
    int first = 0, count = 0;
};

class Readings {
public:
    bool load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems = nullptr);
    int count() const { return int(loci_.size()); }
    const Locus& locus(int i) const { return loci_[i]; }
    const std::vector<ReadingTopic>& topics() const { return topics_; }
    std::vector<int> at(int vid) const;

private:
    std::vector<Locus> loci_;
    std::vector<ReadingTopic> topics_;
    std::vector<uint32_t> start_;
    std::vector<uint16_t> flat_;
};

const char* readingName(std::string_view key, Lang lang);
const Reading* primaryReading(const Locus& l, Tradition t);
std::vector<const Reading*> otherReadings(const Locus& l, Tradition t);

}
