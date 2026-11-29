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

Shelf shelfFor(Tradition t) {
    Shelf s;
    auto group = [&](const char* en, const char* af, const std::vector<int>& books) {
        s.groups.push_back(ShelfGroup{en, af, int(s.books.size()), int(books.size())});
        s.books.insert(s.books.end(), books.begin(), books.end());
    };
    std::vector<int> ot, nt;
    range(ot, 0, 38);
    range(nt, 39, 65);
    switch (t) {
        case Tradition::Catholic: {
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
        case Tradition::Lutheran: {
            std::vector<int> lnt;
            range(lnt, 39, 56);
            lnt.insert(lnt.end(), {59, 60, 61, 62, 63, 57, 58, 64, 65});
            group("Old Testament", "Ou Testament", ot);
            group("Apocrypha", "Apokriewe", {Jdt, Wis, Tob, Sir, Bar, Macc1, Macc2, AddEsth, Sus, Bel, PrAzar, PrMan});
            group("New Testament", "Nuwe Testament", lnt);
            break;
        }
        case Tradition::Continental:
            group("Old Testament", "Ou Testament", ot);
            group("New Testament", "Nuwe Testament", nt);
            group("Apocrypha", "Apokriewe", {Esd1, Esd2, Tob, Jdt, Wis, Sir, Bar, AddEsth, PrAzar, Sus, Bel, PrMan, Macc1, Macc2});
            break;
        default:
            group("Old Testament", "Ou Testament", ot);
            group("New Testament", "Nuwe Testament", nt);
            break;
    }
    return s;
}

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
