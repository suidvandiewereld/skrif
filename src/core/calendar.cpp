#include "calendar.h"
#include "library.h"
#include <algorithm>
#include <cstdlib>

namespace skrif {

int dayNumber(Date dt) {
    int y = dt.y - (dt.m <= 2 ? 1 : 0);
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = unsigned(y - era * 400);
    unsigned doy = unsigned((153 * (dt.m + (dt.m > 2 ? -3 : 9)) + 2) / 5 + dt.d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int(doe) - 719468;
}

Date fromDayNumber(int z) {
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = unsigned(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = int(yoe) + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return Date{y + (m <= 2 ? 1 : 0), int(m), int(d)};
}

int weekday(int day) { return ((day % 7) + 11) % 7; }

int easterDay(int Y) {
    int a = Y % 19, b = Y / 100, c = Y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
    int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    int m = (a + 11 * h + 22 * l) / 451;
    int month = (h + l - 7 * m + 114) / 31, day = ((h + l - 7 * m + 114) % 31) + 1;
    return dayNumber(Date{Y, month, day});
}

namespace {

int adventOne(int y) {
    int xmas = dayNumber(Date{y, 12, 25});
    int w = weekday(xmas);
    return xmas - (w == 0 ? 7 : w) - 21;
}

int sundayAfter(int day) {
    int w = weekday(day);
    return day + (w == 0 ? 7 : 7 - w);
}

std::vector<std::string_view> fields(std::string_view line) {
    std::vector<std::string_view> out;
    size_t p = 0;
    while (p <= line.size()) {
        size_t e = line.find('\t', p);
        if (e == std::string_view::npos) e = line.size();
        out.push_back(line.substr(p, e - p));
        p = e + 1;
    }
    return out;
}

template <class F>
void eachLine(std::string_view s, F&& f) {
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string_view::npos) e = s.size();
        std::string_view line = s.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (!line.empty()) f(line);
        p = e + 1;
    }
}

std::string lower(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = uint8_t(s[i]);
        if (c == 0xE2 && i + 2 < s.size() && uint8_t(s[i + 1]) == 0x80 && (uint8_t(s[i + 2]) == 0x93 || uint8_t(s[i + 2]) == 0x94)) { out += '-'; i += 2; continue; }
        if (c == 0xEF && i + 2 < s.size() && uint8_t(s[i + 1]) == 0xBF && uint8_t(s[i + 2]) == 0xBD) { out += '-'; i += 2; continue; }
        out += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    std::string squeezed;
    for (char c : out) {
        if (c == ' ' && (squeezed.empty() || squeezed.back() == ' ')) continue;
        squeezed += c;
    }
    return squeezed;
}

int dayIndex(std::string_view w) {
    static const char* const names[] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat"};
    for (int i = 0; i < 7; ++i)
        if (w.rfind(names[i], 0) == 0) return i;
    return -1;
}

int firstNumber(std::string_view s, size_t from = 0) {
    for (size_t i = from; i < s.size(); ++i)
        if (s[i] >= '0' && s[i] <= '9') return atoi(std::string(s.substr(i)).c_str());
    return 0;
}

std::vector<std::string> keysFor(std::string_view number, std::string_view label) {
    std::vector<std::string> keys;
    std::string num(number);
    while (!num.empty() && (num.back() == '*' || num.back() == ' ')) num.pop_back();
    keys.push_back("#" + num);
    std::string l = lower(label);
    auto season = [&](std::string_view s) -> const char* {
        if (s.find("advent") != std::string_view::npos) return "adv";
        if (s.find("lent") != std::string_view::npos) return "lent";
        if (s.find("easter") != std::string_view::npos) return "eas";
        if (s.find("ordinary") != std::string_view::npos) return "ot";
        return nullptr;
    };
    size_t sun = l.find(" sunday ");
    if (sun != std::string::npos && l.find("week") == std::string::npos) {
        int n = firstNumber(l);
        const char* s = season(l.substr(sun));
        if (n > 0 && s && l.find(" after ") == std::string::npos) keys.push_back(std::string("S/") + s + "/" + std::to_string(n));
        return keys;
    }
    size_t dash = l.rfind(" - ");
    int dow = dash != std::string::npos ? dayIndex(l.substr(dash + 3)) : -1;
    if (l.rfind("week ", 0) == 0 && dow > 0) {
        keys.push_back("W/ot/" + std::to_string(firstNumber(l)) + "/" + std::to_string(dow));
    } else if (l.find(" week of ") != std::string::npos && dow > 0) {
        const char* s = season(l);
        if (s) keys.push_back(std::string("W/") + s + "/" + std::to_string(firstNumber(l)) + "/" + std::to_string(dow));
    } else if (l.rfind("octave of easter", 0) == 0 && dow > 0) {
        keys.push_back("W/eas/1/" + std::to_string(dow));
    } else if (l.rfind("holy week", 0) == 0 && dow > 0) {
        keys.push_back("W/holy/0/" + std::to_string(dow));
    } else if (l.find("after ash wed") != std::string::npos) {
        keys.push_back("W/ash/0/" + std::to_string(dayIndex(l)));
    } else if (l.find("after epiphany") != std::string::npos && l.find("sunday") == std::string::npos) {
        keys.push_back("W/epi/0/" + std::to_string(dayIndex(l)));
    } else if (l.rfind("december ", 0) == 0 || l.rfind("dec. ", 0) == 0) {
        keys.push_back("D/12/" + std::to_string(firstNumber(l)));
    } else if (l.rfind("jan. ", 0) == 0 || l.rfind("[jan. ", 0) == 0) {
        keys.push_back("D/1/" + std::to_string(firstNumber(l)));
    }
    return keys;
}

const char* const kOrdEn[] = {"", "First", "Second", "Third", "Fourth", "Fifth", "Sixth", "Seventh", "Eighth", "Ninth", "Tenth",
    "Eleventh", "Twelfth", "Thirteenth", "Fourteenth", "Fifteenth", "Sixteenth", "Seventeenth", "Eighteenth", "Nineteenth", "Twentieth",
    "Twenty-first", "Twenty-second", "Twenty-third", "Twenty-fourth", "Twenty-fifth", "Twenty-sixth", "Twenty-seventh", "Twenty-eighth",
    "Twenty-ninth", "Thirtieth", "Thirty-first", "Thirty-second", "Thirty-third", "Thirty-fourth"};
const char* const kOrdAf[] = {"", "Eerste", "Tweede", "Derde", "Vierde", "Vyfde", "Sesde", "Sewende", "Agtste", "Negende", "Tiende",
    "Elfde", "Twaalfde", "Dertiende", "Veertiende", "Vyftiende", "Sestiende", "Sewentiende", "Agtiende", "Negentiende", "Twintigste",
    "Eenentwintigste", "Twee\xC3\xABntwintigste", "Drie\xC3\xABntwintigste", "Vierentwintigste", "Vyfentwintigste", "Sesentwintigste",
    "Sewenentwintigste", "Agtentwintigste", "Negenentwintigste", "Dertigste", "Eenendertigste", "Twee\xC3\xAB" "ndertigste",
    "Drie\xC3\xAB" "ndertigste", "Vierendertigste"};
const char* const kDayEn[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* const kDayAf[] = {"Sondag", "Maandag", "Dinsdag", "Woensdag", "Donderdag", "Vrydag", "Saterdag"};
const char* const kMonthEn[] = {"", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
const char* const kMonthAf[] = {"", "Januarie", "Februarie", "Maart", "April", "Mei", "Junie", "Julie", "Augustus", "September", "Oktober", "November", "Desember"};

std::string ord(int n, bool af) { return (n >= 1 && n <= 34) ? (af ? kOrdAf[n] : kOrdEn[n]) : std::to_string(n); }
std::string lowerFirst(std::string s) {
    if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z') s[0] = char(s[0] + 32);
    return s;
}
std::string dateText(Date d, bool af) { return std::to_string(d.d) + " " + (af ? kMonthAf[d.m] : kMonthEn[d.m]); }

}

std::vector<Span> Calendar::spans(std::string_view osis) const {
    std::vector<Span> out;
    if (!canon_) return out;
    ShiftGuard guard(*canon_);
    size_t p = 0;
    while (p <= osis.size()) {
        size_t e = osis.find(';', p);
        if (e == std::string_view::npos) e = osis.size();
        std::string_view piece = osis.substr(p, e - p);
        Span sp;
        if (!piece.empty() && parseOsis(*canon_, piece, sp)) {
            if (!out.empty() && sp.a >= out.back().a && sp.a <= out.back().b + 1) out.back().b = std::max(out.back().b, sp.b);
            else out.push_back(sp);
        }
        p = e + 1;
    }
    return out;
}

void Calendar::load(const Library& lib) {
    canon_ = &lib.canon;
    roman_.clear();
    eachLine(lib.raw(sec::CalRoman), [&](std::string_view line) {
        auto f = fields(line);
        if (f.size() < 7) return;
        Row r;
        r.cycle = std::string(f[1]);
        r.label = std::string(f[2]);
        for (int k = 3; k < 7; ++k) r.parts.push_back(spans(f[k]));
        for (const std::string& key : keysFor(f[0], f[2])) roman_.emplace(key, r);
    });
    saints_.clear();
    eachLine(lib.raw(sec::CalSaints), [&](std::string_view line) {
        auto f = fields(line);
        if (f.size() < 9) return;
        Saint s;
        s.month = atoi(std::string(f[0]).c_str());
        s.day = atoi(std::string(f[1]).c_str());
        s.number = std::string(f[2]);
        s.rank = std::string(f[3]);
        s.name = std::string(f[4]);
        for (int k = 5; k < 9; ++k) s.readings.emplace_back(f[k]);
        if (s.rank.find("USA") != std::string::npos || s.rank.find("SJ") != std::string::npos || s.rank.find("Can") != std::string::npos) return;
        saints_.push_back(std::move(s));
    });
    plan_.clear();
    eachLine(lib.raw(sec::CalPlan), [&](std::string_view line) {
        auto f = fields(line);
        if (f.size() < 5) return;
        Plan p;
        for (int k = 1; k < 5; ++k) p.parts.push_back(spans(f[k]));
        plan_.push_back(std::move(p));
    });
    luther_.clear();
    eachLine(lib.raw(sec::CalLuther), [&](std::string_view line) {
        auto f = fields(line);
        if (f.size() < 6) return;
        Luther l;
        l.slug = std::string(f[1]);
        l.title = std::string(f[2]);
        for (int k = 3; k < 6; ++k) l.parts.push_back(spans(f[k]));
        luther_[l.slug] = std::move(l);
    });
    devos_.clear();
    eachLine(lib.raw(sec::Devotion), [&](std::string_view line) {
        auto f = fields(line);
        if (f.size() < 7) return;
        Devo d;
        d.month = atoi(std::string(f[0]).c_str());
        d.day = atoi(std::string(f[1]).c_str());
        d.evening = f[2] == "E";
        d.osis = std::string(f[3]);
        d.ref = std::string(f[4]);
        d.quote = std::string(f[5]);
        d.body = std::string(f[6]);
        devos_.push_back(std::move(d));
    });
}

const Calendar::Row* Calendar::find(const std::string& key, const std::string& cycle) const {
    auto range = roman_.equal_range(key);
    const Row* any = nullptr;
    const Row* all = nullptr;
    for (auto it = range.first; it != range.second; ++it) {
        bool filled = false;
        for (const auto& p : it->second.parts) filled = filled || !p.empty();
        if (!filled) continue;
        if (it->second.cycle == cycle) return &it->second;
        if (it->second.cycle == "ABC" && !all) all = &it->second;
        if (!any) any = &it->second;
    }
    return all ? all : any;
}

Today Calendar::day(Tradition t, Date date, Lang lang) const { return day(lectionaryFor(t), date, lang); }

Today Calendar::day(Lectionary l, Date date, Lang lang) const {
    switch (l) {
        case Lectionary::Roman: return roman(date, lang);
        case Lectionary::Lutheran: return lutheran(date, lang);
        case Lectionary::LordsDay: return lordsDay(date, lang);
        case Lectionary::Spurgeon: return spurgeon(date, lang);
        default: return mcheyne(date, lang);
    }
}

Today Calendar::roman(Date date, Lang lang) const {
    bool af = lang == Lang::Afrikaans;
    Today out;
    int d = dayNumber(date), dow = weekday(d), Y = date.y;
    int adv = adventOne(Y);
    int lit = d >= adv ? Y + 1 : Y;
    std::string sunCycle(1, "CAB"[lit % 3]);
    std::string wkCycle = (lit % 2) ? "I" : "II";
    int E = easterDay(Y), ash = E - 46;
    int xmas = dayNumber(Date{Y, 12, 25});
    int epi = dayNumber(Date{Y, 1, 6});
    int bap = sundayAfter(epi);
    std::string key, cycle, en, afr, season, seasonAf;
    int rank = 13;
    Colour col = Colour::Green;
    auto weekdayOf = [&](const char* seasonEn, const char* seasonAfr, int week) {
        en = std::string(kDayEn[dow]) + " of the " + ord(week, false) + " Week " + seasonEn;
        afr = std::string(kDayAf[dow]) + " van die " + lowerFirst(ord(week, true)) + " week " + seasonAfr;
    };
    if (d >= xmas) {
        season = "Christmas";
        seasonAf = "Kerstyd";
        col = Colour::White;
        int hf = -1;
        for (int k = xmas + 1; k <= xmas + 6; ++k)
            if (weekday(k) == 0) hf = k;
        if (hf < 0) hf = xmas + 5;
        if (d == xmas) { key = "#16"; rank = 1; en = "The Nativity of the Lord"; afr = "Kersfees, die geboorte van die Here"; }
        else if (d == hf) { key = "#17"; cycle = "ABC"; rank = 5; en = "The Holy Family of Jesus, Mary and Joseph"; afr = "Die Heilige Familie"; }
        else {
            key = "D/12/" + std::to_string(date.d);
            rank = date.d <= 28 ? 7 : 9;
            static const char* const names[][2] = {{"St. Stephen, the first martyr", "Stefanus, die eerste martelaar"}, {"St. John, apostle and evangelist", "Johannes, apostel en evangelis"}, {"The Holy Innocents, martyrs", "Die onskuldige kinders, martelare"}};
            if (date.d <= 28) { en = names[date.d - 26][0]; afr = names[date.d - 26][1]; col = date.d == 27 ? Colour::White : Colour::Red; }
            else { en = ord(date.d - 24, false) + " Day within the Octave of Christmas"; afr = ord(date.d - 24, true) + " dag in die Kersoktaaf"; }
        }
    } else if (d >= adv) {
        season = "Advent";
        seasonAf = "Advent";
        col = Colour::Violet;
        int k = 1 + (d - adv) / 7;
        if (dow == 0) {
            key = "S/adv/" + std::to_string(k);
            cycle = sunCycle;
            rank = 2;
            if (k == 3) col = Colour::Rose;
            en = ord(k, false) + " Sunday of Advent";
            afr = ord(k, true) + " Sondag van Advent";
        } else if (date.d >= 17) {
            key = "D/12/" + std::to_string(date.d);
            rank = 9;
            en = "Advent weekday, " + dateText(date, false);
            afr = "Adventsweekdag, " + dateText(date, true);
        } else {
            key = "W/adv/" + std::to_string(k) + "/" + std::to_string(dow);
            weekdayOf("of Advent", "van Advent", k);
        }
    } else if (d <= bap) {
        season = "Christmas";
        seasonAf = "Kerstyd";
        col = Colour::White;
        if (date.m == 1 && date.d == 1) { key = "#18"; rank = 3; en = "Mary, the Holy Mother of God"; afr = "Maria, die heilige Moeder van God"; }
        else if (d == epi) { key = "#20"; rank = 1; en = "The Epiphany of the Lord"; afr = "Epifanie van die Here"; }
        else if (d == bap) { key = "#21"; cycle = "ABC"; rank = 5; en = "The Baptism of the Lord"; afr = "Die doop van die Here"; }
        else if (dow == 0) { key = "#19"; rank = 6; en = "Second Sunday after Christmas"; afr = "Tweede Sondag na Kersfees"; }
        else if (d < epi) { key = "D/1/" + std::to_string(date.d); en = "Christmas weekday, " + dateText(date, false); afr = "Kersweekdag, " + dateText(date, true); }
        else { key = "W/epi/0/" + std::to_string(dow); en = std::string(kDayEn[dow]) + " after Epiphany"; afr = std::string(kDayAf[dow]) + " na Epifanie"; }
    } else if (d < ash) {
        season = "Ordinary Time";
        seasonAf = "Jaar deur";
        int week = 1 + (d - bap) / 7;
        if (dow == 0) {
            key = "S/ot/" + std::to_string(week);
            cycle = sunCycle;
            rank = 6;
            en = ord(week, false) + " Sunday in Ordinary Time";
            afr = ord(week, true) + " Sondag deur die jaar";
        } else {
            key = "W/ot/" + std::to_string(week) + "/" + std::to_string(dow);
            cycle = wkCycle;
            weekdayOf("in Ordinary Time", "deur die jaar", week);
        }
    } else if (d < E - 7) {
        season = "Lent";
        seasonAf = "Vastyd";
        col = Colour::Violet;
        int lent1 = ash + 4;
        if (d == ash) { key = "#219"; rank = 2; en = "Ash Wednesday"; afr = "Aswoensdag"; }
        else if (d < lent1) { key = "W/ash/0/" + std::to_string(dow); rank = 9; en = std::string(kDayEn[dow]) + " after Ash Wednesday"; afr = std::string(kDayAf[dow]) + " na Aswoensdag"; }
        else {
            int k = 1 + (d - lent1) / 7;
            if (dow == 0) {
                key = "S/lent/" + std::to_string(k);
                cycle = sunCycle;
                rank = 2;
                if (k == 4) col = Colour::Rose;
                en = ord(k, false) + " Sunday of Lent";
                afr = ord(k, true) + " Sondag in die Vastyd";
            } else {
                key = "W/lent/" + std::to_string(k) + "/" + std::to_string(dow);
                rank = 9;
                weekdayOf("of Lent", "in die Vastyd", k);
            }
        }
    } else if (d < E) {
        season = "Holy Week";
        seasonAf = "Stille Week";
        rank = 2;
        col = Colour::Violet;
        if (d == E - 7) { key = "#38"; cycle = sunCycle; col = Colour::Red; en = "Palm Sunday of the Passion of the Lord"; afr = "Palmsondag van die lyding van die Here"; }
        else if (d == E - 3) { key = "#39"; rank = 1; col = Colour::White; en = "Thursday of the Lord's Supper"; afr = "Witdonderdag"; }
        else if (d == E - 2) { key = "#40"; rank = 1; col = Colour::Red; en = "Friday of the Passion of the Lord"; afr = "Goeie Vrydag"; }
        else if (d == E - 1) { key = "#41"; cycle = sunCycle; rank = 1; col = Colour::White; en = "Holy Saturday and the Easter Vigil"; afr = "Stille Saterdag en die Paasnag"; }
        else { key = "W/holy/0/" + std::to_string(dow); en = std::string(kDayEn[dow]) + " of Holy Week"; afr = std::string(kDayAf[dow]) + " in die Stille Week"; }
    } else if (d <= E + 49) {
        season = "Easter";
        seasonAf = "Paastyd";
        col = Colour::White;
        int k = 1 + (d - E) / 7;
        if (d == E) { key = "#42"; rank = 1; en = "Easter Sunday of the Resurrection of the Lord"; afr = "Paassondag, die opstanding van die Here"; }
        else if (d < E + 7) { key = "W/eas/1/" + std::to_string(dow); rank = 2; en = std::string(kDayEn[dow]) + " within the Octave of Easter"; afr = std::string(kDayAf[dow]) + " in die Paasoktaaf"; }
        else if (d == E + 39) { key = "#58"; cycle = sunCycle; rank = 1; en = "The Ascension of the Lord"; afr = "Hemelvaart van die Here"; }
        else if (d == E + 49) { key = "#63"; cycle = sunCycle; rank = 1; col = Colour::Red; en = "Pentecost Sunday"; afr = "Pinkstersondag"; }
        else if (dow == 0) { key = "S/eas/" + std::to_string(k); cycle = sunCycle; rank = 2; en = ord(k, false) + " Sunday of Easter"; afr = ord(k, true) + " Sondag van Pase"; }
        else { key = "W/eas/" + std::to_string(k) + "/" + std::to_string(dow); weekdayOf("of Easter", "van Pase", k); }
    } else {
        season = "Ordinary Time";
        seasonAf = "Jaar deur";
        int week = 34 - (adv - d - 1) / 7;
        int ci = int(sunCycle[0] == 'A' ? 0 : sunCycle[0] == 'B' ? 1 : 2);
        if (d == E + 56) { key = "#" + std::to_string(164 + ci); cycle = sunCycle; rank = 3; col = Colour::White; en = "The Most Holy Trinity"; afr = "Die Heilige Drie-eenheid"; }
        else if (d == E + 60) { key = "#" + std::to_string(167 + ci); cycle = sunCycle; rank = 3; col = Colour::White; en = "The Most Holy Body and Blood of Christ"; afr = "Die liggaam en bloed van Christus"; }
        else if (d == E + 68) { key = "#" + std::to_string(170 + ci); cycle = sunCycle; rank = 3; col = Colour::White; en = "The Most Sacred Heart of Jesus"; afr = "Die heilige hart van Jesus"; }
        else if (d == adv - 7) { key = "S/ot/34"; cycle = sunCycle; rank = 3; col = Colour::White; en = "Our Lord Jesus Christ, King of the Universe"; afr = "Christus Koning van die heelal"; }
        else if (dow == 0) { key = "S/ot/" + std::to_string(week); cycle = sunCycle; rank = 6; en = ord(week, false) + " Sunday in Ordinary Time"; afr = ord(week, true) + " Sondag deur die jaar"; }
        else { key = "W/ot/" + std::to_string(week) + "/" + std::to_string(dow); cycle = wkCycle; weekdayOf("in Ordinary Time", "deur die jaar", week); }
    }

    auto effective = [&](int month, int day) {
        int n = dayNumber(Date{Y, month, day});
        bool sundayLent = weekday(n) == 0 && n > ash && n < E;
        if (month == 12 && day == 8 && weekday(n) == 0) return n + 1;
        if (month == 3 && day == 19) {
            if (n >= E - 7 && n <= E + 7) return E - 8;
            if (sundayLent) return n + 1;
        }
        if (month == 3 && day == 25) {
            if (n >= E - 7 && n <= E + 7) return E + 8;
            if (sundayLent) return n + 1;
        }
        return n;
    };
    const Saint* best = nullptr;
    int bestRank = 99;
    for (const Saint& s : saints_) {
        if (effective(s.month, s.day) != d) continue;
        int r = 12;
        if (s.rank.rfind("Solemnity", 0) == 0) r = 3;
        else if (s.rank.rfind("Feast", 0) == 0) {
            bool lord = (s.month == 2 && s.day == 2) || (s.month == 8 && s.day == 6) || (s.month == 9 && s.day == 14) || (s.month == 11 && s.day == 9);
            r = lord ? 5 : 7;
        } else if (s.rank.rfind("Mem", 0) == 0) r = 10;
        if (s.month == 11 && s.day == 2) r = 3;
        if (r < bestRank) { bestRank = r; best = &s; }
    }
    std::vector<std::vector<Span>> parts;
    std::string memorial;
    bool saintWins = best && bestRank < rank && !(rank <= 2 && bestRank == 3);
    if (best && saintWins && bestRank <= 7) {
        en = best->name;
        afr = best->name;
        col = Colour::White;
        static const int redFeasts[][2] = {{4, 25}, {5, 3}, {5, 14}, {6, 29}, {7, 3}, {7, 25}, {8, 10}, {8, 24}, {9, 14}, {9, 21}, {10, 18}, {10, 28}, {11, 30}};
        for (auto& rf : redFeasts) if (rf[0] == best->month && rf[1] == best->day) col = Colour::Red;
        if (best->month == 11 && best->day == 2) col = Colour::Violet;
        for (const std::string& r : best->readings) {
            std::string pick = r;
            size_t eq = r.find('=');
            if (eq != std::string::npos) {
                size_t at = r.find(sunCycle + "=");
                pick.clear();
                if (at != std::string::npos) {
                    size_t end = r.find('|', at);
                    pick = r.substr(at + 2, end == std::string::npos ? std::string::npos : end - at - 2);
                }
            }
            parts.push_back(spans(pick));
        }
        bool any = false;
        for (auto& p : parts) any = any || !p.empty();
        if (!any) parts.clear();
    } else if (best && bestRank >= 10 && rank >= 9) {
        memorial = best->name;
    }
    if (parts.empty()) {
        const Row* row = find(key, cycle);
        if (row) parts = row->parts;
    }
    static const char* const labels[][2] = {{"First reading", "Eerste lesing"}, {"Psalm", "Psalm"}, {"Second reading", "Tweede lesing"}, {"Gospel", "Evangelie"}};
    for (size_t k = 0; k < parts.size() && k < 4; ++k)
        if (!parts[k].empty()) out.parts.push_back(DayPart{labels[k][af ? 1 : 0], parts[k]});
    out.title = af ? afr : en;
    std::string cyc = af ? "Sondagjaar " + sunCycle + ", weekdagjaar " + (wkCycle == "I" ? "I" : "II") : "Sunday cycle " + sunCycle + ", weekday cycle " + wkCycle;
    out.subtitle = (af ? seasonAf : season) + ", " + cyc;
    if (!memorial.empty()) out.note = (rank == 9 ? (af ? "Gedagtenis: " : "Commemoration of ") : (af ? "Gedagtenis: " : "Memorial of ")) + memorial;
    out.colour = col;
    return out;
}

Today Calendar::lutheran(Date date, Lang lang) const {
    bool af = lang == Lang::Afrikaans;
    Today out;
    int d = dayNumber(date), dow = weekday(d), Y = date.y;
    int E = easterDay(Y);
    std::string slug;
    bool festival = true;
    auto fixed = [&](int m, int dd) { return date.m == m && date.d == dd; };
    if (fixed(12, 24)) slug = "christmas-vigil";
    else if (fixed(12, 25)) slug = "christmas-day-1st";
    else if (fixed(12, 31)) slug = "new-years-eve";
    else if (fixed(1, 1)) slug = "the-name-of-jesus";
    else if (fixed(1, 6)) slug = "the-epiphany-of-our-lord";
    else if (fixed(2, 2)) slug = "the-presentation-of-our-lord";
    else if (fixed(10, 31)) slug = "reformation-day";
    else if (fixed(11, 1)) slug = "all-saints-day";
    else if (d == E - 46) slug = "ash-wednesday";
    else if (d == E - 3) slug = "maundy-thursday";
    else if (d == E - 2) slug = "good-friday";
    else if (d == E + 39) slug = "the-ascension-of-our-lord";
    else festival = false;
    static const char* const ordSlug[] = {"", "first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth", "eleventh", "twelfth",
        "thirteenth", "fourteenth", "fifteenth", "sixteenth", "seventeenth", "eighteenth", "nineteenth", "twentieth", "twenty-first", "twenty-second", "twenty-third", "twenty-fourth"};
    int S = d - dow;
    if (!festival) {
        Date sd = fromDayNumber(S);
        int jan6 = dayNumber(Date{sd.y, 1, 6});
        int sept = easterDay(sd.y) - 63;
        int e2 = easterDay(sd.y);
        int adv2 = adventOne(sd.y);
        if (S >= adv2 && !(sd.m == 12 && sd.d >= 25)) slug = std::string("the-") + ordSlug[1 + (S - adv2) / 7] + "-sunday-in-advent";
        else if (sd.m == 12 && sd.d >= 25) slug = "the-first-sunday-after-christmas";
        else if (sd.m == 1 && sd.d < 6) slug = "the-second-sunday-after-christmas";
        else if (S == jan6) slug = "the-epiphany-of-our-lord";
        else if (S > jan6 && S < sept) {
            int first = sundayAfter(jan6), last = sept - 7;
            int n = 1 + (S - first) / 7;
            if (S == last && last > first) slug = "the-transfiguration-of-our-lord";
            else slug = std::string("the-") + ordSlug[std::min(n, 5)] + "-sunday-after-the-epiphany";
        } else if (S == sept) slug = "septuagesima-sunday";
        else if (S == e2 - 56) slug = "sexagesima-sunday";
        else if (S == e2 - 49) slug = "quinquagesima-sunday";
        else if (S >= e2 - 42 && S <= e2 - 14) slug = std::string("the-") + ordSlug[1 + (S - (e2 - 42)) / 7] + "-sunday-in-lent";
        else if (S == e2 - 7) slug = "the-sixth-sunday-in-lentpalm-sunday";
        else if (S == e2) slug = "easter-day-1st";
        else if (S > e2 && S <= e2 + 42) slug = std::string("the-") + ordSlug[1 + (S - e2) / 7] + "-sunday-of-easter";
        else if (S == e2 + 49) slug = "the-day-of-pentecost-1st";
        else if (S == e2 + 56) slug = "holy-trinity-sunday";
        else if (S > e2 + 56 && S < adv2) {
            if (S == adv2 - 7) slug = "the-last-sunday-after-trinity";
            else if (S == adv2 - 14) slug = "the-second-last-sunday-after-trinity";
            else if (S == adv2 - 21) slug = "the-third-last-sunday-after-trinity";
            else slug = std::string("the-") + ordSlug[std::min(24, (S - (e2 + 56)) / 7)] + "-sunday-after-trinity";
        }
    }
    auto it = luther_.find(slug);
    if (it == luther_.end()) {
        out.title = af ? "Kerkjaar" : "Church year";
        return out;
    }
    static const struct { const char* slug; const char* latin; } latin[] = {
        {"the-first-sunday-in-lent", "Invocavit"}, {"the-second-sunday-in-lent", "Reminiscere"}, {"the-third-sunday-in-lent", "Oculi"},
        {"the-fourth-sunday-in-lent", "Laetare"}, {"the-fifth-sunday-in-lent", "Judica"}, {"the-sixth-sunday-in-lentpalm-sunday", "Palmarum"},
        {"the-second-sunday-of-easter", "Quasimodogeniti"}, {"the-third-sunday-of-easter", "Misericordias Domini"}, {"the-fourth-sunday-of-easter", "Jubilate"},
        {"the-fifth-sunday-of-easter", "Cantate"}, {"the-sixth-sunday-of-easter", "Rogate"}, {"the-seventh-sunday-of-easter", "Exaudi"},
        {"the-third-sunday-in-advent", "Gaudete"}, {"the-fourth-sunday-in-advent", "Rorate"}, {"the-first-sunday-in-advent", "Ad te levavi"}};
    std::string title = it->second.title;
    for (const char* tail : {" (1st)", ": 1st", " (2nd)", ": 2nd"}) {
        size_t at = title.find(tail);
        if (at != std::string::npos) title.erase(at);
    }
    for (size_t at; (at = title.find("\xE2\x80\x94")) != std::string::npos;) title.replace(at, 3, ", ");
    if (af) {
        static const struct { const char* slug; const char* af; } names[] = {
            {"christmas-vigil", "Oukersaand"}, {"christmas-day-1st", "Kersfees"}, {"christmas-day-2nd", "Tweede Kersdag"}, {"new-years-eve", "Oujaarsaand"},
            {"the-name-of-jesus", "Nuwejaar, die naam van Jesus"}, {"the-epiphany-of-our-lord", "Epifanie"}, {"the-presentation-of-our-lord", "Die voorstelling van die Here"},
            {"the-transfiguration-of-our-lord", "Die verheerliking van die Here"}, {"the-baptism-of-jesus", "Die doop van Jesus"}, {"septuagesima-sunday", "Septuagesima"},
            {"sexagesima-sunday", "Sexagesima"}, {"quinquagesima-sunday", "Quinquagesima"}, {"ash-wednesday", "Aswoensdag"}, {"the-sixth-sunday-in-lentpalm-sunday", "Palmsondag"},
            {"maundy-thursday", "Witdonderdag"}, {"good-friday", "Goeie Vrydag"}, {"easter-day-1st", "Paassondag"}, {"easter-day-2nd", "Paasmaandag"},
            {"the-ascension-of-our-lord", "Hemelvaartsdag"}, {"the-day-of-pentecost-1st", "Pinkstersondag"}, {"the-day-of-pentecost-2nd", "Pinkstermaandag"},
            {"holy-trinity-sunday", "Trinitatis"}, {"reformation-day", "Hervormingsdag"}, {"all-saints-day", "Allerheiligedag"},
            {"the-third-last-sunday-after-trinity", "Derdelaaste Sondag na Trinitatis"}, {"the-second-last-sunday-after-trinity", "Voorlaaste Sondag na Trinitatis"},
            {"the-last-sunday-after-trinity", "Laaste Sondag na Trinitatis"}};
        bool done = false;
        for (auto& n : names) if (slug == n.slug) { title = n.af; done = true; }
        if (!done) {
            int n = 0;
            for (int k = 1; k <= 24; ++k)
                if (slug.find(std::string("the-") + ordSlug[k] + "-sunday") == 0) n = k;
            std::string tail = slug.find("advent") != std::string::npos ? " Sondag van Advent" : slug.find("christmas") != std::string::npos ? " Sondag na Kersfees"
                : slug.find("epiphany") != std::string::npos ? " Sondag na Epifanie" : slug.find("lent") != std::string::npos ? " Sondag in die Lydenstyd"
                : slug.find("easter") != std::string::npos ? " Sondag van Pase" : " Sondag na Trinitatis";
            title = ord(n, true) + tail;
        }
    }
    for (auto& l : latin)
        if (slug == l.slug) title = std::string(l.latin) + ", " + (af ? lowerFirst(title) : (title.rfind("The ", 0) == 0 ? lowerFirst(title) : title));
    std::string inWeek = af ? title : (title.rfind("The ", 0) == 0 ? lowerFirst(title) : title);
    out.title = festival || dow == 0 ? title : (af ? "In die week van " : "In the week of ") + inWeek;
    out.subtitle = af ? "Die historiese lesrooster van die Lutherse kerk" : "The historic one-year lectionary";
    static const char* const labels[][2] = {{"Old Testament", "Ou Testament"}, {"Epistle", "Epistel"}, {"Gospel", "Evangelie"}};
    for (size_t k = 0; k < it->second.parts.size() && k < 3; ++k)
        if (!it->second.parts[k].empty()) out.parts.push_back(DayPart{labels[k][af ? 1 : 0], it->second.parts[k]});
    bool lent = slug.find("lent") != std::string::npos || slug == "ash-wednesday" || slug == "septuagesima-sunday" || slug == "sexagesima-sunday" || slug == "quinquagesima-sunday";
    bool white = slug.find("christmas") != std::string::npos || slug.find("easter") != std::string::npos || slug.find("epiphany") != std::string::npos || slug == "holy-trinity-sunday" || slug.find("transfiguration") != std::string::npos || slug.find("ascension") != std::string::npos || slug == "all-saints-day";
    out.colour = slug == "good-friday" ? Colour::Black : slug.find("pentecost") != std::string::npos || slug == "reformation-day" ? Colour::Red
        : slug.find("advent") != std::string::npos || lent ? Colour::Violet : white ? Colour::White : Colour::Green;
    return out;
}

Today Calendar::lordsDay(Date date, Lang lang) const {
    bool af = lang == Lang::Afrikaans;
    Today out;
    static const int starts[] = {1, 3, 6, 9, 12, 16, 20, 24, 26, 27, 29, 31, 33, 35, 37, 40, 45, 46, 50, 53, 54, 57, 59, 62, 65, 69, 72, 75, 78, 80, 83, 86, 88, 92, 96, 99, 101, 103, 104, 105, 108, 110, 112, 113, 116, 120, 122, 123, 124, 125, 126, 127, 130};
    int d = dayNumber(date);
    int S = d - weekday(d);
    int jan1 = dayNumber(Date{date.y, 1, 1});
    int first = jan1 + (7 - weekday(jan1)) % 7;
    int n = S < first ? 52 : std::clamp(1 + (S - first) / 7, 1, 52);
    out.lordsDay = n;
    out.firstQ = starts[n - 1];
    out.lastQ = starts[n] - 1;
    out.title = (af ? "Sondag " : "Lord's Day ") + std::to_string(n);
    out.subtitle = af ? "Heidelbergse Kategismus, vraag " + std::to_string(out.firstQ) + (out.lastQ > out.firstQ ? " tot " + std::to_string(out.lastQ) : "")
                      : "Heidelberg Catechism, question " + std::to_string(out.firstQ) + (out.lastQ > out.firstQ ? " to " + std::to_string(out.lastQ) : "");
    int E = easterDay(date.y);
    struct Feast { int day; const char* en; const char* af; };
    const Feast feasts[] = {
        {dayNumber(Date{date.y, 12, 25}), "Christmas Day", "Kersfees"}, {dayNumber(Date{date.y, 12, 26}), "The second day of Christmas", "Tweede Kersdag"},
        {jan1, "New Year's Day, the circumcision of Christ", "Nuwejaarsdag, die besnydenis van Christus"}, {E, "Easter Day", "Paassondag"},
        {E + 1, "The second day of Easter", "Paasmaandag"}, {E + 39, "Ascension Day", "Hemelvaartsdag"}, {E + 49, "Pentecost", "Pinksterfees"},
        {E + 50, "The second day of Pentecost", "Pinkstermaandag"}};
    for (const Feast& f : feasts)
        if (f.day == d) out.note = std::string(af ? f.af : f.en) + (af ? ", 'n feesdag van die Dordtse Kerkorde, artikel 67" : ", a feast kept under the Church Order of Dort, article 67");
    return out;
}

Today Calendar::mcheyne(Date date, Lang lang) const {
    bool af = lang == Lang::Afrikaans;
    Today out;
    int d = dayNumber(date);
    int index = d - dayNumber(Date{date.y, 1, 1});
    bool leap = (date.y % 4 == 0 && date.y % 100 != 0) || date.y % 400 == 0;
    if (leap && date.m > 2) index -= 1;
    if (plan_.empty()) return out;
    index = std::clamp(index, 0, int(plan_.size()) - 1);
    const Plan& p = plan_[index];
    out.title = af ? "M'Cheyne se leesrooster, " + dateText(date, true) : "M'Cheyne's calendar, " + dateText(date, false);
    out.subtitle = af ? "Die Ou Testament een keer, die Nuwe Testament en die Psalms twee keer per jaar" : "The Old Testament once, the New Testament and the Psalms twice in the year";
    if (weekday(d) == 0) out.note = af ? "Die dag van die Here" : "The Lord's Day";
    std::vector<Span> family = p.parts[0], secret = p.parts[2];
    family.insert(family.end(), p.parts[1].begin(), p.parts[1].end());
    secret.insert(secret.end(), p.parts[3].begin(), p.parts[3].end());
    out.parts.push_back(DayPart{af ? "Huisgesin" : "Family", family});
    out.parts.push_back(DayPart{af ? "Binnekamer" : "Secret", secret});
    return out;
}

Today Calendar::spurgeon(Date date, Lang lang) const {
    bool af = lang == Lang::Afrikaans;
    Today out;
    out.title = af ? "Oggend en aand, " + dateText(date, true) : "Morning and Evening, " + dateText(date, false);
    out.subtitle = af ? "C. H. Spurgeon se dagboek, 1865" : "C. H. Spurgeon's daily readings, 1865";
    if (weekday(dayNumber(date)) == 0) out.note = af ? "Die dag van die Here" : "The Lord's Day";
    for (const Devo& d : devos_) {
        if (d.month != date.m || d.day != date.d) continue;
        Devotion dv;
        dv.evening = d.evening;
        dv.ref = d.ref;
        dv.quote = d.quote;
        dv.spans = spans(d.osis);
        size_t p = 0;
        while (p <= d.body.size()) {
            size_t e = d.body.find("\xE2\x80\xA9", p);
            if (e == std::string::npos) e = d.body.size();
            if (e > p) dv.paras.push_back(d.body.substr(p, e - p));
            p = e + 3;
        }
        out.parts.push_back(DayPart{d.evening ? (af ? "Aand" : "Evening") : (af ? "Oggend" : "Morning"), dv.spans});
        out.devotions.push_back(std::move(dv));
    }
    return out;
}

}
