#include "parallels.h"
#include "library.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <numeric>

namespace skrif {

static std::string slurpFile(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return {};
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    if (s.size() >= 3 && uint8_t(s[0]) == 0xEF && uint8_t(s[1]) == 0xBB && uint8_t(s[2]) == 0xBF) s.erase(0, 3);
    return s;
}

static std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

int ParallelSection::filled() const {
    int n = 0;
    for (const auto& c : cols) n += c.empty() ? 0 : 1;
    return n;
}

int ParallelSection::verseTotal() const {
    int n = 0;
    for (const auto& c : cols)
        for (const Span& s : c) n += s.b - s.a + 1;
    return n;
}

bool Parallels::load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems) {
    sections_.clear();
    groups_.clear();
    headings_.clear();
    std::string text = slurpFile(path);
    if (text.empty()) {
        if (problems) problems->push_back("parallels: file missing or empty");
        return false;
    }
    ShiftGuard guard(canon);
    auto problem = [&](int line, const std::string& what) {
        if (problems) problems->push_back("parallels line " + std::to_string(line) + ": " + what);
    };
    size_t p = 0;
    int lineNo = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string_view line = trim(std::string_view(text).substr(p, e - p));
        p = e + 1;
        ++lineNo;
        if (line.empty()) continue;
        if (line.rfind("## ", 0) == 0) {
            if (groups_.empty()) { problem(lineNo, "heading before any group"); continue; }
            ParallelHeading h;
            h.title = std::string(trim(line.substr(3)));
            h.group = int(groups_.size()) - 1;
            h.first = int(sections_.size());
            headings_.push_back(std::move(h));
        } else if (line.rfind("# ", 0) == 0) {
            ParallelGroup g;
            g.title = std::string(trim(line.substr(2)));
            g.first = int(sections_.size());
            groups_.push_back(std::move(g));
        } else if (line.rfind("columns:", 0) == 0) {
            if (groups_.empty()) { problem(lineNo, "columns before any group"); continue; }
            groups_.back().columns = int(std::count(line.begin(), line.end(), '|')) + 1;
        } else if (line.rfind("> ", 0) == 0) {
            if (sections_.empty()) { problem(lineNo, "note before any section"); continue; }
            sections_.back().notes.emplace_back(trim(line.substr(2)));
        } else if (line.rfind("* ", 0) == 0) {
            if (groups_.empty() || headings_.empty()) { problem(lineNo, "section before a group and heading"); continue; }
            std::vector<std::string_view> parts;
            std::string_view rest = line.substr(2);
            size_t q = 0;
            while (q <= rest.size()) {
                size_t bar = rest.find('|', q);
                if (bar == std::string_view::npos) bar = rest.size();
                parts.push_back(trim(rest.substr(q, bar - q)));
                q = bar + 1;
            }
            ParallelSection s;
            s.title = std::string(parts[0]);
            s.group = int(groups_.size()) - 1;
            s.heading = int(headings_.size()) - 1;
            for (size_t k = 1; k < parts.size(); ++k) {
                std::vector<Span> spans;
                std::string_view entry = parts[k];
                int ctxBook = -1, ctxChapter = 0;
                size_t r = 0;
                while (r < entry.size()) {
                    size_t semi = entry.find(';', r);
                    if (semi == std::string_view::npos) semi = entry.size();
                    std::string_view piece = trim(entry.substr(r, semi - r));
                    r = semi + 1;
                    if (piece.empty()) continue;
                    Span sp;
                    if (!parseRef(canon, piece, sp, ctxBook, ctxChapter)) {
                        problem(lineNo, "cannot read \"" + std::string(piece) + "\" in " + s.title);
                        continue;
                    }
                    spans.push_back(sp);
                    Ref last = canon.ref(sp.b);
                    ctxBook = last.book;
                    ctxChapter = last.chapter;
                }
                s.cols.push_back(std::move(spans));
            }
            int declared = groups_.back().columns;
            if (declared > 0 && int(s.cols.size()) < declared) s.cols.resize(declared);
            while (!s.cols.empty() && s.cols.back().empty() && int(s.cols.size()) > declared) s.cols.pop_back();
            if (s.filled() == 0) problem(lineNo, "no passages in " + s.title);
            sections_.push_back(std::move(s));
        } else {
            problem(lineNo, "unreadable line");
        }
    }
    for (size_t g = 0; g < groups_.size(); ++g) {
        int end = g + 1 < groups_.size() ? groups_[g + 1].first : int(sections_.size());
        groups_[g].count = end - groups_[g].first;
    }
    int V = canon.verseCount();
    start_.assign(V + 1, 0);
    for (const ParallelSection& s : sections_)
        for (const auto& col : s.cols)
            for (const Span& sp : col)
                for (int v = sp.a; v <= sp.b && v < V; ++v) ++start_[v + 1];
    for (int v = 0; v < V; ++v) start_[v + 1] += start_[v];
    flat_.assign(start_[V], 0);
    std::vector<uint32_t> fill(start_.begin(), start_.end() - 1);
    for (size_t i = 0; i < sections_.size(); ++i)
        for (const auto& col : sections_[i].cols)
            for (const Span& sp : col)
                for (int v = sp.a; v <= sp.b && v < V; ++v) {
                    bool dup = false;
                    for (uint32_t k = start_[v]; k < fill[v]; ++k) dup = dup || flat_[k] == uint16_t(i);
                    if (!dup) flat_[fill[v]++] = uint16_t(i);
                }
    std::vector<uint16_t> packed;
    std::vector<uint32_t> ns(V + 1, 0);
    for (int v = 0; v < V; ++v) {
        for (uint32_t k = start_[v]; k < fill[v]; ++k) packed.push_back(flat_[k]);
        ns[v + 1] = uint32_t(packed.size());
    }
    flat_ = std::move(packed);
    start_ = std::move(ns);
    return true;
}

bool Parallels::sameColumns(int a, int b) const {
    const ParallelSection& x = sections_[a];
    const ParallelSection& y = sections_[b];
    std::vector<std::pair<int, int>> sx, sy;
    for (const auto& c : x.cols) for (const Span& s : c) sx.push_back({s.a, s.b});
    for (const auto& c : y.cols) for (const Span& s : c) sy.push_back({s.a, s.b});
    std::sort(sx.begin(), sx.end());
    std::sort(sy.begin(), sy.end());
    return sx == sy;
}

std::vector<int> Parallels::containing(int vid) const {
    std::vector<int> out;
    if (vid < 0 || vid + 1 >= int(start_.size())) return out;
    for (uint32_t k = start_[vid]; k < start_[vid + 1]; ++k) {
        int s = flat_[k];
        bool dup = false;
        for (int o : out) dup = dup || sameColumns(o, s);
        if (!dup) out.push_back(s);
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return sections_[a].filled() > sections_[b].filled(); });
    return out;
}

int Parallels::bestFor(int vid) const {
    std::vector<int> all = containing(vid);
    return all.empty() ? -1 : all.front();
}

float tokenWeight(double frequency, double total) {
    double f = std::max(1.0, frequency);
    double w = std::log(total / f) / std::log(total / 50.0);
    return float(std::clamp(w, 0.12, 1.0));
}

std::vector<int> sectionSlots(const Canon& canon, const std::vector<Span>& spans) {
    std::vector<int> slots;
    for (const Span& s : spans)
        for (int v = s.a; v <= s.b && v < canon.verseCount(); ++v) slots.push_back(v);
    return slots;
}

static uint32_t hashKey(std::string_view s) {
    uint32_t h = 2166136261u;
    for (unsigned char ch : s) { h ^= ch; h *= 16777619u; }
    return h & 0x7FFFFFFFu;
}

SynColumn buildColumn(const Library& lib, int translation, const std::vector<int>& slots, bool greekTR, SynSource* source) {
    SynColumn col;
    col.verses = int(slots.size());
    if (source) { *source = SynSource(); source->slots = slots; }
    if (translation >= 0) {
        const Index* idx = lib.index(translation);
        double total = 0;
        static thread_local std::map<int, double> totals;
        auto it = totals.find(translation);
        if (it == totals.end()) {
            double t = 0;
            for (int i = 0; i < idx->count(); ++i) t += double(idx->postings(i).size());
            it = totals.emplace(translation, t).first;
        }
        total = it->second;
        for (int vi = 0; vi < int(slots.size()); ++vi) {
            std::string_view stored = lib.text(translation, slots[vi]);
            tokenize(stored, [&](std::string_view tok, uint32_t bs, uint32_t be) {
                uint32_t key = hashKey(tok);
                int found = idx->find(tok);
                double freq = found >= 0 ? double(idx->postings(found).size()) : 1.0;
                col.keys.push_back(key);
                col.forms.push_back(key);
                col.weights.push_back(tokenWeight(freq, total));
                col.verse.push_back(vi);
                if (source) { source->start.push_back(bs); source->len.push_back(be - bs); source->orig.push_back(-1); }
            });
        }
        return col;
    }
    for (int vi = 0; vi < int(slots.size()); ++vi) {
        bool ot = lib.slotIsOT(slots[vi]);
        Arr<OrigWord> ws = lib.words(slots[vi]);
        double total = ot ? 305000.0 : 138000.0;
        for (size_t i = 0; i < ws.n; ++i) {
            const OrigWord& w = ws[i];
            if (!ot && !(w.flags & (greekTR ? wflag::TR : wflag::NA))) continue;
            std::string folded;
            std::string_view surf = lib.str(w.text);
            size_t q = 0;
            while (q < surf.size()) {
                uint32_t cp = decodeUtf8(surf, q);
                foldCodepoint(cp, folded);
            }
            if (folded.empty()) continue;
            uint32_t form = hashKey(folded);
            uint32_t key = w.lex != kNone ? (0x40000000u | w.lex) : (w.strong ? (0x20000000u | w.strong) : form);
            double freq = w.lex != kNone ? double(lib.lexicon()[w.lex].occCount) : 50.0;
            col.keys.push_back(key);
            col.forms.push_back(form);
            col.weights.push_back(tokenWeight(freq, total));
            col.verse.push_back(vi);
            if (source) { source->start.push_back(0); source->len.push_back(0); source->orig.push_back(int(i)); }
        }
    }
    return col;
}

static void matchPair(const SynColumn& A, const SynColumn& B, std::vector<int>& pa, std::vector<int>& pb) {
    size_t n = A.keys.size(), m = B.keys.size();
    pa.assign(n, -1);
    pb.assign(m, -1);
    if (!n || !m) return;
    std::vector<int32_t> prev(m + 1, 0), cur(m + 1, 0);
    std::vector<uint8_t> dir(n * m, 0);
    for (size_t i = 1; i <= n; ++i) {
        cur[0] = 0;
        uint32_t ka = A.keys[i - 1];
        for (size_t j = 1; j <= m; ++j) {
            int32_t best = prev[j];
            uint8_t d = 1;
            if (cur[j - 1] > best) { best = cur[j - 1]; d = 2; }
            if (ka == B.keys[j - 1]) {
                int32_t w = prev[j - 1] + int32_t(1000.0f * std::min(A.weights[i - 1], B.weights[j - 1])) + (A.forms[i - 1] == B.forms[j - 1] ? 60 : 0);
                if (w > best) { best = w; d = 0; }
            }
            cur[j] = best;
            dir[(i - 1) * m + (j - 1)] = d;
        }
        std::swap(prev, cur);
    }
    std::vector<std::pair<int, int>> hits;
    size_t i = n, j = m;
    while (i > 0 && j > 0) {
        uint8_t d = dir[(i - 1) * m + (j - 1)];
        if (d == 0) { hits.push_back({int(i - 1), int(j - 1)}); --i; --j; }
        else if (d == 1) --i;
        else --j;
    }
    std::reverse(hits.begin(), hits.end());
    for (size_t k = 0; k < hits.size(); ++k) {
        auto [x, y] = hits[k];
        float w = std::min(A.weights[x], B.weights[y]);
        if (w < 0.45f) {
            bool adjacent = false;
            if (k > 0 && x - hits[k - 1].first <= 2 && y - hits[k - 1].second <= 2) adjacent = true;
            if (k + 1 < hits.size() && hits[k + 1].first - x <= 2 && hits[k + 1].second - y <= 2) adjacent = true;
            if (!adjacent) continue;
        }
        pa[x] = y;
        pb[y] = x;
    }
}

struct Dsu {
    std::vector<int> p;
    explicit Dsu(int n) : p(n) { std::iota(p.begin(), p.end(), 0); }
    int find(int x) { while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; } return x; }
    bool unite(int a, int b) { a = find(a); b = find(b); if (a == b) return false; p[std::max(a, b)] = std::min(a, b); return true; }
};

Synopsis alignColumns(const std::vector<SynColumn>& cols) {
    Synopsis out;
    int k = int(cols.size());
    out.matched.resize(k);
    out.exact.resize(k);
    out.partner.resize(k);
    for (int c = 0; c < k; ++c) {
        out.matched[c].assign(cols[c].keys.size(), 0);
        out.exact[c].assign(cols[c].keys.size(), 0);
        out.partner[c].assign(cols[c].keys.size(), std::vector<int>(k, -1));
    }
    std::vector<int> offset(k + 1, 0);
    for (int c = 0; c < k; ++c) offset[c + 1] = offset[c] + cols[c].verses;
    int nodes = offset[k];
    std::vector<std::vector<float>> verseWeight(k);
    for (int c = 0; c < k; ++c) {
        verseWeight[c].assign(cols[c].verses, 0.0f);
        for (size_t t = 0; t < cols[c].keys.size(); ++t) verseWeight[c][cols[c].verse[t]] += cols[c].weights[t];
    }
    Dsu dsu(std::max(1, nodes));
    for (int c = 0; c < k; ++c)
        for (int d = c + 1; d < k; ++d) {
            std::vector<int> pa, pb;
            matchPair(cols[c], cols[d], pa, pb);
            std::map<std::pair<int, int>, float> link;
            for (size_t t = 0; t < pa.size(); ++t) {
                if (pa[t] < 0) continue;
                int u = pa[t];
                bool same = cols[c].forms[t] == cols[d].forms[u];
                out.matched[c][t] |= uint8_t(1u << d);
                out.matched[d][u] |= uint8_t(1u << c);
                if (same) { out.exact[c][t] |= uint8_t(1u << d); out.exact[d][u] |= uint8_t(1u << c); }
                out.partner[c][t][d] = u;
                out.partner[d][u][c] = int(t);
                link[{cols[c].verse[t], cols[d].verse[u]}] += std::min(cols[c].weights[t], cols[d].weights[u]);
            }
            for (auto& [vv, w] : link) {
                float lesser = std::min(verseWeight[c][vv.first], verseWeight[d][vv.second]);
                if (w >= 1.6f || (w >= 0.8f && w >= 0.35f * lesser)) dsu.unite(offset[c] + vv.first, offset[d] + vv.second);
            }
        }
    if (nodes == 0) return out;
    for (bool changed = true; changed;) {
        changed = false;
        for (int c = 0; c < k; ++c) {
            std::map<int, std::pair<int, int>> span;
            for (int v = 0; v < cols[c].verses; ++v) {
                int r = dsu.find(offset[c] + v);
                auto it = span.find(r);
                if (it == span.end()) span[r] = {v, v};
                else it->second.second = v;
            }
            for (auto& [r, ab] : span)
                for (int v = ab.first + 1; v < ab.second; ++v)
                    if (dsu.unite(offset[c] + v, offset[c] + ab.first)) changed = true;
        }
        for (int c = 0; c < k && !changed; ++c)
            for (int d = c + 1; d < k && !changed; ++d) {
                std::map<int, std::pair<int, int>> first;
                for (int v = 0; v < cols[c].verses; ++v) {
                    int r = dsu.find(offset[c] + v);
                    if (!first.count(r)) first[r] = {v, -1};
                }
                for (int v = 0; v < cols[d].verses; ++v) {
                    int r = dsu.find(offset[d] + v);
                    auto it = first.find(r);
                    if (it != first.end() && it->second.second < 0) it->second.second = v;
                }
                std::vector<std::pair<int, int>> both;
                std::vector<int> roots;
                for (auto& [r, pos] : first)
                    if (pos.second >= 0) { both.push_back(pos); roots.push_back(r); }
                for (size_t x = 0; x < both.size() && !changed; ++x)
                    for (size_t y = 0; y < both.size() && !changed; ++y)
                        if (both[x].first < both[y].first && both[x].second > both[y].second)
                            changed = dsu.unite(roots[x], roots[y]);
            }
    }
    std::map<int, int> compIndex;
    std::vector<std::vector<std::pair<int, int>>> comp;
    for (int c = 0; c < k; ++c)
        for (int v = 0; v < cols[c].verses; ++v) {
            int r = dsu.find(offset[c] + v);
            auto it = compIndex.find(r);
            if (it == compIndex.end()) {
                it = compIndex.emplace(r, int(comp.size())).first;
                comp.emplace_back(k, std::pair<int, int>{-1, -1});
            }
            auto& ab = comp[it->second][c];
            if (ab.first < 0) ab = {v, v};
            else ab.second = v;
        }
    int nc = int(comp.size());
    std::vector<std::vector<int>> next(nc);
    std::vector<int> indeg(nc, 0);
    for (int c = 0; c < k; ++c) {
        int last = -1;
        for (int v = 0; v < cols[c].verses; ++v) {
            int ci = compIndex[dsu.find(offset[c] + v)];
            if (ci != last) {
                if (last >= 0) { next[last].push_back(ci); ++indeg[ci]; }
                last = ci;
            }
        }
    }
    auto position = [&](int ci) {
        double sum = 0;
        int n = 0;
        for (int c = 0; c < k; ++c)
            if (comp[ci][c].first >= 0) { sum += double(comp[ci][c].first) / std::max(1, cols[c].verses); ++n; }
        return n ? sum / n : 0.0;
    };
    std::vector<int> order;
    std::vector<bool> done(nc, false);
    while (int(order.size()) < nc) {
        int pick = -1;
        double best = 1e9;
        for (int ci = 0; ci < nc; ++ci)
            if (!done[ci] && indeg[ci] == 0) {
                double p = position(ci);
                if (p < best) { best = p; pick = ci; }
            }
        if (pick < 0) {
            std::vector<std::pair<int, int>> merged(k, {-1, -1});
            int keep = -1;
            for (int ci = 0; ci < nc; ++ci) {
                if (done[ci]) continue;
                if (keep < 0) keep = ci;
                for (int c = 0; c < k; ++c) {
                    auto ab = comp[ci][c];
                    if (ab.first < 0) continue;
                    auto& m = merged[c];
                    if (m.first < 0) m = ab;
                    else { m.first = std::min(m.first, ab.first); m.second = std::max(m.second, ab.second); }
                }
                done[ci] = true;
            }
            comp[keep] = merged;
            order.push_back(keep);
            break;
        }
        done[pick] = true;
        order.push_back(pick);
        for (int nx : next[pick]) --indeg[nx];
    }
    std::vector<Synopsis::Row> rows;
    for (int ci : order) {
        Synopsis::Row r;
        r.a.assign(k, -1);
        r.b.assign(k, -1);
        for (int c = 0; c < k; ++c) { r.a[c] = comp[ci][c].first; r.b[c] = comp[ci][c].second; }
        rows.push_back(std::move(r));
    }
    auto colsOf = [&](const Synopsis::Row& r) { int n = 0; for (int c = 0; c < k; ++c) n += r.a[c] >= 0; return n; };
    std::vector<Synopsis::Row> merged;
    for (Synopsis::Row& r : rows) {
        if (!merged.empty()) {
            Synopsis::Row& m = merged.back();
            bool disjoint = true;
            for (int c = 0; c < k; ++c) disjoint = disjoint && !(m.a[c] >= 0 && r.a[c] >= 0);
            if (disjoint && (colsOf(r) == 1 || colsOf(m) == 1)) {
                for (int c = 0; c < k; ++c)
                    if (r.a[c] >= 0) { m.a[c] = r.a[c]; m.b[c] = r.b[c]; }
                continue;
            }
            if (colsOf(r) == 1 && colsOf(m) == 1) {
                int c = 0;
                while (r.a[c] < 0) ++c;
                if (m.a[c] >= 0 && m.b[c] + 1 == r.a[c]) { m.b[c] = r.b[c]; continue; }
            }
        }
        merged.push_back(std::move(r));
    }
    out.rows = std::move(merged);
    for (int c = 0; c < k; ++c) {
        std::fill(out.matched[c].begin(), out.matched[c].end(), uint8_t(0));
        std::fill(out.exact[c].begin(), out.exact[c].end(), uint8_t(0));
        for (auto& p : out.partner[c]) std::fill(p.begin(), p.end(), -1);
    }
    auto range = [&](int c, int a, int b, int& t0, int& t1) {
        const std::vector<int>& vs = cols[c].verse;
        t0 = int(std::lower_bound(vs.begin(), vs.end(), a) - vs.begin());
        t1 = int(std::upper_bound(vs.begin(), vs.end(), b) - vs.begin());
    };
    auto slice = [&](int c, int t0, int t1) {
        SynColumn s;
        s.keys.assign(cols[c].keys.begin() + t0, cols[c].keys.begin() + t1);
        s.forms.assign(cols[c].forms.begin() + t0, cols[c].forms.begin() + t1);
        s.weights.assign(cols[c].weights.begin() + t0, cols[c].weights.begin() + t1);
        s.verse.assign(cols[c].verse.begin() + t0, cols[c].verse.begin() + t1);
        return s;
    };
    for (const Synopsis::Row& r : out.rows)
        for (int c = 0; c < k; ++c)
            for (int d = c + 1; d < k; ++d) {
                if (r.a[c] < 0 || r.a[d] < 0) continue;
                int c0, c1, d0, d1;
                range(c, r.a[c], r.b[c], c0, c1);
                range(d, r.a[d], r.b[d], d0, d1);
                if (c1 <= c0 || d1 <= d0) continue;
                std::vector<int> pa, pb;
                matchPair(slice(c, c0, c1), slice(d, d0, d1), pa, pb);
                for (size_t t = 0; t < pa.size(); ++t) {
                    if (pa[t] >= 0 || cols[c].weights[c0 + t] < 0.47f) continue;
                    int best = -1, bestDist = 1 << 30;
                    for (size_t u = 0; u < pb.size(); ++u) {
                        if (pb[u] >= 0 || cols[d].keys[d0 + u] != cols[c].keys[c0 + t]) continue;
                        int dist = std::abs(int(u) * int(pa.size()) / std::max<int>(1, int(pb.size())) - int(t));
                        if (dist < bestDist) { bestDist = dist; best = int(u); }
                    }
                    if (best >= 0) { pa[t] = best; pb[best] = int(t); }
                }
                for (size_t t = 0; t < pa.size(); ++t) {
                    if (pa[t] < 0) continue;
                    int x = c0 + int(t), y = d0 + pa[t];
                    out.matched[c][x] |= uint8_t(1u << d);
                    out.matched[d][y] |= uint8_t(1u << c);
                    if (cols[c].forms[x] == cols[d].forms[y]) { out.exact[c][x] |= uint8_t(1u << d); out.exact[d][y] |= uint8_t(1u << c); }
                    out.partner[c][x][d] = y;
                    out.partner[d][y][c] = x;
                }
            }
    return out;
}

}
