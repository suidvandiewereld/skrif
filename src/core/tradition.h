#pragma once
#include "canon.h"
#include <string>
#include <string_view>
#include <vector>

namespace skrif {

enum class Tradition : uint8_t { Unset, Catholic, Continental, Presbyterian, Baptist, Lutheran, Other };

constexpr int kTraditions = 7;

struct ShelfGroup {
    const char* en;
    const char* af;
    int first;
    int count;
};

struct Shelf {
    std::vector<int> books;
    std::vector<ShelfGroup> groups;
    bool has(int book) const;
};

enum class Decalogue { Reformed, Catholic, Lutheran };

uint32_t familyOf(Tradition t);
const char* traditionKey(Tradition t);
Tradition traditionFromKey(std::string_view key);
const char* traditionName(Tradition t, Lang lang);
bool reformed(Tradition t);
Shelf shelfFor(Tradition t);
bool vulgatePsalms(Tradition t);
std::string vulgatePsalm(int hebrew);
Decalogue decalogueFor(Tradition t);

struct Commandment {
    int number;
    std::string label;
};

std::vector<Commandment> commandmentsAt(const Canon& c, int vid, Decalogue d);

}
