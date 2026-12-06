#include "tradition.h"
#include <algorithm>

namespace skrif {

namespace {

const char* const kKeys[kTraditions] = {"", "catholic", "continental", "presbyterian", "baptist", "lutheran", "other"};

const char* const kNames[kTraditions][2] = {
    {"", ""},
    {"Catholic", "Katoliek"},
    {"Continental Reformed", "Gereformeerd"},
    {"Presbyterian", "Presbiteriaans"},
    {"Reformed Baptist", "Gereformeerde Baptis"},
    {"Lutheran", "Luthers"},
    {"Another church", "'n Ander kerk"},
};

enum : int {
    Tob = 66, Jdt, AddEsth, Wis, Sir, Bar, PrAzar, Sus, Bel, Macc1, Macc2, Esd1, PrMan, Esd2
};

void range(std::vector<int>& v, int a, int b) {
    for (int i = a; i <= b; ++i) v.push_back(i);
}

}

bool Shelf::has(int book) const { return std::find(books.begin(), books.end(), book) != books.end(); }

uint32_t familyOf(Tradition t) {
    switch (t) {
        case Tradition::Catholic: return family::Catholic;
        case Tradition::Continental: return family::Continental;
        case Tradition::Presbyterian: return family::Presbyterian;
        case Tradition::Baptist: return family::Baptist;
        case Tradition::Lutheran: return family::Lutheran;
        default: return family::Other;
    }
}

const char* traditionKey(Tradition t) { return kKeys[int(t)]; }

Tradition traditionFromKey(std::string_view key) {
    for (int i = 1; i < kTraditions; ++i)
        if (key == kKeys[i]) return Tradition(i);
    return Tradition::Unset;
}

const char* traditionName(Tradition t, Lang lang) { return kNames[int(t)][lang == Lang::Afrikaans ? 1 : 0]; }

bool reformed(Tradition t) { return t == Tradition::Continental || t == Tradition::Presbyterian || t == Tradition::Baptist; }

Shelf shelfFor(Apocrypha a, bool lutherNT) {
    Shelf s;
    auto group = [&](const char* en, const char* af, const std::vector<int>& books) {
        s.groups.push_back(ShelfGroup{en, af, int(s.books.size()), int(books.size())});
        s.books.insert(s.books.end(), books.begin(), books.end());
    };
    std::vector<int> ot, nt;
    range(ot, 0, 38);
    if (lutherNT) {
        range(nt, 39, 56);
        nt.insert(nt.end(), {59, 60, 61, 62, 63, 57, 58, 64, 65});
    } else range(nt, 39, 65);
    switch (a) {
        case Apocrypha::Among: {
            std::vector<int> cot;
            range(cot, 0, 15);
            cot.insert(cot.end(), {Tob, Jdt, 16, AddEsth, Macc1, Macc2});
            range(cot, 17, 21);
            cot.insert(cot.end(), {Wis, Sir, 22, 23, 24, Bar, 25, 26, PrAzar, Sus, Bel});
            range(cot, 27, 38);
            group("Old Testament", "Ou Testament", cot);
            group("New Testament", "Nuwe Testament", nt);
            break;
        }
        case Apocrypha::Between:
            group("Old Testament", "Ou Testament", ot);
            group("Apocrypha", "Apokriewe", {Jdt, Wis, Tob, Sir, Bar, Macc1, Macc2, AddEsth, Sus, Bel, PrAzar, PrMan});
            group("New Testament", "Nuwe Testament", nt);
            break;
        case Apocrypha::Appendix:
            group("Old Testament", "Ou Testament", ot);
            group("New Testament", "Nuwe Testament", nt);
            group("Apocrypha", "Apokriewe", {Esd1, Esd2, Tob, Jdt, AddEsth, Wis, Sir, Bar, PrAzar, Sus, Bel, PrMan, Macc1, Macc2});
            break;
        case Apocrypha::Out:
            group("Old Testament", "Ou Testament", ot);
            group("New Testament", "Nuwe Testament", nt);
            break;
    }
    return s;
}

Shelf shelfFor(Tradition t) { return shelfFor(apocryphaFor(t), t == Tradition::Lutheran); }

Apocrypha apocryphaFor(Tradition t) {
    if (t == Tradition::Catholic) return Apocrypha::Among;
    if (t == Tradition::Lutheran) return Apocrypha::Between;
    return Apocrypha::Out;
}

Lectionary lectionaryFor(Tradition t) {
    switch (t) {
        case Tradition::Catholic: return Lectionary::Roman;
        case Tradition::Lutheran: return Lectionary::Lutheran;
        case Tradition::Continental: return Lectionary::LordsDay;
        case Tradition::Baptist: return Lectionary::Spurgeon;
        default: return Lectionary::McCheyne;
    }
}

ConfScope confScopeFor(Tradition t) {
    if (reformed(t)) return ConfScope::Reformed;
    if (t == Tradition::Catholic || t == Tradition::Lutheran) return ConfScope::Mine;
    return ConfScope::Every;
}

Disputes disputesFor(Tradition t) { return t == Tradition::Unset || t == Tradition::Other ? Disputes::Open : Disputes::Folded; }

namespace {

const char* const kApocrypha[] = {"out", "appendix", "between", "among"};
const char* const kLectionary[] = {"lordsday", "mcheyne", "spurgeon", "roman", "lutheran"};
const char* const kScope[] = {"mine", "reformed", "every"};
const char* const kDisputes[] = {"folded", "open", "hidden"};
const char* const kDecalogue[] = {"reformed", "catholic", "lutheran"};

template <typename E, size_t N>
bool lookup(std::string_view key, const char* const (&names)[N], E& v) {
    for (size_t i = 0; i < N; ++i)
        if (key == names[i]) { v = E(i); return true; }
    return false;
}

}

const char* prefKey(Apocrypha v) { return kApocrypha[int(v)]; }
const char* prefKey(Lectionary v) { return kLectionary[int(v)]; }
const char* prefKey(ConfScope v) { return kScope[int(v)]; }
const char* prefKey(Disputes v) { return kDisputes[int(v)]; }
const char* prefKey(Decalogue v) { return kDecalogue[int(v)]; }
bool prefFromKey(std::string_view key, Apocrypha& v) { return lookup(key, kApocrypha, v); }
bool prefFromKey(std::string_view key, Lectionary& v) { return lookup(key, kLectionary, v); }
bool prefFromKey(std::string_view key, ConfScope& v) { return lookup(key, kScope, v); }
bool prefFromKey(std::string_view key, Disputes& v) { return lookup(key, kDisputes, v); }
bool prefFromKey(std::string_view key, Decalogue& v) { return lookup(key, kDecalogue, v); }

bool vulgatePsalms(Tradition t) { return t == Tradition::Catholic; }

std::string vulgatePsalm(int h) {
    if (h <= 8 || h >= 148) return std::to_string(h);
    if (h == 9 || h == 10) return "9";
    if (h <= 113) return std::to_string(h - 1);
    if (h == 114 || h == 115) return "113";
    if (h == 116) return "114, 115";
    if (h <= 146) return std::to_string(h - 1);
    return "146, 147";
}

Decalogue decalogueFor(Tradition t) {
    if (t == Tradition::Catholic) return Decalogue::Catholic;
    if (t == Tradition::Lutheran) return Decalogue::Lutheran;
    return Decalogue::Reformed;
}

std::vector<Commandment> commandmentsAt(const Canon& c, int vid, Decalogue d) {
    std::vector<Commandment> out;
    Ref r = c.ref(vid);
    int v = 0;
    if (r.book == 1 && r.chapter == 20) v = r.verse;
    else if (r.book == 4 && r.chapter == 5) v = r.verse - 4;
    else return out;
    auto add = [&](int n) { out.push_back(Commandment{n, roman(n)}); };
    if (d == Decalogue::Reformed) {
        static const int starts[] = {3, 4, 7, 8, 12, 13, 14, 15, 16, 17};
        for (int i = 0; i < 10; ++i)
            if (starts[i] == v) add(i + 1);
    } else {
        static const int starts[] = {3, 7, 8, 12, 13, 14, 15, 16, 17, 17};
        int first = d == Decalogue::Catholic ? 2 : 3;
        for (int i = 0; i < 10; ++i)
            if ((i == 0 ? first : starts[i]) == v) add(i + 1);
    }
    return out;
}

}
