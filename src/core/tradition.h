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

enum class Decalogue : uint8_t { Reformed, Catholic, Lutheran };
enum class Apocrypha : uint8_t { Out, Appendix, Between, Among };
enum class Lectionary : uint8_t { LordsDay, McCheyne, Spurgeon, Roman, Lutheran };
enum class ConfScope : uint8_t { Mine, Reformed, Every };
enum class Disputes : uint8_t { Folded, Open, Hidden };

uint32_t familyOf(Tradition t);
const char* traditionKey(Tradition t);
Tradition traditionFromKey(std::string_view key);
const char* traditionName(Tradition t, Lang lang);
bool reformed(Tradition t);
Shelf shelfFor(Apocrypha a, bool lutherNT);
Shelf shelfFor(Tradition t);
bool vulgatePsalms(Tradition t);
Apocrypha apocryphaFor(Tradition t);
Lectionary lectionaryFor(Tradition t);
ConfScope confScopeFor(Tradition t);
Disputes disputesFor(Tradition t);

const char* prefKey(Apocrypha v);
const char* prefKey(Lectionary v);
const char* prefKey(ConfScope v);
const char* prefKey(Disputes v);
const char* prefKey(Decalogue v);
bool prefFromKey(std::string_view key, Apocrypha& v);
bool prefFromKey(std::string_view key, Lectionary& v);
bool prefFromKey(std::string_view key, ConfScope& v);
bool prefFromKey(std::string_view key, Disputes& v);
bool prefFromKey(std::string_view key, Decalogue& v);
std::string vulgatePsalm(int hebrew);
Decalogue decalogueFor(Tradition t);

struct Commandment {
    int number;
    std::string label;
};

std::vector<Commandment> commandmentsAt(const Canon& c, int vid, Decalogue d);

}
