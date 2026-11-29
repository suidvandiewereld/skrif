#include "../core/atlas.h"
#include "../core/calendar.h"
#include "../core/intros.h"
#include "../core/library.h"
#include "../core/parallels.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>

using namespace skrif;

static FILE* out;

static std::string visible(std::string_view s) {
    std::string r;
    for (char c : s) {
        switch (c) {
            case mark::AddOn: r += "{+"; break;
            case mark::AddOff: r += "+}"; break;
            case mark::RedOn: r += "{r"; break;
            case mark::RedOff: r += "r}"; break;
            case mark::NameOn: r += "{n"; break;
            case mark::NameOff: r += "n}"; break;
            case mark::Para: r += "{P}"; break;
            case mark::HeadOn: r += "{h"; break;
            case mark::HeadOff: r += "h}"; break;
            case mark::Joined: r += "{joined}"; break;
            case mark::BoldOn: r += "{b"; break;
            case mark::BoldOff: r += "b}"; break;
            default: r += c;
        }
    }
    return r;
}

static void showVerse(const Library& lib, const char* ref) {
    Span sp;
    if (!parseRef(lib.canon, ref, sp)) { fprintf(out, "!! cannot parse %s\n", ref); return; }
    for (int v = sp.a; v <= sp.b; ++v) {
        fprintf(out, "\n== %s (vid %d)\n", formatRef(lib.canon, lib.canon.ref(v), RefStyle::Full).c_str(), v);
        for (int t = 0; t < lib.translationCount(); ++t)
            fprintf(out, "  %-4s %s\n", lib.translation(t).code, visible(lib.text(t, v)).c_str());
        std::string_view kj = lib.text(lib.taggedTranslation(), v);
        fprintf(out, "  tags:");
        for (const TagSpan& s : lib.tags(v)) {
            fprintf(out, " [%s", visible(kj.substr(s.start, s.len)).c_str());
            for (uint16_t n : lib.tagNums(s)) fprintf(out, " %u", n);
            fprintf(out, "]");
        }
        fprintf(out, "\n");
        if (!lib.note(v).empty()) fprintf(out, "  note: %s\n", visible(lib.note(v)).c_str());
        int lang = lib.slotIsOT(v) ? 0 : 1;
        for (const OrigWord& w : lib.words(v)) {
            const char* gloss = lib.str(w.gloss);
            std::string morph = lib.str(w.morph);
            std::string first = morph.substr(0, morph.find('/'));
            const MorphEntry* m = lib.morph(lang, first);
            fprintf(out, "  w %-22s %-18s %-22s %-8s %-12s fl=%u | %s | %s\n", lib.str(w.text), lib.str(w.translit), gloss,
                    w.lex != kNone ? lib.lexicon()[w.lex].key : "-", morph.c_str(), w.flags,
                    w.lex != kNone ? lib.str(lib.lexicon()[w.lex].gloss) : "", m ? lib.str(m->desc) : "(no morph)");
        }
        fprintf(out, "  xrefs:");
        int n = 0;
        for (const XRef& x : lib.xrefs(v)) {
            if (n++ >= 8) break;
            fprintf(out, " %s(%d);", formatSpan(lib.canon, Span{x.a, x.b}, RefStyle::Abbrev).c_str(), x.votes);
        }
        fprintf(out, "  total %zu\n  cited by:", lib.xrefs(v).size());
        for (uint32_t si : lib.citing(v)) {
            const ConfSection& s = lib.secs[si];
            fprintf(out, " %s %s;", lib.str(lib.docs[s.doc].code), lib.str(s.label));
        }
        fprintf(out, "\n");
    }
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 1;
    Library lib;
    std::string err;
    if (!lib.open(argv[1], err)) { printf("%s\n", err.c_str()); return 1; }
    out = _wfopen(argv[2], L"wb");
    const Canon& c = lib.canon;

    for (const char* r : {"Gen 1:1", "Rom 9:22", "John 3:16", "Ps 119:1", "Dan 2:4", "1 Jn 5:7", "Matt 5:3", "Ruth 3:14"}) showVerse(lib, r);

    fprintf(out, "\n== deuterocanon and Douay-Rheims\n");
    fprintf(out, "  books %d, chapters %d, verses %d, protocanon verses %u\n", kBooks, c.chapterCount(), c.verseCount(), c.verseStart[c.chapterStart[kProtoBooks]]);
    for (int b = kProtoBooks; b < kBooks; ++b) {
        int verses = int(c.verseStart[c.chapterStart[b + 1]] - c.verseStart[c.chapterStart[b]]);
        fprintf(out, "  %-22s %2d chapters %4d verses\n", kBookInfo[b].name, c.chaptersIn[b], verses);
    }
    int dra = lib.findTranslation("DRA");
    for (const char* r : {"Tob 1:1", "Sir 1:1", "Wis 3:1", "Additions to Esther 10:4", "Add Esth 14:3", "Song of the Three 1:1", "Bar 6:1", "1 Macc 1:1", "2 Macc 12:43", "Sus 1:1", "Bel 1:2", "Pr Man 1:1", "Gen 3:15", "Luke 1:28", "Ps 51:1", "Isa 46:12", "Isa 46:13", "Matt 3:2"}) {
        Span sp;
        if (!parseRef(c, r, sp)) { fprintf(out, "  !! cannot parse %s\n", r); continue; }
        fprintf(out, "  %s = %s\n     KJV %s\n     DRA %s\n", r, formatRef(c, c.ref(sp.a), RefStyle::Full).c_str(), visible(lib.text(lib.taggedTranslation(), sp.a)).substr(0, 140).c_str(), dra >= 0 ? visible(lib.text(dra, sp.a)).substr(0, 140).c_str() : "-");
        std::string notes(lib.note(sp.a));
        if (!notes.empty()) fprintf(out, "     note %s\n", notes.substr(0, 120).c_str());
    }
    {
        int ci = c.chapterIndex(18, 51);
        fprintf(out, "  DRA Ps 51 title: %s\n", dra >= 0 ? visible(lib.text(dra, c.titleSlot(ci))).c_str() : "-");
    }

    fprintf(out, "\n== calendar\n");
    {
        Calendar cal;
        cal.load(lib);
        const Date dates[] = {{2026, 1, 18}, {2026, 3, 8}, {2026, 3, 19}, {2026, 3, 29}, {2026, 4, 5}, {2026, 4, 6}, {2026, 5, 14}, {2026, 5, 24}, {2026, 5, 31}, {2026, 6, 4},
                              {2026, 6, 14}, {2026, 6, 29}, {2026, 8, 6}, {2026, 11, 2}, {2026, 11, 22}, {2026, 11, 23}, {2026, 11, 29}, {2026, 12, 8}, {2026, 12, 17}, {2026, 12, 25},
                              {2026, 12, 27}, {2027, 1, 1}, {2027, 1, 3}, {2027, 1, 6}, {2027, 1, 10}, {2027, 1, 11}, {2027, 2, 10}, {2027, 3, 19}, {2027, 3, 25}, {2028, 2, 29}};
        for (const Date& d : dates) {
            fprintf(out, "  %04d-%02d-%02d\n", d.y, d.m, d.d);
            for (Tradition t : {Tradition::Catholic, Tradition::Lutheran, Tradition::Continental, Tradition::Presbyterian, Tradition::Baptist}) {
                Today td = cal.day(t, d, Lang::English);
                fprintf(out, "    %-13s %s | %s | %s", traditionKey(t), td.title.c_str(), td.subtitle.c_str(), td.note.c_str());
                for (const DayPart& p : td.parts) {
                    fprintf(out, " [%s:", p.label.c_str());
                    for (const Span& s : p.spans) fprintf(out, " %s", formatSpan(c, s, RefStyle::Abbrev).c_str());
                    fprintf(out, "]");
                }
                if (!td.devotions.empty()) fprintf(out, " {%s: %s}", td.devotions[0].ref.c_str(), td.devotions[0].quote.substr(0, 50).c_str());
                fprintf(out, "\n");
            }
        }
        Today af = cal.day(Tradition::Catholic, Date{2026, 11, 23}, Lang::Afrikaans);
        fprintf(out, "  af: %s | %s\n", af.title.c_str(), af.subtitle.c_str());
        Today afl = cal.day(Tradition::Lutheran, Date{2026, 3, 8}, Lang::Afrikaans);
        fprintf(out, "  af: %s | %s\n", afl.title.c_str(), afl.subtitle.c_str());
    }

    fprintf(out, "\n== Psalm 3 and 51 layout\n");
    for (int ps : {3, 51, 23}) {
        int ci = c.chapterIndex(18, ps);
        for (int t = 0; t < 2; ++t) {
            fprintf(out, "  %s Ps %d shift %d title: %s\n", lib.translation(t).code, ps, lib.shift(t)[ci], visible(lib.text(t, c.titleSlot(ci))).c_str());
            for (int v = 1; v <= c.versesIn[ci]; ++v)
                if (v <= 2 || v >= c.versesIn[ci] - 2) fprintf(out, "     %d: %s\n", v, visible(lib.text(t, c.vid(18, ps, v))).substr(0, 150).c_str());
        }
        fprintf(out, "  hebrew title words:");
        for (const OrigWord& w : lib.words(c.titleSlot(ci))) fprintf(out, " %s", lib.str(w.text));
        fprintf(out, "\n");
    }

    for (int t = 0; t < lib.translationCount(); ++t) {
        fprintf(out, "\n== empty verses in %s:", lib.translation(t).code);
        int n = 0;
        for (int v = 0; v < c.verseCount(); ++v)
            if (lib.text(t, v).empty() && n++ < 60) fprintf(out, " %s;", formatRef(c, c.ref(v), RefStyle::Abbrev).c_str());
        fprintf(out, " (%d)\n", n);
    }

    fprintf(out, "\n== hebrew words without lexicon entry:");
    std::set<std::string> miss;
    for (int s = 0; s < c.slotCount(); ++s)
        if (lib.slotIsOT(s))
            for (const OrigWord& w : lib.words(s))
                if (w.lex == kNone) miss.insert(lib.str(w.tags));
    int n = 0;
    for (const auto& m : miss) if (n++ < 40) fprintf(out, " %s;", m.c_str());
    fprintf(out, " (%zu distinct)\n", miss.size());

    fprintf(out, "\n== lexicon\n");
    for (const char* k : {"G1589", "H7225G", "H0977", "G4309"}) {
        int i = lib.findLex(k);
        if (i < 0) { fprintf(out, "  %s missing\n", k); continue; }
        const LexEntry& e = lib.lexicon()[i];
        fprintf(out, "  %s %s (%s) %s | %s | occ %u\n%s\n", e.key, lib.str(e.lemma), lib.str(e.translit), lib.str(e.gloss), lib.str(e.morph), e.occCount, visible(lib.str(e.def)).c_str());
    }
    auto rng = lib.lexRange('H', 430);
    fprintf(out, "  H430 range:");
    for (int i = rng.first; i < rng.second; ++i) fprintf(out, " %s(%u)", lib.lexicon()[i].key, lib.lexicon()[i].occCount);
    fprintf(out, "\n");

    fprintf(out, "\n== index\n");
    for (auto [t, word] : {std::pair<int, const char*>{1, "predestinat"}, {0, "uitverk"}, {0, "voorbeskik"}, {1, "elect"}}) {
        auto pr = lib.index(t)->prefix(word);
        fprintf(out, "  %s %s*:", lib.translation(t).code, word);
        for (int i = pr.first; i < pr.second; ++i) fprintf(out, " %.*s(%zu)", int(lib.index(t)->token(i).size()), lib.index(t)->token(i).data(), lib.index(t)->postings(i).size());
        fprintf(out, "\n");
    }
    fprintf(out, "  greek εκλογ*:");
    auto pr = lib.greekIndex()->prefix("εκλογ");
    for (int i = pr.first; i < pr.second; ++i) fprintf(out, " %.*s(%zu)", int(lib.greekIndex()->token(i).size()), lib.greekIndex()->token(i).data(), lib.greekIndex()->postings(i).size());
    fprintf(out, "\n  hebrew בחר:");
    pr = lib.hebrewIndex()->prefix("בחר");
    for (int i = pr.first; i < pr.second && i < pr.first + 12; ++i) fprintf(out, " %.*s(%zu)", int(lib.hebrewIndex()->token(i).size()), lib.hebrewIndex()->token(i).data(), lib.hebrewIndex()->postings(i).size());
    fprintf(out, "\n");

    fprintf(out, "\n== reference parsing\n");
    for (const char* r : {"rom 9:22", "1 kor 4:7", "Ps 51:3", "jude 4", "Romeine 9:22-23", "efes 1:4 to 6", "gen", "1 joh 3:16", "Openb 22", "II Tim. 1:9", "Song of Solomon 2:1", "hand 13:48", "Rom 9-11", "Matt. 25:34, 35", "jes 46:10", "Phil 2:12,13", "phlm 6", "9:22", "xyz 3"}) {
        Span sp;
        bool ok = parseRef(c, r, sp, 44, 9);
        fprintf(out, "  %-22s -> %s | %s\n", r, ok ? formatSpan(c, sp, RefStyle::Full).c_str() : "(none)", ok ? formatSpan(c, sp, RefStyle::Abbrev, Lang::Afrikaans).c_str() : "");
    }
    fprintf(out, "  scan:");
    scanRefs(c, "As Paul says (Rom. 9:18; 11:5 to 7), and Acts 15:18, Eph. 1:11. See also 1 Cor. 4:7 and John 6:37, 44.", [&](size_t, size_t, Span sp) { fprintf(out, " [%s]", formatSpan(c, sp, RefStyle::Abbrev).c_str()); });
    fprintf(out, "\n");

    fprintf(out, "\n== confessions\n");
    for (const ConfDoc& d : lib.docs) {
        const ConfSection& s = lib.secs[d.secStart + (d.secCount > 5 ? 5 : 0)];
        fprintf(out, "  %s | %s | %s | kind %u | %u secs | sample %s [%s] {%s} q=%s\n     %s\n", lib.str(d.code), lib.str(d.title), lib.str(d.year), d.kind, d.secCount, lib.str(s.label), lib.str(s.title), lib.str(s.group), lib.str(s.question), std::string(lib.str(s.text)).substr(0, 220).c_str());
    }
    if (argc > 3) {
        Intros intros;
        std::vector<std::string> problems;
        intros.load(argv[3], lib.canon, &problems);
        fprintf(out, "\n== introductions: %d of %d\n", intros.count(), kBooks);
        for (const std::string& p : problems) fprintf(out, "  !! %s\n", p.c_str());
        int words = 0, links = 0, least = 1 << 30, most = 0;
        std::string leastName, mostName;
        for (int b = 0; b < kBooks; ++b) {
            const BookIntro& bi = intros.book(b);
            std::vector<std::string> texts{bi.author, bi.date, bi.theme, bi.purpose};
            for (const std::string& s : bi.synopsis) texts.push_back(s);
            for (const BookIntro::Part& p : bi.outline) texts.push_back(p.title);
            int count = 0;
            for (const std::string& t : texts) {
                bool in = false;
                for (char ch : t) {
                    bool sp = ch == ' ';
                    if (!sp && !in) ++count;
                    in = !sp;
                }
                links += int(findRefs(c, t, b).size());
                const char* bad[] = {"\xE2\x80\x93", "\xE2\x80\x94", " - ", "--", ", not ", " not only ", " rather than ", "instead of", "actually", " key ", "central", "\xE2\x80\x99", "\xE2\x80\x9C"};
                for (const char* needle : bad) {
                    size_t at = t.find(needle);
                    if (at != std::string::npos) fprintf(out, "  style %s: [%s] ...%s\n", kBookInfo[b].name, needle, t.substr(at > 40 ? at - 40 : 0, 90).c_str());
                }
                size_t n1 = 0;
                while ((n1 = t.find(" not ", n1)) != std::string::npos) {
                    size_t stop = t.find_first_of(".;", n1);
                    size_t but = t.find(" but ", n1);
                    if (but != std::string::npos && (stop == std::string::npos || but < stop)) fprintf(out, "  style %s: [not..but] ...%s\n", kBookInfo[b].name, t.substr(n1 > 30 ? n1 - 30 : 0, 110).c_str());
                    n1 += 5;
                }
            }
            words += count;
            if (bi.present && count < least) { least = count; leastName = kBookInfo[b].name; }
            if (count > most) { most = count; mostName = kBookInfo[b].name; }
        }
        fprintf(out, "  words %d, linked references %d, shortest %s %d, longest %s %d\n", words, links, leastName.c_str(), least, mostName.c_str(), most);
        for (int b : {0, 18, 42, 57}) {
            const BookIntro& bi = intros.book(b);
            fprintf(out, "  -- %s outline:", kBookInfo[b].name);
            for (const BookIntro::Part& p : bi.outline) fprintf(out, " [%s]", formatSpanShort(c, p.span, b, -1).c_str());
            fprintf(out, "\n     refs:");
            std::vector<std::string> texts{bi.author, bi.date, bi.purpose};
            for (const std::string& s : bi.synopsis) texts.push_back(s);
            for (const std::string& t : texts)
                for (const TextRef& r : findRefs(c, t, b)) fprintf(out, " {%s => %s}", t.substr(r.start, r.length).c_str(), formatSpan(c, r.span, RefStyle::Abbrev).c_str());
            fprintf(out, "\n");
        }
    }
    if (argc > 4) {
        Parallels par;
        std::vector<std::string> problems;
        par.load(argv[4], c, &problems);
        fprintf(out, "\n== parallels: %d sections in %zu groups, %zu headings\n", par.count(), par.groups().size(), par.headings().size());
        for (const std::string& p : problems) fprintf(out, "  !! %s\n", p.c_str());
        for (int b = 39; b <= 42; ++b) {
            fprintf(out, "  uncovered in %s:", kBookInfo[b].name);
            int first = int(c.verseStart[c.chapterStart[b]]), last = int(c.verseStart[c.chapterStart[b + 1]]);
            int n = 0;
            for (int v = first; v < last; ++v)
                if (par.containing(v).empty()) { ++n; fprintf(out, " %s", formatRef(c, c.ref(v), RefStyle::Abbrev).c_str()); }
            fprintf(out, " (%d)\n", n);
        }
        int kjv = lib.taggedTranslation();
        LARGE_INTEGER f, t0, t1;
        QueryPerformanceFrequency(&f);
        double worst = 0;
        std::string worstName;
        struct Low { double score; std::string text; };
        std::vector<Low> lows;
        for (int i = 0; i < par.count(); ++i) {
            const ParallelSection& s = par.section(i);
            if (s.filled() < 2) continue;
            std::vector<SynColumn> cols;
            for (const auto& spans : s.cols) {
                if (spans.empty()) continue;
                cols.push_back(buildColumn(lib, kjv, sectionSlots(c, spans), false, nullptr));
            }
            QueryPerformanceCounter(&t0);
            Synopsis syn = alignColumns(cols);
            QueryPerformanceCounter(&t1);
            double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
            if (ms > worst) { worst = ms; worstName = s.title; }
            for (size_t a = 0; a < cols.size(); ++a) {
                double tot = 0, hit = 0;
                for (size_t t = 0; t < cols[a].keys.size(); ++t) {
                    tot += cols[a].weights[t];
                    if (syn.matched[a][t]) hit += cols[a].weights[t];
                }
                double score = tot > 0 ? hit / tot : 0;
                if (score < 0.18) {
                    char buf[512];
                    snprintf(buf, sizeof(buf), "%.2f  %s  column %zu of %zu", score, s.title.c_str(), a + 1, cols.size());
                    lows.push_back({score, buf});
                }
            }
            if (i % 40 == 0 || s.title == "The feeding of the five thousand" || s.title == "The ten commandments") {
                fprintf(out, "  -- %s: %zu rows in %.2f ms\n", s.title.c_str(), syn.rows.size(), ms);
                for (const Synopsis::Row& r : syn.rows) {
                    fprintf(out, "     ");
                    for (size_t k = 0; k < r.a.size(); ++k) fprintf(out, r.a[k] < 0 ? "  [  -  ]" : "  [%2d %2d]", r.a[k], r.b[k]);
                    fprintf(out, "\n");
                }
            }
        }
        std::sort(lows.begin(), lows.end(), [](const Low& a, const Low& b) { return a.score < b.score; });
        fprintf(out, "  slowest alignment: %s %.1f ms\n  low agreement:\n", worstName.c_str(), worst);
        for (const Low& l : lows) fprintf(out, "    %s\n", l.text.c_str());
    }
    if (argc > 6) {
        Atlas atlas;
        std::string mapErr;
        if (!atlas.open(argv[5], mapErr)) fprintf(out, "\n== map: %s\n", mapErr.c_str());
        else {
            fprintf(out, "\n== map: %d places, %u levels\n", atlas.placeCount(), atlas.info().levels);
            FILE* jf = _wfopen(argv[6], L"rb");
            std::string text;
            char buf[4096];
            size_t n2;
            while (jf && (n2 = fread(buf, 1, sizeof(buf), jf)) > 0) text.append(buf, n2);
            if (jf) fclose(jf);
            int stops = 0, missing = 0;
            size_t p = 0;
            while (p < text.size()) {
                size_t e = text.find('\n', p);
                if (e == std::string::npos) e = text.size();
                std::string line = text.substr(p, e - p);
                p = e + 1;
                if (line.rfind("* ", 0) != 0) continue;
                std::string key = line.substr(2, line.find('|') - 2);
                size_t eq = key.find(" = ");
                if (eq != std::string::npos) key = key.substr(0, eq);
                while (!key.empty() && key.back() == ' ') key.pop_back();
                ++stops;
                int id = atlas.find(key);
                if (id < 0) { ++missing; fprintf(out, "  !! journey stop not found: %s\n", key.c_str()); }
                else if (atlas.place(id).flags & pflag::NoPosition) fprintf(out, "  !! journey stop has no position: %s\n", key.c_str());
            }
            fprintf(out, "  journey stops %d, unresolved %d\n", stops, missing);
            for (const char* name : {"Jerusalem", "Bethel 1", "Ur 1", "Sea of Galilee", "Jordan", "Galilee 1"}) {
                int id = atlas.find(name);
                if (id < 0) continue;
                const PlaceRec& pr = atlas.place(id);
                fprintf(out, "  %s: shown as %s, type %u, flags %u, confidence %.2f, %u verses (%u in the KJV), %u alternatives, modern %s\n", name, atlas.str(pr.name), pr.type, pr.flags, pr.confidence, pr.verseCount, pr.kjvCount, pr.altCount, atlas.str(pr.modern));
            }
        }
    }
    fclose(out);
    return 0;
}
