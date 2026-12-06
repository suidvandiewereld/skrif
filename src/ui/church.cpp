#include "app.h"
#include <algorithm>
#include <cmath>
#include <cwctype>

namespace skrif {

namespace {

Color alpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

void link(Block& b, size_t start, size_t len, Action act, Role role = Role::Rubric) {
    b.links.push_back(Block::Link{uint32_t(start), uint32_t(len), std::move(act)});
    b.tints.push_back(Block::Tint{uint32_t(start), uint32_t(len), role, Face::Body, 0});
}

struct Choice {
    Tradition t;
    const char* name[2];
    const char* standards[2];
    const char* motto[2];
    const char* source[2];
    const char* year[2];
};

const Choice kChoices[] = {
    {Tradition::Catholic, {"Catholic", "Katoliek"}, {"Trent, the Roman lectionary, the Douay-Rheims", "Trente, die Romeinse lesrooster, die Douay-Rheims"},
     {"I will give unto thee the keys of the kingdom of heaven.", "Ek sal jou die sleutels van die koninkryk van die hemele gee."}, {"Matthew 16:19", "Matteus 16:19"},
     {"1563, the last session of the Council of Trent", "1563, die laaste sitting van die Konsilie van Trente"}},
    {Tradition::Continental, {"Continental Reformed", "Gereformeerd"}, {"The Three Forms of Unity", "Die Drie Formuliere van Eenheid"},
     {"My heart I offer to you, Lord, promptly and sincerely.", "My hart bied ek U aan, Here, gewillig en opreg."}, {"The seal of John Calvin", "Die se\xC3\xABl van Johannes Calvyn"}, {"", ""}},
    {Tradition::Presbyterian, {"Presbyterian", "Presbiteriaans"}, {"Westminster Confession and Catechisms", "Westminster Belydenis en Kategismusse"},
     {"And the bush was not consumed.", "Die doringbos word nie verteer nie."}, {"Exodus 3:2", "Eksodus 3:2"},
     {"1647, the Westminster Confession adopted in Scotland", "1647, die Westminster Belydenis in Skotland aanvaar"}},
    {Tradition::Baptist, {"Reformed Baptist", "Gereformeerde Baptis"}, {"1689 Confession, Keach's Catechism", "Belydenis van 1689, Keach se Kategismus"},
     {"We are buried with him by baptism.", "Ons is dus saam met Hom begrawe deur die doop."}, {"Romans 6:4", "Romeine 6:4"},
     {"1689, the Second London Confession", "1689, die Tweede Londense Belydenis"}},
    {Tradition::Lutheran, {"Lutheran", "Luthers"}, {"Augsburg Confession, Book of Concord, the church year", "Augsburgse Belydenis, Konkordieboek, die kerkjaar"},
     {"The word of the Lord endureth for ever.", "Die woord van die Here bly tot in ewigheid."}, {"1 Peter 1:25", "1 Petrus 1:25"},
     {"1530, the Augsburg Confession", "1530, die Augsburgse Belydenis"}},
    {Tradition::Other, {"Another church", "'n Ander kerk"}, {"The creeds of the early church", "Die belydenisse van die vro\xC3\xAB kerk"},
     {"I believe in one God, the Father Almighty.", "Ek glo in een God, die almagtige Vader."}, {"The Nicene Creed", "Die Geloofsbelydenis van Nicea"},
     {"325, the Council of Nicaea", "325, die Konsilie van Nicea"}},
};

}

const char* churchStandards(Tradition t, Lang lang) {
    for (const Choice& c : kChoices)
        if (c.t == t) return c.standards[lang == Lang::Afrikaans ? 1 : 0];
    return "";
}

namespace {

struct Effect {
    const char* label[2];
    const char* text[2];
};

std::vector<Effect> effectsOf(Tradition t) {
    const Effect booksPlain{{"Books", "Boeke"}, {"The sixty-six books stand in their usual order.", "Die ses-en-sestig boeke staan in hulle gewone orde."}};
    const Effect reformedReading{{"Disputed passages", "Betwiste gedeeltes"},
        {"On passages the churches read differently, such as John 6, Matthew 16 and James 2, the Reformed reading comes first. The Catholic and Lutheran readings sit folded beneath it.",
         "By gedeeltes wat die kerke verskillend lees, soos Johannes 6, Matteus 16 en Jakobus 2, kom die Gereformeerde lesing eerste. Die Katolieke en Lutherse lesings l\xC3\xAA opgevou daaronder."}};
    const Effect reformedLaw{{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry the Reformed numbering, with images as the second.", "Die gebooie dra die Gereformeerde nommering, met beelde as die tweede."}};
    switch (t) {
        case Tradition::Catholic:
            return {
                {{"Books", "Boeke"}, {"Tobit and Judith follow Nehemiah, and the books of the Maccabees close the histories. Wisdom and Sirach follow the Song of Solomon, and Baruch follows Lamentations. The Greek parts of Esther and Daniel stand after their books, and the psalm headings carry the Vulgate number beside the Hebrew.",
                                      "Tobit en Judit volg op Nehemia, en die boeke van die Makkabe\xC3\xABrs sluit die geskiedboeke af. Wysheid en Sirag volg op Hooglied, en Barug volg op Klaagliedere. Die Griekse dele van Ester en Dani\xC3\xABl staan n\xC3\xA1 hulle boeke, en die opskrifte van die psalms dra die Vulgaatnommer langs die Hebreeuse nommer."}},
                {{"Text", "Teks"}, {"The Douay-Rheims opens beside the King James Version.", "Die Douay-Rheims open langs die King James Version."}},
                {{"Confessions", "Belydenisse"}, {"The canons and decrees of the Council of Trent stand first in the margin, after the creeds of the early church.", "Die kanons en dekrete van die Konsilie van Trente staan eerste in die kantlyn, n\xC3\xA1 die belydenisse van die vro\xC3\xAB kerk."}},
                {{"Disputed passages", "Betwiste gedeeltes"}, {"On passages the churches read differently, such as John 6, Matthew 16 and James 2, the Catholic reading comes first. The Reformed and Lutheran readings sit folded beneath it.",
                                                            "By gedeeltes wat die kerke verskillend lees, soos Johannes 6, Matteus 16 en Jakobus 2, kom die Katolieke lesing eerste. Die Gereformeerde en Lutherse lesings l\xC3\xAA opgevou daaronder."}},
                {{"Today", "Vandag"}, {"Today opens on the day of the Roman calendar, with its season, feast and Mass readings.", "Vandag open by die dag van die Romeinse kalender, met sy seisoen, fees en mislesings."}},
                {{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry the numbering of Augustine: images fall under the first, and coveting divides into the ninth and tenth.", "Die gebooie dra Augustinus se nommering: beelde val onder die eerste, en begeerte verdeel in die negende en tiende."}},
            };
        case Tradition::Continental:
            return {
                {{"Books", "Boeke"}, {"The sixty-six books stand in their usual order. The Apocrypha stay off the shelf, as the Belgic Confession, article 6, sets them apart from Holy Scripture.", "Die ses-en-sestig boeke staan in hulle gewone orde. Die Apokriewe bly van die rak af, soos die Nederlandse Geloofsbelydenis, artikel 6, hulle van die Heilige Skrif onderskei."}},
                {{"Confessions", "Belydenisse"}, {"The Belgic Confession, the Heidelberg Catechism and the Canons of Dort stand first in the margin, after the creeds of the early church.", "Die Nederlandse Geloofsbelydenis, die Heidelbergse Kategismus en die Dordtse Leerre\xC3\xABls staan eerste in die kantlyn, n\xC3\xA1 die belydenisse van die vro\xC3\xAB kerk."}},
                reformedReading,
                {{"Today", "Vandag"}, {"Today opens on the Lord's Day of the Heidelberg Catechism for the week, and marks the feast days of the Church Order of Dort.", "Vandag open by die Sondag van die Heidelbergse Kategismus vir die week, en merk die feesdae van die Dordtse Kerkorde."}},
                {{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry the numbering of the Heidelberg Catechism, with images as the second.", "Die gebooie dra die nommering van die Heidelbergse Kategismus, met beelde as die tweede."}},
            };
        case Tradition::Presbyterian:
            return {
                {{"Books", "Boeke"}, {"The sixty-six books stand in their usual order. The Apocrypha stay out of the canon, as the Westminster Confession 1.3 directs.", "Die ses-en-sestig boeke staan in hulle gewone orde. Die Apokriewe bly buite die kanon, soos die Westminster Belydenis 1.3 bepaal."}},
                {{"Confessions", "Belydenisse"}, {"The Westminster Confession and the Larger and Shorter Catechisms stand first in the margin, after the creeds of the early church.", "Die Westminster Belydenis en die Groter en Korter Kategismus staan eerste in die kantlyn, n\xC3\xA1 die belydenisse van die vro\xC3\xAB kerk."}},
                reformedReading,
                {{"Today", "Vandag"}, {"Today opens on Robert Murray M'Cheyne's calendar, which reads the Old Testament once and the New Testament and Psalms twice a year.", "Vandag open by Robert Murray M'Cheyne se leesrooster, wat die Ou Testament een keer en die Nuwe Testament en Psalms twee keer per jaar lees."}},
                {{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry the numbering of the Shorter Catechism, with images as the second.", "Die gebooie dra die nommering van die Korter Kategismus, met beelde as die tweede."}},
            };
        case Tradition::Baptist:
            return {
                {{"Books", "Boeke"}, {"The sixty-six books stand in their usual order. The Apocrypha stay out of the canon, as the 1689 Confession 1.3 directs.", "Die ses-en-sestig boeke staan in hulle gewone orde. Die Apokriewe bly buite die kanon, soos die Belydenis van 1689, 1.3 bepaal."}},
                {{"Confessions", "Belydenisse"}, {"The 1689 Baptist Confession and Keach's Catechism stand first in the margin, after the creeds of the early church.", "Die Baptistebelydenis van 1689 en Keach se Kategismus staan eerste in die kantlyn, n\xC3\xA1 die belydenisse van die vro\xC3\xAB kerk."}},
                {{"Disputed passages", "Betwiste gedeeltes"}, {"The Reformed reading comes first. On baptism and the covenant, where Baptists part from other Reformed churches, the Reformed Baptist reading leads.", "Die Gereformeerde lesing kom eerste. Oor die doop en die verbond, waar Baptiste van ander Gereformeerde kerke verskil, lei die Gereformeerde Baptiste se lesing."}},
                {{"Today", "Vandag"}, {"Today opens on Spurgeon's Morning and Evening for the date.", "Vandag open by Spurgeon se Oggend en Aand vir die datum."}},
                reformedLaw,
            };
        case Tradition::Lutheran:
            return {
                {{"Books", "Boeke"}, {"The Old Testament comes first, then the Apocrypha in the order of Luther's Bible of 1534, then the New Testament with Hebrews, James, Jude and Revelation at the end, where Luther placed them.", "Die Ou Testament kom eerste, dan die Apokriewe in die orde van Luther se Bybel van 1534, dan die Nuwe Testament met Hebre\xC3\xABrs, Jakobus, Judas en Openbaring aan die einde, waar Luther hulle geplaas het."}},
                {{"Confessions", "Belydenisse"}, {"The Augsburg Confession, the Smalcald Articles, Luther's two catechisms and the Formula of Concord stand first in the margin, after the creeds of the early church.", "Die Augsburgse Belydenis, die Schmalkaldiese Artikels, Luther se twee kategismusse en die Konkordieformule staan eerste in die kantlyn, n\xC3\xA1 die belydenisse van die vro\xC3\xAB kerk."}},
                {{"Disputed passages", "Betwiste gedeeltes"}, {"The Lutheran reading comes first, and the Catholic and Reformed readings sit folded beneath it.", "Die Lutherse lesing kom eerste, en die Katolieke en Gereformeerde lesings l\xC3\xAA opgevou daaronder."}},
                {{"Today", "Vandag"}, {"Today opens on the Sunday of the historic church year, with its Old Testament lesson, Epistle and Gospel.", "Vandag open by die Sondag van die historiese kerkjaar, met sy Ou-Testamentiese lesing, Epistel en Evangelie."}},
                {{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry Luther's numbering from the Small Catechism, with images under the first.", "Die gebooie dra Luther se nommering uit die Klein Kategismus, met beelde onder die eerste."}},
            };
        default:
            return {
                booksPlain,
                {{"Confessions", "Belydenisse"}, {"The creeds of the early church stand first in the margin, and every church's confessions follow.", "Die belydenisse van die vro\xC3\xAB kerk staan eerste in die kantlyn, en elke kerk se belydenisse volg."}},
                {{"Disputed passages", "Betwiste gedeeltes"}, {"Every tradition's reading opens side by side, with none placed first.", "Elke tradisie se lesing open langs mekaar, sonder dat een eerste staan."}},
                {{"Today", "Vandag"}, {"Today opens on M'Cheyne's calendar of daily readings.", "Vandag open by M'Cheyne se daaglikse leesrooster."}},
                {{"Ten Commandments", "Tien Gebooie"}, {"The commandments carry the numbering of the Orthodox and Reformed churches, with images as the second.", "Die gebooie dra die nommering van die Ortodokse en Gereformeerde kerke, met beelde as die tweede."}},
            };
    }
}

Color liturgical(Colour c, const Theme& t) {
    switch (c) {
        case Colour::Violet: return rgb(98, 64, 122);
        case Colour::Rose: return rgb(190, 120, 136);
        case Colour::White: return t.faint;
        case Colour::Green: return rgb(64, 104, 72);
        case Colour::Red: return t.rubric;
        case Colour::Black: return t.ink;
        default: return t.rule;
    }
}

}

void App::rebuildShelf() {
    shelf_ = shelfFor(prefs_.apocrypha, prefs_.lutherNT);
    shelfMask_.assign(kBooks, 0);
    for (int b : shelf_.books) shelfMask_[b] = 1;
    if (searcher_) searcher_->limit(shelfMask_);
    const Canon& c = lib_.canon;
    chapterPos_.assign(c.chapterCount(), -1);
    posChapter_.clear();
    for (int b : shelf_.books)
        for (int ci = c.chapterStart[b]; ci < c.chapterStart[b + 1]; ++ci) {
            if (c.versesIn[ci] == 0) continue;
            chapterPos_[ci] = int(posChapter_.size());
            posChapter_.push_back(ci);
        }
    railCum_.clear();
}

int App::nextChapter(int ci) const {
    const Canon& c = lib_.canon;
    if (ci < 0 || ci >= c.chapterCount()) return -1;
    int pos = ci < int(chapterPos_.size()) ? chapterPos_[ci] : -1;
    if (pos >= 0) return pos + 1 < int(posChapter_.size()) ? posChapter_[pos + 1] : -1;
    int b = c.bookOfChapter[ci];
    for (int n = ci + 1; n < c.chapterStart[b + 1]; ++n)
        if (c.versesIn[n]) return n;
    return -1;
}

int App::prevChapter(int ci) const {
    const Canon& c = lib_.canon;
    if (ci < 0 || ci >= c.chapterCount()) return -1;
    int pos = ci < int(chapterPos_.size()) ? chapterPos_[ci] : -1;
    if (pos >= 0) return pos > 0 ? posChapter_[pos - 1] : -1;
    int b = c.bookOfChapter[ci];
    for (int n = ci - 1; n >= c.chapterStart[b]; --n)
        if (c.versesIn[n]) return n;
    return -1;
}

void App::setTradition(Tradition t) {
    bool first = tradition_ == Tradition::Unset;
    tradition_ = t;
    user_.set("tradition", traditionKey(t));
    churchDefaults(t);
    savePrefs();
    applyShelf();
    int dra = lib_.findTranslation("DRA");
    if (t == Tradition::Catholic && first) {
        if (dra >= 0 && std::find(columns_.begin(), columns_.end(), dra) == columns_.end() && columns_.size() < 4) columns_.push_back(dra);
    } else if (t != Tradition::Catholic && t != Tradition::Other && dra >= 0 && columns_.size() > 1) {
        auto it = std::find(columns_.begin() + 1, columns_.end(), dra);
        if (it != columns_.end()) columns_.erase(it);
    }
    applyNumbering();
    refreshReader();
    openReadings_.clear();
    user_.save();
}

int App::confRank(uint32_t doc) const {
    if (tradition_ == Tradition::Unset || tradition_ == Tradition::Other) return lib_.docs[doc].family == family::All ? 0 : 1;
    uint32_t f = lib_.docs[doc].family;
    if (f == family::All) return 1;
    return (f & familyOf(tradition_)) ? 0 : 2;
}

bool App::confShown(uint32_t doc) const {
    uint32_t f = lib_.docs[doc].family;
    if (f == family::All || prefs_.confs == ConfScope::Every) return true;
    if (prefs_.confs == ConfScope::Reformed) return (f & (family::Continental | family::Presbyterian | family::Baptist)) != 0;
    return tradition_ != Tradition::Unset && (f & familyOf(tradition_)) != 0;
}

std::vector<uint32_t> App::orderedCiting(int vid) const {
    Arr<uint32_t> cites = lib_.citing(vid);
    std::vector<uint32_t> out;
    for (uint32_t si : cites)
        if (confShown(lib_.secs[si].doc)) out.push_back(si);
    std::stable_sort(out.begin(), out.end(), [&](uint32_t a, uint32_t b) { return confRank(lib_.secs[a].doc) < confRank(lib_.secs[b].doc); });
    return out;
}

int App::catechismOn(int commandment) const {
    const char* code = tradition_ == Tradition::Continental ? "Heid. Cat." : tradition_ == Tradition::Presbyterian ? "WSC"
        : tradition_ == Tradition::Baptist ? "Keach" : tradition_ == Tradition::Lutheran ? "Sm. Cat." : nullptr;
    if (!code || commandment < 1 || commandment > 10) return -1;
    static const char* const ords[] = {"first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth"};
    std::string want = std::string(ords[commandment - 1]) + " commandment";
    for (size_t d = 0; d < lib_.docs.n; ++d) {
        if (std::string_view(lib_.str(lib_.docs[d].code)) != code) continue;
        const ConfDoc& doc = lib_.docs[d];
        for (uint32_t si = doc.secStart; si < doc.secStart + doc.secCount; ++si) {
            std::string hay = std::string(lib_.str(lib_.secs[si].question)) + " " + lib_.str(lib_.secs[si].title);
            for (char& ch : hay) ch = char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
            if (hay.find(want) != std::string::npos) return int(si);
        }
    }
    return -1;
}

static int findCitation(const Library& lib, const std::string& cite) {
    size_t best = 0;
    int bestDoc = -1;
    for (size_t d = 0; d < lib.docs.n; ++d) {
        std::string code = lib.str(lib.docs[d].code);
        if (cite.size() > code.size() + 1 && cite.compare(0, code.size(), code) == 0 && cite[code.size()] == ' ' && code.size() > best) {
            best = code.size();
            bestDoc = int(d);
        }
    }
    if (bestDoc < 0) return -1;
    std::string label = cite.substr(best + 1);
    const ConfDoc& doc = lib.docs[bestDoc];
    for (uint32_t si = doc.secStart; si < doc.secStart + doc.secCount; ++si)
        if (label == lib.str(lib.secs[si].label)) return int(si);
    return -1;
}

void App::addReading(const Locus& l, const Reading& r, bool primary, int locus) {
    std::string key = std::to_string(locus) + ":" + r.key;
    bool open = primary || openReadings_.count(key) || prefs_.disputes == Disputes::Open;
    std::wstring name = widen(readingName(r.key, lang_));
    std::wstring head = primary ? name : name + (open ? L"" : L"   " + trw("show", "wys"));
    Block& hb = addText(head, primary ? 13.5f : 14.0f, primary ? Role::Rubric : Role::Soft);
    if (!primary) {
        Action a;
        a.kind = Action::Expand;
        a.s = key;
        link(hb, 0, head.size(), a, open ? Role::Ink : Role::Soft);
    }
    if (!open) {
        addSpace(10);
        return;
    }
    addSpace(4);
    for (const std::string& para : r.paras) {
        addProse(para, 15.0f, primary ? Role::Soft : Role::Soft, -1);
        addSpace(8);
    }
    if (!r.cites.empty()) {
        Block& cb = addText(L"", 13.0f, Role::Faint, 1.55f);
        std::wstring text;
        for (const std::string& c : r.cites) {
            if (!text.empty()) text += L";  ";
            std::wstring w = widen(c);
            int si = findCitation(lib_, c);
            if (si >= 0) {
                Action a;
                a.kind = Action::Conf;
                a.a = si;
                cb.links.push_back(Block::Link{uint32_t(text.size()), uint32_t(w.size()), a});
                cb.tints.push_back(Block::Tint{uint32_t(text.size()), uint32_t(w.size()), Role::Soft, Face::Body, 0});
            }
            text += w;
        }
        cb.text = text;
        addSpace(10);
    }
    (void)l;
    addSpace(6);
}

void App::addReadingsBlock(int vid) {
    std::vector<int> loci = readings_.at(vid);
    if (loci.empty()) return;
    addSpace(22);
    addText(trw("Disputed passages", "Betwiste gedeeltes"), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(10);
    for (int li : loci) {
        const Locus& l = readings_.locus(li);
        Block& tb = addText(widen(l.title), 18.0f, Role::Ink, 1.3f);
        Action open;
        open.kind = Action::Reading;
        open.a = li;
        link(tb, 0, tb.text.size(), open, Role::Ink);
        std::wstring refs;
        {
            ShiftGuard guard(lib_.canon);
            for (const Span& s : l.refs) {
                if (!refs.empty()) refs += L";  ";
                refs += widen(formatSpan(lib_.canon, s, RefStyle::Abbrev, lang_));
            }
        }
        addText(refs, 13.0f, Role::Faint);
        addSpace(10);
        const Reading* mine = primaryReading(l, tradition_);
        if (mine) addReading(l, *mine, true, li);
        if (!mine || prefs_.disputes != Disputes::Hidden)
            for (const Reading* r : otherReadings(l, tradition_)) addReading(l, *r, false, li);
        addSpace(6);
    }
}

void App::buildReadingsDoc() {
    if (readingLocus_ < 0 || readingLocus_ >= readings_.count()) {
        addText(trw("Disputed passages", "Betwiste gedeeltes"), 23, Role::Ink, 1.25f);
        addSpace(6);
        bool mineFirst = tradition_ != Tradition::Unset && tradition_ != Tradition::Other;
        std::wstring church = mineFirst ? widen(traditionName(tradition_, lang_)) : std::wstring();
        std::wstring who = !mineFirst ? trw("Every reading opens side by side.", "Elke lesing open langs mekaar.")
                         : prefs_.disputes == Disputes::Hidden ? trw("Only readings of the ", "Net lesings van die ") + church + trw(" church show.", " kerk wys.")
                                                                : trw("Readings of ", "Lesings van die ") + church + trw(" come first.", " kerk kom eerste.");
        addText(who, 13.5f, Role::Faint);
        addSpace(18);
        ShiftGuard guard(lib_.canon);
        for (const ReadingTopic& tp : readings_.topics()) {
            addText(widen(tp.title), 17, Role::Ink, 1.35f);
            addSpace(6);
            for (int i = tp.first; i < tp.first + tp.count; ++i) {
                const Locus& l = readings_.locus(i);
                std::wstring title = widen(l.title);
                std::wstring refs;
                for (const Span& s : l.refs) {
                    if (!refs.empty()) refs += L"; ";
                    refs += widen(formatSpan(lib_.canon, s, RefStyle::Abbrev, lang_));
                }
                Block& b = addText(title + L"   " + refs, 15.0f, Role::Faint, 1.5f);
                Action a;
                a.kind = Action::Reading;
                a.a = i;
                link(b, 0, title.size(), a, Role::Soft);
                addSpace(5);
            }
            addSpace(14);
        }
        addSpace(30);
        return;
    }
    const Locus& l = readings_.locus(readingLocus_);
    {
        std::wstring back = trw("All disputed passages", "Alle betwiste gedeeltes");
        Block& b = addText(back, 12.5f, Role::Faint);
        Action a;
        a.kind = Action::Reading;
        a.a = -1;
        link(b, 0, back.size(), a, Role::Faint);
    }
    addSpace(8);
    addText(widen(l.title), 23, Role::Ink, 1.25f);
    addText(widen(readings_.topics()[l.topic].title), 13, Role::Faint);
    addSpace(12);
    {
        ShiftGuard guard(lib_.canon);
        auto refLine = [&](const std::vector<Span>& spans, const wchar_t* label) {
            if (spans.empty()) return;
            Block& b = addText(L"", 14.0f, Role::Faint, 1.55f);
            std::wstring text = label;
            for (const Span& s : spans) {
                std::wstring r = widen(formatSpan(lib_.canon, s, RefStyle::Abbrev, lang_));
                Action a;
                a.kind = Action::Go;
                a.a = s.a;
                a.b = s.b;
                if (text.size() > wcslen(label)) text += L";  ";
                b.links.push_back(Block::Link{uint32_t(text.size()), uint32_t(r.size()), a});
                b.tints.push_back(Block::Tint{uint32_t(text.size()), uint32_t(r.size()), Role::Rubric, Face::Body, 0});
                text += r;
            }
            b.text = text;
            addSpace(4);
        };
        refLine(l.refs, L"");
        refLine(l.see, tr("See also  ", "Sien ook  "));
    }
    addSpace(10);
    if (!l.refs.empty()) {
        int a = l.refs[0].a, b = std::min(l.refs[0].b, l.refs[0].a + 5);
        std::wstring text;
        for (int v = a; v <= b; ++v) {
            std::wstring one = versePlain(primary(), v);
            if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
            if (!text.empty()) text += L' ';
            text += one;
        }
        if (b < l.refs[0].b) text += L" \x2026";
        addText(text, 15.0f, Role::Faint, 1.55f).indent = 14;
        addSpace(18);
    }
    const Reading* mine = primaryReading(l, tradition_);
    if (mine) addReading(l, *mine, true, readingLocus_);
    if (!mine || prefs_.disputes != Disputes::Hidden)
        for (const Reading* r : otherReadings(l, tradition_)) addReading(l, *r, false, readingLocus_);
    addSpace(40);
}

Date App::today() const {
    if (todayFixed_) return todayDate_;
    LocalDate now = localDate();
    return Date{now.year, now.month, now.day};
}

void App::buildTodayDoc() {
    bool af = lang_ == Lang::Afrikaans;
    Date d = today();
    Today td = calendar_.day(prefs_.lectionary, d, lang_);
    {
        static const char* const days[2][7] = {{"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"}, {"Sondag", "Maandag", "Dinsdag", "Woensdag", "Donderdag", "Vrydag", "Saterdag"}};
        static const char* const months[2][13] = {{"", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
                                                  {"", "Januarie", "Februarie", "Maart", "April", "Mei", "Junie", "Julie", "Augustus", "September", "Oktober", "November", "Desember"}};
        std::wstring date = widen(days[af][weekday(dayNumber(d))]) + L" " + std::to_wstring(d.d) + L" " + widen(months[af][d.m]) + L" " + std::to_wstring(d.y);
        std::wstring prev = trw("Previous day", "Vorige dag"), next = trw("Next day", "Volgende dag"), now = trw("Today", "Vandag");
        std::wstring line = date + L"      " + prev + L"   " + next + (todayFixed_ ? L"   " + now : L"");
        Block& b = addText(line, 12.5f, Role::Faint);
        Action a;
        a.kind = Action::Command;
        a.s = "today:-1";
        link(b, date.size() + 6, prev.size(), a, Role::Soft);
        a.s = "today:+1";
        link(b, date.size() + 6 + prev.size() + 3, next.size(), a, Role::Soft);
        if (todayFixed_) {
            a.s = "today:0";
            link(b, line.size() - now.size(), now.size(), a, Role::Soft);
        }
    }
    addSpace(10);
    if (td.colour != Colour::None) {
        Block sw;
        sw.type = Block::Swatch;
        sw.h = 6;
        sw.color = liturgical(td.colour, theme_);
        doc_.blocks.push_back(std::move(sw));
        addSpace(10);
    }
    addText(widen(td.title), 23, Role::Ink, 1.25f);
    if (!td.subtitle.empty()) addText(widen(td.subtitle), 13.5f, Role::Faint, 1.45f);
    if (!td.note.empty()) { addSpace(6); addText(widen(td.note), 14.5f, Role::Soft, 1.45f); }
    addSpace(20);
    const Canon& c = lib_.canon;
    ShiftGuard guard(c);
    auto passage = [&](const std::vector<Span>& spans, int limit) {
        int shown = 0;
        for (const Span& s : spans) {
            std::wstring text;
            for (int v = s.a; v <= s.b && shown < limit; ++v, ++shown) {
                std::wstring one = versePlain(primary(), v);
                if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
                if (!text.empty()) text += L' ';
                text += one;
            }
            if (!text.empty()) {
                if (shown >= limit) text += L" \x2026";
                addText(text, 15.0f, Role::Soft, 1.55f);
                addSpace(6);
            }
            if (shown >= limit) break;
        }
    };
    for (const DayPart& p : td.parts) {
        if (!td.devotions.empty()) break;
        addText(widen(p.label), 12.5f, Role::Rubric).style.tracking = 0.6f;
        addSpace(4);
        Block& rb = addText(L"", 16.0f, Role::Ink, 1.45f);
        std::wstring text;
        for (const Span& s : p.spans) {
            std::wstring r = widen(formatSpan(c, s, RefStyle::Full, lang_));
            if (!text.empty()) text += L";  ";
            Action a;
            a.kind = Action::Go;
            a.a = s.a;
            a.b = s.b;
            rb.links.push_back(Block::Link{uint32_t(text.size()), uint32_t(r.size()), a});
            text += r;
        }
        rb.text = text;
        addSpace(6);
        bool whole = prefs_.lectionary == Lectionary::Roman || prefs_.lectionary == Lectionary::Lutheran;
        if (whole) passage(p.spans, 14);
        addSpace(14);
    }
    if (td.lordsDay > 0) {
        for (size_t dd = 0; dd < lib_.docs.n; ++dd) {
            if (std::string_view(lib_.str(lib_.docs[dd].code)) != "Heid. Cat.") continue;
            const ConfDoc& doc = lib_.docs[dd];
            for (int q = td.firstQ; q <= td.lastQ; ++q) {
                std::string want = "Q. " + std::to_string(q);
                for (uint32_t si = doc.secStart; si < doc.secStart + doc.secCount; ++si) {
                    const ConfSection& s = lib_.secs[si];
                    if (want != lib_.str(s.label)) continue;
                    std::wstring label = widen(want);
                    Block& lb = addText(label, 13.0f, Role::Faint);
                    Action a;
                    a.kind = Action::Conf;
                    a.a = int(si);
                    link(lb, 0, label.size(), a);
                    addSpace(3);
                    addText(widen(lib_.str(s.question)), 16.0f, Role::Ink, 1.5f);
                    addSpace(4);
                    std::wstring body = widen(lib_.str(s.text));
                    std::wstring clean;
                    for (size_t i = 0; i < body.size(); ++i) {
                        if (body[i] == L'[') { size_t e = body.find(L']', i); if (e != std::wstring::npos && e - i < 5) { i = e; continue; } }
                        clean += body[i];
                    }
                    addText(clean, 15.5f, Role::Soft, 1.55f);
                    addSpace(16);
                }
            }
        }
    }
    for (const Devotion& dv : td.devotions) {
        addText(dv.evening ? trw("Evening", "Aand") : trw("Morning", "Oggend"), 12.5f, Role::Rubric).style.tracking = 0.6f;
        addSpace(6);
        addText(L"\x201C" + widen(dv.quote) + L"\x201D", 18.0f, Role::Ink, 1.4f);
        addSpace(2);
        Block& rb = addText(widen(dv.ref), 13.5f, Role::Faint);
        if (!dv.spans.empty()) {
            Action a;
            a.kind = Action::Go;
            a.a = dv.spans[0].a;
            a.b = dv.spans[0].b;
            link(rb, 0, rb.text.size(), a, Role::Soft);
        }
        addSpace(10);
        for (const std::string& para : dv.paras) {
            addProse(para, 15.0f, Role::Soft, -1);
            addSpace(9);
        }
        addSpace(18);
    }
    addSpace(40);
}

void App::openOnboarding(bool first) {
    onboard_.open = true;
    onboard_.first = first;
    onboard_.t.target = 1;
    onboard_.openedAt = time_;
    int sel = 0;
    for (int i = 0; i < 6; ++i)
        if (kChoices[i].t == tradition_) sel = i;
    onboard_.sel = onboard_.shown = sel;
    onboard_.barSet = false;
    onboard_.detail.snap(1);
    for (int i = 0; i < 6; ++i) {
        onboard_.lit[i].snap(i == sel ? 1.0f : 0.0f);
        onboard_.sealOp[i].snap(0);
        onboard_.sealAng[i].snap(0);
    }
    if (paletteOpen_) closePalette();
    invalidate();
}

void App::closeOnboarding(bool apply) {
    if (apply) setTradition(kChoices[onboard_.sel].t);
    else if (onboard_.first) return;
    onboard_.open = false;
    onboard_.t.target = 0;
    invalidate();
}

bool App::stepOnboarding(float dt) {
    Onboard& o = onboard_;
    bool moving = o.t.step(dt, 240);
    moving |= o.bar.step(dt, 300);
    if (o.shown != o.sel) {
        o.detail.target = 0;
        if (o.detail.v < 0.04f) {
            o.shown = o.sel;
            o.detail.target = 1;
        }
    }
    moving |= o.detail.step(dt, o.detail.target > 0.5f ? 150.0f : 900.0f);
    for (int i = 0; i < 6; ++i) {
        bool in = i == o.sel && o.open;
        if (in && o.sealOp[i].target < 0.5f) {
            if (o.sealOp[i].v < 0.02f) o.sealAng[i].snap(-12.0f);
            o.sealAng[i].target = 0;
        } else if (!in && o.sealOp[i].target > 0.5f) {
            o.sealAng[i].target = 8.0f;
        }
        o.sealOp[i].target = in ? 1.0f : 0.0f;
        moving |= o.sealOp[i].step(dt, in ? 46.0f : 240.0f);
        moving |= o.sealAng[i].step(dt, 46.0f);
        o.lit[i].target = i == o.sel ? 1.0f : i == o.hover ? 0.5f : 0.0f;
        moving |= o.lit[i].step(dt, 260);
    }
    o.beginLit.target = o.beginHot ? 1.0f : 0.0f;
    moving |= o.beginLit.step(dt, 300);
    if (o.open && (time_ - o.openedAt < 1.6 || !o.warm)) moving = true;
    return moving;
}

namespace {

struct ObLayout {
    float x0, y0, maxW, listX, listW, textX, textW, sealX, sealY, seal, listTop;
    Rect items[6];
    Rect begin, cancel, langs[2];
    float groupY, groupEnd;
};

ObLayout obLayout(Gfx& g, float W, float H, Lang lang, float seal) {
    ObLayout L{};
    L.maxW = std::min(1360.0f, W - 112);
    L.x0 = std::floor((W - L.maxW) * 0.5f);
    L.y0 = std::max(48.0f, std::floor(H * 0.085f));
    L.listX = L.x0;
    L.listW = std::clamp(std::floor(L.maxW * 0.31f), 320.0f, 430.0f);
    L.listTop = L.y0 + 150;
    L.seal = seal;
    L.textX = L.listX + L.listW + 64;
    L.textW = L.maxW - L.listW - 64 - seal - 56;
    L.sealX = L.x0 + L.maxW - seal;
    L.sealY = L.listTop - 12;
    float y = L.listTop;
    for (int i = 0; i < 6; ++i) {
        if (i == 1) { L.groupY = y; y += 30; }
        float indent = (i >= 1 && i <= 3) ? 22.0f : 0.0f;
        L.items[i] = Rect{L.listX + indent, y, L.listW - indent, 64};
        y += 66;
        if (i == 3) { L.groupEnd = y - 8; y += 8; }
    }
    TextStyle s;
    s.size = 17;
    s.nowrap = true;
    float bw = g.layoutWidth(g.layout(lang == Lang::Afrikaans ? L"Begin lees" : L"Begin reading", s, 400));
    float cw = g.layoutWidth(g.layout(lang == Lang::Afrikaans ? L"Kanselleer" : L"Cancel", s, 400));
    float by = L.items[5].b() + 34;
    L.begin = Rect{L.listX, by, bw + 64, 40};
    L.cancel = Rect{L.listX + bw + 92, by, cw + 8, 40};
    TextStyle ls;
    ls.size = 13.5f;
    ls.nowrap = true;
    float ew = g.layoutWidth(g.layout(L"English", ls, 200)), aw = g.layoutWidth(g.layout(L"Afrikaans", ls, 200));
    float rx = L.x0 + L.maxW;
    L.langs[1] = Rect{rx - aw, L.y0 + 6, aw, 24};
    L.langs[0] = Rect{rx - aw - 22 - ew, L.y0 + 6, ew, 24};
    return L;
}

const TextStyle& bodyStyle() {
    static TextStyle s = [] { TextStyle t; t.size = 15.5f; t.leading = 1.55f; return t; }();
    return s;
}

}

static std::string hex(const Color& c) {
    char b[8];
    snprintf(b, sizeof(b), "#%02x%02x%02x", int(std::lround(c.r * 255)), int(std::lround(c.g * 255)), int(std::lround(c.b * 255)));
    return b;
}

static void recolour(std::string& s, const char* from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, strlen(from), to);
}

Bitmap App::emblemSprite(int choice, int layer, bool dark, float size, float& dip) {
    static const wchar_t* kLayer[3] = {L"-mark.svg", L"-ring.svg", L"-field.svg"};
    Onboard::Sprite& s = onboard_.sprites[(choice * 4 + layer) * 2 + (dark ? 1 : 0)];
    float px = std::round(size * g_.scale());
    if (s.bmp && s.px == px) {
        dip = s.dip;
        return s.bmp;
    }
    int file = layer == 3 ? 0 : layer;
    std::string& text = onboard_.svg[choice * 3 + file];
    if (text.empty()) text = readFile(base_ + L"/content/emblems/" + widen(traditionKey(kChoices[choice].t)) + kLayer[file]);
    if (text.empty()) return nullptr;
    Theme th = dark ? darkTheme() : lightTheme();
    std::string svg = text;
    bool muted = layer == 3;
    recolour(svg, "#1a1714", hex(muted ? th.faint : th.ink));
    recolour(svg, "#8b1e16", hex(muted ? mix(th.faint, th.paper, 0.45f) : th.rubric));
    recolour(svg, "#f6f2ea", hex(th.paper));
    s.bmp = g_.svgSprite(svg, size, s.dip);
    s.px = px;
    dip = s.dip;
    return s.bmp;
}

void App::drawEmblem(int choice, int layer, float x, float y, float size, float opacity, float angle, float scale) {
    float mixDark = std::clamp(themeMix_.v, 0.0f, 1.0f);
    for (int dark = 0; dark < 2; ++dark) {
        float op = opacity * (dark ? mixDark : 1 - mixDark);
        if (op <= 0.003f) continue;
        float dip = 0;
        Bitmap b = emblemSprite(choice, layer, dark == 1, size, dip);
        if (!b) continue;
        if (std::fabs(angle) < 0.002f && std::fabs(scale - 1) < 0.0005f) {
            g_.drawSprite(b, x, y, dip, dip, op);
            continue;
        }
        Point c{x + size * 0.5f, y + size * 0.5f};
        g_.pushTransform(Affine::scale(scale, c) * Affine::rotate(angle, c));
        g_.drawSprite(b, x, y, dip, dip, op, false);
        g_.resetTransform();
    }
}

void App::drawOnboarding() {
    float a = std::clamp(onboard_.t.v, 0.0f, 1.0f);
    if (a < 0.005f) return;
    Onboard& o = onboard_;
    const Theme& t = theme_;
    bool af = lang_ == Lang::Afrikaans;
    float W = g_.width(), H = g_.height();
    const TextStyle& bs = bodyStyle();
    if (o.fitW != W || o.fitH != H || o.fitLang != int(af)) {
        o.fitW = W;
        o.fitH = H;
        o.fitLang = int(af);
        float rest = obLayout(g_, W, H, lang_, 0).textW + 56;
        float best = 180;
        for (float s = std::floor(std::min(380.0f, rest * 0.44f)); s >= 180; s -= 10) {
            best = s;
            ObLayout L = obLayout(g_, W, H, lang_, s);
            if (L.textW < 300) continue;
            float tallest = 0;
            for (const Choice& ch : kChoices) {
                float yy = 50;
                for (const Effect& e : effectsOf(ch.t)) yy += 22 + g_.layoutHeight(g_.layout(widen(e.text[af]), bs, L.textW)) + 16;
                tallest = std::max(tallest, yy);
            }
            if (L.listTop + tallest <= H - 40 && L.sealY + s + 104 <= H - 24) break;
        }
        o.fitSeal = best;
        o.warm = false;
    }
    auto ease = [](float v) { v = std::clamp(v, 0.0f, 1.0f); return 1 - (1 - v) * (1 - v) * (1 - v); };
    float since = float(time_ - o.openedAt);
    auto stagger = [&](int k) { return ease((since - 0.06f * float(k)) / 0.55f); };
    ObLayout L = obLayout(g_, W, H, lang_, o.fitSeal);
    g_.fill(Rect{0, 0, W, H}, alpha(t.paper, a));
    g_.pushOpacity(a, Rect{0, 0, W, H});
    float lift = (1 - a) * 10;
    {
        float s0 = stagger(0);
        TextStyle hs;
        hs.size = 40;
        hs.leading = 1.15f;
        auto head = g_.layout(af ? L"Saam met watter kerk lees jy?" : L"Which church do you read with?", hs, L.maxW - 260);
        g_.text(head, L.x0, L.y0 + lift + (1 - s0) * 12, alpha(t.ink, s0));
        float hh = g_.layoutHeight(head);
        TextStyle ss;
        ss.size = 16;
        ss.leading = 1.5f;
        auto sub = g_.layout(af ? L"Skrif rangskik die boeke, die kantlyne, die aantekeninge by betwiste gedeeltes en die kalender vir daardie kerk. Tik kerk in die soekbalk om dit later te verander."
                                : L"Skrif arranges the books, the margins, the notes on disputed passages and the calendar for that church. Type church in the search bar to change it later.",
                             ss, std::min(720.0f, L.maxW - 260));
        float s1 = stagger(1);
        g_.text(sub, L.x0, L.y0 + hh + 14 + lift + (1 - s1) * 12, alpha(t.soft, s1));
    }
    TextStyle ls;
    ls.size = 13.5f;
    ls.nowrap = true;
    for (int i = 0; i < 2; ++i) {
        bool on = (i == 1) == af;
        g_.label(i ? L"Afrikaans" : L"English", ls, L.langs[i].x, L.langs[i].y, 200, on ? t.ink : (o.langHot == i ? t.soft : t.faint));
        if (on) g_.fill(Rect{L.langs[i].x, L.langs[i].y + 21, L.langs[i].w, 1.2f}, t.rubric);
    }
    {
        float s2 = stagger(2);
        g_.fill(Rect{L.x0, L.listTop - 28, L.maxW * s2, 1}, t.rule);
    }
    TextStyle gs;
    gs.size = 13.5f;
    gs.nowrap = true;
    {
        float sg = stagger(4);
        g_.label(af ? L"Gereformeerde kerke" : L"Reformed", gs, L.listX, L.groupY + 4 + (1 - sg) * 8, 300, alpha(t.faint, sg));
        g_.fill(Rect{L.listX + 4, L.groupY + 30, 1, (L.groupEnd - L.groupY - 30) * sg}, t.rule);
    }
    Rect sel = L.items[o.sel];
    if (!o.barSet) { o.bar.snap(sel.y); o.barSet = true; }
    o.bar.target = sel.y;
    float barX = (o.sel >= 1 && o.sel <= 3) ? L.listX + 22 - 16 : L.listX - 16;
    g_.fill(Rect{barX, o.bar.v + 10, 2, 44}, alpha(t.rubric, stagger(3)));
    TextStyle ns;
    ns.size = 23;
    ns.nowrap = true;
    TextStyle ds;
    ds.size = 13.5f;
    ds.nowrap = true;
    for (int i = 0; i < 6; ++i) {
        const Rect& r = L.items[i];
        float s = stagger(3 + i);
        float dx = (1 - s) * 14;
        float lit = std::clamp(o.lit[i].v, 0.0f, 1.0f);
        drawEmblem(i, 3, r.x + dx, r.y + 10, 44, s);
        drawEmblem(i, 0, r.x + dx, r.y + 10, 44, s * lit);
        float tx = r.x + 60 + dx;
        g_.label(widen(kChoices[i].name[af]), ns, tx, r.y + 6, r.w - 60, alpha(mix(t.soft, t.ink, lit), s));
        g_.pushClip(Rect{tx, r.y, r.w - 60, r.h});
        g_.label(widen(kChoices[i].standards[af]), ds, tx, r.y + 38, 2000, alpha(mix(t.faint, t.soft, lit), s));
        g_.popClip();
    }
    float S = L.seal;
    float sx = std::round(L.sealX * g_.scale()) / g_.scale(), sy = std::round(L.sealY * g_.scale()) / g_.scale();
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < 6; ++i) {
            if ((o.sealOp[i].target > 0.5f) != (pass == 1)) continue;
            float op = std::clamp(o.sealOp[i].v, 0.0f, 1.0f);
            if (op < 0.003f) continue;
            float k = pass == 1 ? op * op * (3 - 2 * op) : op * op;
            drawEmblem(i, 1, sx, sy, S, k, o.sealAng[i].v);
            drawEmblem(i, 2, sx, sy, S, k, 0, 0.975f + 0.025f * op);
        }
    if (!o.warm && since > 1.5f) {
        bool dark = themeMix_.v > 0.5f;
        for (int i = 0; i < 6; ++i)
            for (int layer = 1; layer < 3; ++layer) {
                float dip = 0;
                emblemSprite(i, layer, dark, S, dip);
            }
        o.warm = true;
    }
    float da = std::clamp(o.detail.v, 0.0f, 1.0f) * stagger(5);
    float dy = (1 - da) * 8;
    const Choice& shown = kChoices[o.shown];
    g_.pushOpacity(da, Rect{L.textX - 4, L.listTop - 40, L.maxW, H});
    TextStyle ts;
    ts.size = 30;
    ts.nowrap = true;
    g_.label(widen(shown.name[af]), ts, L.textX, L.listTop - 4 + dy, L.textW, t.ink);
    float y = L.listTop + 50 + dy;
    TextStyle es;
    es.size = 12.5f;
    es.nowrap = true;
    es.tracking = 0.6f;
    for (const Effect& e : effectsOf(shown.t)) {
        auto body = g_.layout(widen(e.text[af]), bs, L.textW);
        float bh = g_.layoutHeight(body);
        if (y + 22 + bh > H - 24) break;
        g_.label(widen(e.label[af]), es, L.textX, y, 400, t.rubric);
        g_.text(body, L.textX, y + 22, t.soft);
        y += 22 + bh + 16;
    }
    {
        float cy = L.sealY + S + 16 + dy;
        TextStyle ms;
        ms.size = 16;
        ms.leading = 1.4f;
        ms.center = true;
        auto motto = g_.layout(widen(shown.motto[af]), ms, S + 24);
        g_.text(motto, L.sealX - 12, cy, t.soft);
        cy += g_.layoutHeight(motto) + 5;
        TextStyle rs;
        rs.size = 13;
        rs.leading = 1.45f;
        rs.center = true;
        std::wstring src = widen(shown.source[af]);
        if (shown.year[af][0]) src += L"\n" + widen(shown.year[af]);
        auto ref = g_.layout(src, rs, S + 24);
        g_.text(ref, L.sealX - 12, cy, t.faint);
    }
    g_.popOpacity();
    o.begin = L.begin;
    o.cancel = L.cancel;
    float sb = stagger(10);
    float bl = std::clamp(o.beginLit.v, 0.0f, 1.0f);
    TextStyle bt;
    bt.size = 17;
    bt.nowrap = true;
    std::wstring begin = af ? L"Begin lees" : L"Begin reading";
    float by = L.begin.y;
    g_.label(begin, bt, L.begin.x, by + 8, 400, alpha(mix(t.soft, t.ink, 0.6f + 0.4f * bl), sb));
    float bw = g_.layoutWidth(g_.layout(begin, bt, 400));
    g_.fill(Rect{L.begin.x, by + 35, bw * sb, 1.2f + 0.8f * bl}, t.rubric);
    g_.label(L"Enter", ls, L.begin.x + bw + 14, by + 11, 100, alpha(t.faint, sb));
    if (!o.first) g_.label(af ? L"Kanselleer" : L"Cancel", bt, L.cancel.x, by + 8, 200, alpha(o.cancelHot ? t.soft : t.faint, sb));
    g_.popOpacity();
}

bool App::onboardingKey(int vk) {
    if (!onboard_.open) return false;
    switch (vk) {
        case key::Up: onboard_.sel = (onboard_.sel + 5) % 6; break;
        case key::Down: case key::Tab: onboard_.sel = (onboard_.sel + 1) % 6; break;
        case key::Return: closeOnboarding(true); return true;
        case key::Escape: closeOnboarding(false); return true;
        default: return true;
    }
    invalidate();
    return true;
}

void App::onboardingMouse(float x, float y, bool click, bool dbl) {
    ObLayout L = obLayout(g_, g_.width(), g_.height(), lang_, onboard_.fitSeal > 0 ? onboard_.fitSeal : 300.0f);
    int hover = -1;
    for (int i = 0; i < 6; ++i)
        if (Rect{L.items[i].x - 20, L.items[i].y, L.items[i].w + 20, L.items[i].h}.has(x, y)) hover = i;
    bool beginHot = Rect{L.begin.x - 10, L.begin.y, L.begin.w, L.begin.h}.has(x, y);
    bool cancelHot = !onboard_.first && L.cancel.has(x, y);
    int langHot = L.langs[0].has(x, y) ? 0 : L.langs[1].has(x, y) ? 1 : -1;
    if (hover != onboard_.hover || beginHot != onboard_.beginHot || langHot != onboard_.langHot || cancelHot != onboard_.cancelHot) invalidate();
    onboard_.hover = hover;
    onboard_.beginHot = beginHot;
    onboard_.cancelHot = cancelHot;
    onboard_.langHot = langHot;
    if (!click) return;
    if (langHot >= 0) {
        Lang want = langHot == 1 ? Lang::Afrikaans : Lang::English;
        if (want != lang_) command("language");
        return;
    }
    if (beginHot) { closeOnboarding(true); return; }
    if (cancelHot) { closeOnboarding(false); return; }
    if (hover >= 0) {
        onboard_.sel = hover;
        if (dbl) closeOnboarding(true);
        invalidate();
    }
}

}
