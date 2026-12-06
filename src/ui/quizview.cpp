#include "app.h"
#include <algorithm>
#include <cmath>

namespace skrif {

namespace {

constexpr int kHome = 0, kAsk = 1, kDone = 2, kMemo = 3;
constexpr int kHitClose = 1, kHitStart = 2, kHitCheck = 3, kHitRead = 4, kHitAgain = 5, kHitMissed = 6, kHitHome = 7, kHitSharpen = 8;
constexpr int kHitMemoOpen = 9, kHitMemoAdd = 10, kHitWeek = 11, kHitHint = 12, kHitMemoStart = 13, kHitEdit = 14, kHitMemoField = 15;
constexpr int kHitScope = 100, kHitLength = 200, kHitOption = 300, kHitReview = 400, kHitBook = 600, kHitDoc = 700, kHitRemove = 1000;

const int kGroupEnd[] = {5, 17, 22, 27, 39, 44, 57, 66};
const char* const kGroupName[][2] = {{"Law", "Wet"}, {"History", "Geskiedenis"}, {"Poetry", "Poësie"}, {"Prophets", "Profete"}, {"The Twelve", "Die Twaalf"}, {"Gospels", "Evangelies"}, {"Paul", "Paulus"}, {"General letters", "Algemene briewe"}};
const char* const kScopes[][2] = {{"Whole Bible", "Hele Bybel"}, {"Old Testament", "Ou Testament"}, {"New Testament", "Nuwe Testament"}, {"One book", "Een boek"}, {"Hebrew and Greek", "Hebreeus en Grieks"}, {"The land", "Die land"}, {"Catechism", "Kategismus"}, {"Objections answered", "Besware beantwoord"}, {"Memory verses", "Geheueverse"}, {"Debate", "Debat"}};
const char* const kAbout[][2] = {
    {"The text, the books, the languages and the land, from Genesis to Revelation.", "Die teks, die boeke, die tale en die land, van Genesis tot Openbaring."},
    {"The Law, the Prophets and the Writings.", "Die Wet, die Profete en die Geskrifte."},
    {"The Gospels, Acts, the letters and Revelation.", "Die Evangelies, Handelinge, die briewe en Openbaring."},
    {"Pick the book in the chart above. Left and right arrows move along it.", "Kies die boek in die grafiek hierbo. Die pyltjies links en regs skuif daarlangs."},
    {"The words behind the translation, and what they mean.", "Die woorde agter die vertaling, en wat hulle beteken."},
    {"Find places on the relief map, name the place that is marked, and put journeys in order.", "Vind plekke op die reliëfkaart, noem die gemerkte plek, en sit reise in volgorde."},
    {"", ""},
    {"Objections to the Reformed faith at full strength. Find the strongest form, choose the reply that meets it, and write your own.", "Besware teen die Gereformeerde geloof op hul sterkste. Vind die sterkste vorm, kies die antwoord wat dit tref, en skryf jou eie."},
    {"", ""},
    {"A live disputation with Claude as opponent, brother, examiner or inquirer, with the book open or closed. It ends in a judgment.", "'n Regstreekse debat met Claude as teenstander, broeder, eksaminator of soeker, met die boek oop of toe. Dit eindig in 'n oordeel."}};
const char* const kTopics[][2] = {{"The text", "Die teks"}, {"Knowledge", "Kennis"}, {"Hebrew and Greek", "Hebreeus en Grieks"}, {"The land", "Die land"}, {"Catechism", "Kategismus"}, {"Memory verses", "Geheueverse"}, {"Objections", "Besware"}};

TextStyle style(float size, float leading = 1.4f, bool nowrap = false) {
    TextStyle s;
    s.size = size;
    s.leading = leading;
    s.nowrap = nowrap;
    return s;
}

Color alpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

PathData slab(const Rect& r, float cut) {
    PathData p;
    p.begin(r.x, r.y, true);
    p.line(r.r() - cut, r.y);
    p.line(r.r(), r.y + cut);
    p.line(r.r(), r.b());
    p.line(r.x, r.b());
    p.end(true);
    return p;
}

std::wstring cut(const std::wstring& s, size_t n) {
    std::wstring flat = s;
    for (auto& ch : flat)
        if (ch == L'\n') ch = L' ';
    if (flat.size() <= n) return flat;
    size_t at = flat.rfind(L' ', n);
    return flat.substr(0, at == std::wstring::npos ? n : at) + L"\x2026";
}

int wordCount(const std::wstring& s) {
    int n = 0;
    bool in = false;
    for (wchar_t ch : s) {
        bool letter = iswalnum(ch) != 0;
        if (letter && !in) ++n;
        in = letter;
    }
    return n;
}

bool verseRecall(const Question& q) { return q.topic == QuizTopic::Memory || wordCount(firstAnswer(q.answer)) > 5; }

}

int App::quizDay() const { return dayNumber(today()); }

std::vector<int> App::quizDocs() const {
    std::vector<int> out;
    for (size_t d = 0; d < lib_.docs.n; ++d) {
        if (!confShown(uint32_t(d))) continue;
        int asked = 0;
        for (uint32_t s = lib_.docs[d].secStart; s < lib_.docs[d].secStart + lib_.docs[d].secCount; ++s) asked += *lib_.str(lib_.secs[s].question) && *lib_.str(lib_.secs[s].text) ? 1 : 0;
        if (asked >= 20) out.push_back(int(d));
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return confRank(uint32_t(a)) < confRank(uint32_t(b)); });
    return out;
}

float App::quizEdge(int scope) const {
    int day = quizDay();
    auto span = [&](int a, int b) {
        float sum = 0;
        for (int k = a; k < b; ++k) sum += quizDeck_.edge(k, day);
        return sum / float(b - a);
    };
    auto topic = [&](QuizTopic t) {
        QuizDeck::Tally tally = quizDeck_.topic(t);
        return tally.answered ? float(tally.right) / float(tally.answered) * std::min(1.0f, tally.answered / 30.0f) : 0.0f;
    };
    switch (QuizScope(scope)) {
        case QuizScope::Whole: return span(0, 66);
        case QuizScope::Old: return span(0, 39);
        case QuizScope::New: return span(39, 66);
        case QuizScope::Book: return quizDeck_.edge(quiz_.book, day);
        case QuizScope::Tongues: return topic(QuizTopic::Tongues);
        case QuizScope::Land: return topic(QuizTopic::Land);
        case QuizScope::Catechism: return topic(QuizTopic::Doctrine);
        case QuizScope::Objections:
        case QuizScope::Debate: return topic(QuizTopic::Objection);
        default: return topic(QuizTopic::Memory);
    }
}

std::wstring App::spanText(Span sp) {
    std::wstring text;
    int t = primary() == kOriginal ? 0 : primary();
    for (int v = sp.a; v <= sp.b; ++v) {
        std::wstring one = versePlain(t, v);
        if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
        if (!text.empty()) text += L' ';
        text += one;
    }
    return text;
}

Span App::readingSpan() {
    int a = focus_ >= 0 ? focus_ : topVid();
    return Span{a, focus_ >= 0 ? std::max(focus_, focusEnd_) : a};
}

void App::memorise(Span sp) {
    if (!sp.valid()) return;
    ShiftGuard guard(lib_.canon);
    std::wstring ref = widen(formatSpan(lib_.canon, sp, RefStyle::Full, lang_));
    if (quizDeck_.hasMemo(sp)) {
        toast(ref + trw(" is already a memory verse", " is reeds 'n geheuevers"));
        return;
    }
    if (sp.b - sp.a > 11) {
        toast(trw("Take twelve verses or fewer at a time", "Neem twaalf verse of minder op 'n slag"));
        return;
    }
    quizDeck_.addMemo(sp, quizDay());
    quizDeck_.save();
    toast(ref + trw(" is now a memory verse", " is nou 'n geheuevers"));
    invalidate();
}

Question App::memoQuestion(Span ref) {
    ShiftGuard guard(lib_.canon);
    Question q;
    q.mode = QuizMode::Recall;
    q.topic = QuizTopic::Memory;
    q.ref = ref;
    q.kind = trw("Memory verse", "Geheuevers");
    q.prompt = trw("Write out ", "Skryf ") + widen(formatSpan(lib_.canon, ref, RefStyle::Full, lang_)) + trw(".", " uit.");
    q.answer = spanText(ref);
    return q;
}

std::vector<Question> App::quizMemory(bool onlyDue) {
    std::vector<QuizDeck::Memo> list = quizDeck_.memos();
    std::stable_sort(list.begin(), list.end(), [](const QuizDeck::Memo& a, const QuizDeck::Memo& b) { return a.due < b.due; });
    std::vector<Question> out;
    for (const QuizDeck::Memo& m : list) {
        if ((onlyDue && m.due > quizDay()) || int(out.size()) >= quiz_.length) continue;
        Question q = memoQuestion(m.ref);
        if (!q.answer.empty()) out.push_back(std::move(q));
    }
    return out;
}

QuizSources App::quizSources() {
    QuizSources s;
    s.lib = &lib_;
    s.atlas = &atlas_;
    s.parallels = &parallels_;
    s.intros = &intros_;
    s.lang = lang_;
    s.translation = primary() == kOriginal ? 0 : primary();
    s.verse = [this](int v) {
        std::wstring t = versePlain(primary() == kOriginal ? 0 : primary(), v);
        return t.size() == 1 && t[0] == wchar_t(mark::Joined) ? std::wstring() : t;
    };
    s.shelved = [this](int b) { return shelved(b); };
    for (const Journey& j : journeys_) {
        QuizRoute r;
        r.title = widen(j.title);
        r.range = j.range;
        for (const Journey::Stop& st : j.stops) {
            std::wstring name = widen(st.name);
            if (!name.empty()) name[0] = wchar_t(towupper(name[0]));
            if (!name.empty() && (r.stops.empty() || r.stops.back() != name)) r.stops.push_back(name);
        }
        s.routes.push_back(std::move(r));
    }
    s.level = quizEdge(quiz_.scope);
    s.doc = quiz_.doc;
    if (quiz_.week && quiz_.doc >= 0 && std::string(lib_.str(lib_.docs[quiz_.doc].title)).find("Heidelberg") != std::string::npos) {
        Today td = calendar_.day(Lectionary::LordsDay, today(), lang_);
        s.firstQ = td.firstQ;
        s.lastQ = td.lastQ;
    }
    return s;
}

void App::openQuiz() {
    if (paletteOpen_) closePalette();
    if (set_.open) closeSettings();
    wantPopover(Span(), 0, 0);
    quiz_.open = true;
    quiz_.t.target = 1;
    quiz_.book = std::min(65, lib_.canon.ref(topVid()).book);
    quiz_.scope = std::clamp(atoi(user_.get("quiz.scope", "0").c_str()), 0, int(QuizScope::Count) - 1);
    int length = atoi(user_.get("quiz.length", "10").c_str());
    quiz_.length = length == 20 || length == 30 ? length : 10;
    std::vector<int> docs = quizDocs();
    if (std::find(docs.begin(), docs.end(), quiz_.doc) == docs.end()) {
        quiz_.doc = docs.empty() ? -1 : docs[0];
        std::string want = user_.get("quiz.doc", "");
        for (int d : docs)
            if (want == lib_.str(lib_.docs[d].code)) quiz_.doc = d;
    }
    quiz_.memoEdit.multiline = false;
    quiz_.edit.multiline = true;
    quizHome();
}

void App::quizHome() {
    debate_.call.reset();
    debate_.waiting = false;
    quiz_.stage = kHome;
    quiz_.hover = 0;
    quiz_.hoverBook = -1;
    quiz_.chart.snap(0);
    quiz_.chart.target = 1;
    quizTurn();
    invalidate();
}

void App::closeQuiz() {
    quiz_.open = false;
    quiz_.t.target = 0;
    quiz_.mapDown = false;
    invalidate();
}

void App::quizTurn() {
    quiz_.picked.fill(false);
    quiz_.graded = false;
    quiz_.lastRight = false;
    quiz_.in.snap(0);
    quiz_.in.target = 1;
    quiz_.grade.snap(0);
    quiz_.scroll = 0;
    quiz_.glide = 0;
    quiz_.hits.clear();
    quiz_.seq.clear();
    quiz_.deal.clear();
    quiz_.edit.set(L"");
    quiz_.hints = 0;
    quiz_.recall = RecallMark();
    quiz_.pinSet = quiz_.mapDown = quiz_.mapFit = quiz_.anchor = quiz_.peek = quiz_.shown = false;
    quiz_.km = 0;
    if (quiz_.stage != kAsk || quiz_.at >= int(quiz_.questions.size())) return;
    const Question& q = quiz_.questions[quiz_.at];
    if (q.mode == QuizMode::Order) {
        int n = std::min(int(q.options.size()), int(quiz_.slot.size()));
        for (int i = 0; i < n; ++i) quiz_.deal.push_back(i);
        for (int k = 0; k < 8 && std::is_sorted(quiz_.deal.begin(), quiz_.deal.end()); ++k) std::shuffle(quiz_.deal.begin(), quiz_.deal.end(), quiz_.rng);
        for (int row = 0; row < n; ++row) quiz_.slot[quiz_.deal[row]].snap(float(row));
    }
    if (q.topic == QuizTopic::Memory) {
        const QuizDeck::Memo* m = quizDeck_.memo(q.ref);
        quiz_.peek = m && m->kept == 0;
    }
}

void App::quizStart(std::vector<Question> questions) {
    QuizScope scope = QuizScope(quiz_.scope);
    if (questions.empty() && scope == QuizScope::Debate) {
        user_.set("quiz.scope", std::to_string(quiz_.scope));
        openDebate();
        return;
    }
    quiz_.practice = !questions.empty();
    quiz_.dueRound = false;
    if (questions.empty() && scope == QuizScope::Memory) {
        questions = quizMemory(true);
        if (questions.empty()) {
            questions = quizMemory(false);
            quiz_.practice = true;
        }
        if (questions.empty()) {
            toast(trw("You have no memory verses yet", "Jy het nog geen geheueverse nie"));
            return;
        }
    } else if (questions.empty()) {
        ShiftGuard guard(lib_.canon);
        std::vector<Question> back;
        for (Question& b : quizDeck_.due(quizDay(), 100000)) {
            int book = b.ref.valid() ? lib_.canon.ref(b.ref.a).book : -1;
            bool bible = b.topic != QuizTopic::Doctrine && b.topic != QuizTopic::Objection && (book < 0 || shelved(book));
            bool fits = false;
            switch (scope) {
                case QuizScope::Whole: fits = bible; break;
                case QuizScope::Old: fits = bible && book >= 0 && book < 39; break;
                case QuizScope::New: fits = bible && book >= 39; break;
                case QuizScope::Book: fits = bible && book == quiz_.book; break;
                case QuizScope::Tongues: fits = b.topic == QuizTopic::Tongues; break;
                case QuizScope::Land: fits = b.topic == QuizTopic::Land; break;
                case QuizScope::Catechism: fits = b.topic == QuizTopic::Doctrine; break;
                case QuizScope::Objections: fits = b.topic == QuizTopic::Objection; break;
                default: break;
            }
            if (b.place >= atlas_.placeCount() || (b.place >= 0 && !atlas_.ready())) fits = false;
            if (fits && int(back.size()) < quiz_.length / 2) back.push_back(std::move(b));
        }
        questions = quizBank_.make(quizSources(), scope, quiz_.book, quiz_.length, quiz_.rng);
        if (!questions.empty() || !back.empty()) {
            std::vector<Question> round = back;
            for (Question& n : questions) {
                bool twice = false;
                for (const Question& b : back) twice = twice || (n.prompt == b.prompt && n.quote == b.quote);
                if (!twice && int(round.size()) < quiz_.length) round.push_back(std::move(n));
            }
            std::shuffle(round.begin(), round.end(), quiz_.rng);
            questions = std::move(round);
        }
    }
    if (questions.empty()) {
        toast(trw("There is not enough here to ask about", "Hier is nie genoeg om oor te vra nie"));
        return;
    }
    user_.set("quiz.scope", std::to_string(quiz_.scope));
    user_.set("quiz.length", std::to_string(quiz_.length));
    if (quiz_.doc >= 0) user_.set("quiz.doc", lib_.str(lib_.docs[quiz_.doc].code));
    quiz_.questions = std::move(questions);
    quiz_.missed.clear();
    quiz_.outcome.assign(quiz_.questions.size(), 0);
    quiz_.edgeBefore.clear();
    quiz_.asked.fill(0);
    quiz_.got.fill(0);
    quiz_.at = quiz_.score = 0;
    quiz_.stage = kAsk;
    quizTurn();
}

void App::quizGrade() {
    if (quiz_.stage != kAsk || quiz_.graded) return;
    const Question& q = quiz_.questions[quiz_.at];
    bool right = true;
    if (q.mode == QuizMode::Choice) {
        bool any = false;
        for (size_t i = 0; i < q.options.size() && i < quiz_.picked.size(); ++i) {
            any = any || quiz_.picked[i];
            right = right && quiz_.picked[i] == bool(q.correct[i]);
        }
        if (!any) return;
    } else if (q.mode == QuizMode::Order) {
        if (quiz_.seq.size() != quiz_.deal.size()) return;
        for (size_t i = 0; i < quiz_.seq.size(); ++i) right = right && quiz_.seq[i] == int(i);
        for (size_t i = 0; i < quiz_.deal.size(); ++i) quiz_.slot[i].target = float(i);
    } else if (q.mode == QuizMode::Recall) {
        if (quiz_.edit.text.find_first_not_of(L" \n") == std::wstring::npos) return;
        if (verseRecall(q)) {
            quiz_.recall = markRecall(firstAnswer(q.answer), quiz_.edit.text);
            int words = int(quiz_.recall.words.size());
            float score = float(std::max(0, quiz_.recall.right - quiz_.hints)) / float(std::max({1, words, quiz_.recall.typed}));
            right = score >= 0.9f;
        } else right = shortAnswerRight(q.answer, quiz_.edit.text);
    } else if (q.mode == QuizMode::Argue) {
        if (!quiz_.shown) {
            if (quiz_.edit.text.find_first_not_of(L" \n") == std::wstring::npos) return;
            quiz_.shown = true;
            quiz_.picked.fill(false);
            invalidate();
            return;
        }
        int made = 0, points = int(std::min(q.options.size(), quiz_.picked.size()));
        for (int i = 0; i < points; ++i) made += quiz_.picked[i] ? 1 : 0;
        right = made * 3 >= points * 2;
    } else {
        if (!quiz_.pinSet || q.place < 0 || q.place >= atlas_.placeCount()) return;
        const PlaceRec& p = atlas_.place(q.place);
        quiz_.km = float(std::hypot(quiz_.pinX - p.x, quiz_.pinY - p.y) / 1000.0);
        right = quiz_.km <= quizFrame(p.lon, p.lat).tolerance;
    }
    quiz_.graded = true;
    quiz_.lastRight = right;
    quiz_.peek = false;
    quiz_.grade.target = 1;
    quiz_.outcome[quiz_.at] = right ? 1 : 2;
    ++quiz_.asked[int(q.topic)];
    if (right) {
        ++quiz_.score;
        ++quiz_.got[int(q.topic)];
    } else quiz_.missed.push_back(quiz_.at);
    if (!quiz_.practice) {
        int book = q.ref.valid() && q.topic != QuizTopic::Doctrine && q.topic != QuizTopic::Objection ? lib_.canon.ref(q.ref.a).book : -1;
        if (book >= 0 && !quiz_.edgeBefore.count(book)) quiz_.edgeBefore[book] = quizDeck_.edge(book, quizDay());
        quizDeck_.answer(q, book, right, quizDay());
        if (q.topic == QuizTopic::Memory) quizDeck_.answerMemo(q.ref, right, quizDay());
        quizDeck_.save();
    }
    invalidate();
}

void App::quizNext() {
    if (quiz_.at + 1 < int(quiz_.questions.size())) {
        ++quiz_.at;
        quizTurn();
    } else {
        quiz_.stage = kDone;
        if (!quiz_.practice && !quiz_.dueRound) {
            std::string key = "quiz.top." + std::to_string(quiz_.scope);
            int percent = int(std::lround(100.0 * quiz_.score / double(quiz_.questions.size())));
            if (percent > atoi(user_.get(key, "0").c_str())) {
                user_.set(key, std::to_string(percent));
                user_.save();
            }
        }
        quizTurn();
    }
    invalidate();
}

void App::quizPick(int i) {
    if (quiz_.stage != kAsk || quiz_.graded) return;
    const Question& q = quiz_.questions[quiz_.at];
    if (q.mode == QuizMode::Order) {
        std::vector<int> rows = quiz_.seq;
        for (int d : quiz_.deal)
            if (std::find(quiz_.seq.begin(), quiz_.seq.end(), d) == quiz_.seq.end()) rows.push_back(d);
        if (i < 0 || i >= int(rows.size())) return;
        auto it = std::find(quiz_.seq.begin(), quiz_.seq.end(), rows[i]);
        if (it != quiz_.seq.end()) quiz_.seq.erase(it);
        else quiz_.seq.push_back(rows[i]);
        rows = quiz_.seq;
        for (int d : quiz_.deal)
            if (std::find(quiz_.seq.begin(), quiz_.seq.end(), d) == quiz_.seq.end()) rows.push_back(d);
        for (size_t row = 0; row < rows.size(); ++row) quiz_.slot[rows[row]].target = float(row);
        invalidate();
        return;
    }
    if (q.mode == QuizMode::Argue && quiz_.shown && i >= 0 && i < int(q.options.size()) && i < int(quiz_.picked.size())) {
        quiz_.picked[i] = !quiz_.picked[i];
        invalidate();
        return;
    }
    if (q.mode != QuizMode::Choice || i < 0 || i >= int(q.options.size()) || i >= int(quiz_.picked.size())) return;
    if (!q.multi && q.answers() == 1) {
        quiz_.picked.fill(false);
        quiz_.picked[i] = true;
        quizGrade();
    } else quiz_.picked[i] = !quiz_.picked[i];
    invalidate();
}

void App::quizAct(int hit) {
    if (hit == kHitClose) {
        if (quiz_.stage == kHome) closeQuiz();
        else quizHome();
    } else if (hit == kHitStart || hit == kHitAgain) quizStart({});
    else if (hit == kHitCheck) {
        if (quiz_.graded) quizNext();
        else quizGrade();
    } else if (hit == kHitSharpen) {
        std::vector<Question> back = quizDeck_.due(quizDay(), quiz_.length);
        back.erase(std::remove_if(back.begin(), back.end(), [&](const Question& q) { return q.place >= atlas_.placeCount() || (q.place >= 0 && !atlas_.ready()); }), back.end());
        for (Question& m : quizMemory(true))
            if (int(back.size()) < quiz_.length) back.push_back(std::move(m));
        if (!back.empty()) {
            quizStart(std::move(back));
            quiz_.practice = false;
            quiz_.dueRound = true;
        }
    } else if (hit == kHitHome) quizHome();
    else if (hit == kHitMissed) {
        std::vector<Question> again;
        for (int i : quiz_.missed) again.push_back(quiz_.questions[i]);
        if (!again.empty()) quizStart(std::move(again));
    } else if (hit == kHitMemoOpen) {
        quiz_.stage = kMemo;
        quiz_.memoEdit.set(L"");
        quizTurn();
    } else if (hit == kHitMemoAdd) memorise(readingSpan());
    else if (hit == kHitMemoStart) {
        quiz_.scope = int(QuizScope::Memory);
        quizStart({});
    } else if (hit == kHitWeek) quiz_.week = !quiz_.week;
    else if (hit == kHitHint) {
        if (quiz_.stage == kAsk && !quiz_.graded && quiz_.questions[quiz_.at].mode == QuizMode::Recall) {
            quiz_.edit.set(nextWord(firstAnswer(quiz_.questions[quiz_.at].answer), quiz_.edit.text));
            ++quiz_.hints;
            quiz_.peek = false;
        }
    } else if (hit == kHitRead || (hit >= kHitReview && hit < kHitBook)) {
        int i = hit == kHitRead ? quiz_.at : hit - kHitReview;
        Span sp = quiz_.questions[i].ref;
        if (sp.valid()) {
            closeQuiz();
            Action a;
            a.kind = Action::Go;
            a.a = sp.a;
            a.b = sp.b;
            perform(a);
        }
    } else if (hit >= kHitRemove) {
        int i = hit - kHitRemove;
        if (i < int(quizDeck_.memos().size())) {
            quizDeck_.removeMemo(quizDeck_.memos()[i].ref);
            quizDeck_.save();
        }
    } else if (hit >= kHitDoc) quiz_.doc = hit - kHitDoc;
    else if (hit >= kHitBook) {
        quiz_.book = hit - kHitBook;
        quiz_.scope = int(QuizScope::Book);
    } else if (hit >= kHitOption) quizPick(hit - kHitOption);
    else if (hit >= kHitLength) quiz_.length = hit - kHitLength;
    else if (hit >= kHitScope) quiz_.scope = hit - kHitScope;
    invalidate();
}

float App::quizScale() const { return std::exp2(quiz_.mlog.v); }

Point App::quizPoint(double wx, double wy) const {
    float s = quizScale();
    const Rect& r = quiz_.mapRect;
    return Point{float((wx - quiz_.mcx) / s) + r.x + r.w * 0.5f, float((quiz_.mcy - wy) / s) + r.y + r.h * 0.5f};
}

void App::quizFit(const Rect& area) {
    bool resized = std::fabs(area.w - quiz_.mapRect.w) > 0.5f || std::fabs(area.h - quiz_.mapRect.h) > 0.5f;
    quiz_.mapRect = area;
    if (quiz_.mapFit && !resized) return;
    const Question& q = quiz_.questions[quiz_.at];
    if (q.place < 0 || q.place >= atlas_.placeCount()) return;
    const PlaceRec& p = atlas_.place(q.place);
    MapFrame f = quizFrame(p.lon, p.lat);
    const MapInfo& mi = atlas_.info();
    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) {
            double px, py;
            atlas_.lcc().forward(f.lon0 + (f.lon1 - f.lon0) * i / 4.0, f.lat0 + (f.lat1 - f.lat0) * j / 4.0, px, py);
            minx = std::min(minx, px);
            maxx = std::max(maxx, px);
            miny = std::min(miny, py);
            maxy = std::max(maxy, py);
        }
    minx = std::max(minx, mi.x0);
    maxx = std::min(maxx, mi.x1);
    miny = std::max(miny, mi.ybottom);
    maxy = std::min(maxy, mi.ytop);
    double s = std::max((maxx - minx) / std::max(100.0f, area.w), (maxy - miny) / std::max(100.0f, area.h));
    double widest = s;
    if (q.mark) {
        s = std::min(s, f.tolerance < 20 ? 330.0 : 3200.0);
        minx = maxx = p.x;
        miny = maxy = p.y;
    }
    double hw = area.w * 0.5 * s, hh = area.h * 0.5 * s;
    quiz_.mcx = std::clamp((minx + maxx) * 0.5, std::min(mi.x0 + hw, (mi.x0 + mi.x1) * 0.5), std::max(mi.x1 - hw, (mi.x0 + mi.x1) * 0.5));
    quiz_.mcy = std::clamp((miny + maxy) * 0.5, std::min(mi.ybottom + hh, (mi.ybottom + mi.ytop) * 0.5), std::max(mi.ytop - hh, (mi.ybottom + mi.ytop) * 0.5));
    quiz_.mlog.snap(float(std::log2(s)));
    quiz_.bodyH = float(std::log2(widest));
    quiz_.anchor = false;
    quiz_.mapFit = true;
}

bool App::quizStep(float dt) {
    bool moving = quiz_.t.step(dt, 220);
    if (!quiz_.open && quiz_.t.v < 0.005f) return moving;
    moving |= quiz_.in.step(dt, 110);
    moving |= quiz_.grade.step(dt, 160);
    moving |= quiz_.chart.step(dt, 60);
    if (std::fabs(quiz_.glide) < 0.3f) quiz_.glide = 0;
    else {
        float step = quiz_.glide * (1.0f - std::exp(-dt * 15.0f));
        quiz_.scroll += step;
        quiz_.glide -= step;
        if (quiz_.scroll < -40) quiz_.glide = 0;
        moving = true;
        invalidate();
    }
    if (quiz_.open) moving |= debateStep(dt);
    for (Spring& s : quiz_.slot) moving |= s.step(dt, 200);
    if (quiz_.mlog.step(dt, 170)) {
        moving = true;
        if (quiz_.anchor) {
            float s = quizScale();
            const Rect& r = quiz_.mapRect;
            quiz_.mcx = quiz_.ax - (quiz_.apx - (r.x + r.w * 0.5f)) * s;
            quiz_.mcy = quiz_.ay + (quiz_.apy - (r.y + r.h * 0.5f)) * s;
        }
    }
    if (quiz_.open && quiz_.stage == kAsk && quiz_.at < int(quiz_.questions.size())) {
        const Question& q = quiz_.questions[quiz_.at];
        if (q.place >= 0) moving |= quizTiles(dt);
        if ((q.mode == QuizMode::Recall || (q.mode == QuizMode::Argue && !quiz_.shown)) && !quiz_.graded) moving = true;
    }
    if (quiz_.open && quiz_.stage == kMemo) moving = true;
    return moving;
}

void App::quizWheel(float delta) {
    if (quiz_.stage >= kStageDebateSetup) {
        debateWheel(delta);
        return;
    }
    bool map = quiz_.stage == kAsk && quiz_.mapFit && quiz_.mapRect.has(mx_, my_);
    if (!map) {
        quiz_.glide -= delta * 110.0f;
        invalidate();
        return;
    }
    float s = quizScale();
    const Rect& r = quiz_.mapRect;
    quiz_.ax = quiz_.mcx + (mx_ - (r.x + r.w * 0.5f)) * s;
    quiz_.ay = quiz_.mcy - (my_ - (r.y + r.h * 0.5f)) * s;
    quiz_.apx = mx_;
    quiz_.apy = my_;
    quiz_.anchor = true;
    quiz_.mlog.target = std::clamp(quiz_.mlog.target - delta * 0.42f, std::log2(60.0f), quiz_.bodyH + 0.2f);
    invalidate();
}

void App::quizMouse(float x, float y, bool click) {
    if (quiz_.mapDown && !click) {
        if (std::hypot(x - quiz_.downX, y - quiz_.downY) > 4.0f) quiz_.mapMoved = true;
        if (quiz_.mapMoved) {
            float s = quizScale();
            quiz_.mcx = quiz_.grabX - (x - quiz_.downX) * s;
            quiz_.mcy = quiz_.grabY + (y - quiz_.downY) * s;
            quiz_.anchor = false;
            invalidate();
        }
        return;
    }
    int found = 0;
    for (const auto& h : quiz_.hits)
        if (h.first.has(x, y)) found = h.second;
    if (quiz_.stage >= kStageDebateSetup && found != kHitClose) {
        quiz_.hover = 0;
        debateMouse(x, y, click);
        return;
    }
    int book = found >= kHitBook && found < kHitDoc ? found - kHitBook : -1;
    if (found != quiz_.hover || book != quiz_.hoverBook) invalidate();
    quiz_.hover = found;
    quiz_.hoverBook = book;
    bool map = quiz_.stage == kAsk && quiz_.mapFit && quiz_.mapRect.has(x, y) && !found;
    if (host_) host_->pointer(found == kHitEdit || found == kHitMemoField ? Pointer::Text : found ? Pointer::Hand : Pointer::Arrow);
    if (click && map) {
        quiz_.mapDown = true;
        quiz_.mapMoved = false;
        quiz_.downX = x;
        quiz_.downY = y;
        quiz_.grabX = quiz_.mcx;
        quiz_.grabY = quiz_.mcy;
        if (host_) host_->capture(true);
        return;
    }
    if (click && found == kHitEdit) {
        Rect box;
        for (const auto& h : quiz_.hits)
            if (h.second == kHitEdit) box = h.first;
        quiz_.edit.click(g_, x - box.x - 22, y - box.y - 18, false);
        invalidate();
        return;
    }
    if (click && found && found != kHitMemoField) quizAct(found);
}

void App::quizUp(float x, float y) {
    if (!quiz_.mapDown) return;
    quiz_.mapDown = false;
    if (host_) host_->capture(false);
    if (quiz_.mapMoved || quiz_.graded || quiz_.stage != kAsk) return;
    if (quiz_.questions[quiz_.at].mode != QuizMode::Place) return;
    float s = quizScale();
    const Rect& r = quiz_.mapRect;
    quiz_.pinX = quiz_.mcx + (x - (r.x + r.w * 0.5f)) * s;
    quiz_.pinY = quiz_.mcy - (y - (r.y + r.h * 0.5f)) * s;
    quiz_.pinSet = true;
    invalidate();
}

void App::quizChar(wchar_t ch) {
    if (quiz_.stage >= kStageDebateSetup) {
        debateChar(ch);
        return;
    }
    if (ch < 32 || ch == 127) return;
    if (quiz_.stage == kMemo) {
        quiz_.memoEdit.insert(std::wstring(1, ch));
        invalidate();
        return;
    }
    QuizMode typing = quiz_.stage == kAsk ? quiz_.questions[quiz_.at].mode : QuizMode::Choice;
    if (quiz_.stage != kAsk || quiz_.graded || !(typing == QuizMode::Recall || (typing == QuizMode::Argue && !quiz_.shown))) return;
    quiz_.edit.insert(std::wstring(1, ch));
    quiz_.peek = false;
    invalidate();
}

void App::quizKey(int vk, bool ctrl, bool shift) {
    if (vk == key::Escape) {
        quizAct(kHitClose);
        return;
    }
    if (quiz_.stage >= kStageDebateSetup) {
        debateKey(vk, ctrl, shift);
        return;
    }
    if (quiz_.stage == kMemo) {
        if (vk == key::Return) {
            std::string typed = narrow(quiz_.memoEdit.text);
            for (const char* word : {" to ", " tot "}) {
                size_t at = typed.find(word);
                if (at != std::string::npos) typed.replace(at, strlen(word), "-");
            }
            Span sp;
            if (parseRef(lib_.canon, typed, sp) && spanShelved(sp)) {
                memorise(sp);
                quiz_.memoEdit.set(L"");
            } else if (!typed.empty()) toast(trw("That is not a reference I can read", "Dit is nie 'n verwysing wat ek kan lees nie"));
            else if (!quizDeck_.memos().empty()) quizAct(kHitMemoStart);
        } else {
            quiz_.memoEdit.press(vk, ctrl, shift, g_, host_);
            quiz_.memoEdit.dirty = true;
        }
        invalidate();
        return;
    }
    if (quiz_.stage == kAsk) {
        const Question& q = quiz_.questions[quiz_.at];
        if ((q.mode == QuizMode::Recall || (q.mode == QuizMode::Argue && !quiz_.shown)) && !quiz_.graded) {
            if (vk == key::Return) quizGrade();
            else if (vk == key::Tab && q.mode == QuizMode::Recall) quizAct(kHitHint);
            else if (vk == key::Tab) return;
            else {
                quiz_.edit.press(vk, ctrl, shift, g_, host_);
                quiz_.edit.dirty = true;
            }
            invalidate();
            return;
        }
        if (vk >= '1' && vk <= '8') quizPick(vk - '1');
        else if (vk == key::Back && q.mode == QuizMode::Order && !quiz_.graded && !quiz_.seq.empty()) quizPick(int(quiz_.seq.size()) - 1);
        else if (vk == key::Return || vk == key::Space) quizAct(kHitCheck);
        else if (vk == key::Up) quiz_.glide -= 90;
        else if (vk == key::Down) quiz_.glide += 90;
    } else if (quiz_.stage == kHome) {
        int count = int(QuizScope::Count);
        if (vk == key::Return || vk == key::Space) quizAct(kHitStart);
        else if (vk == key::Up) quiz_.scope = (quiz_.scope + count - 1) % count;
        else if (vk == key::Down) quiz_.scope = (quiz_.scope + 1) % count;
        else if ((vk == key::Left || vk == key::Right) && quiz_.scope == int(QuizScope::Book)) quiz_.book = std::clamp(quiz_.book + (vk == key::Left ? -1 : 1), 0, 65);
        else if (vk == key::Left || vk == key::Right) quiz_.length = std::clamp(quiz_.length + (vk == key::Left ? -10 : 10), 10, 30);
    } else if (vk == key::Return || vk == key::Space) quizAct(kHitAgain);
    else if (vk == key::Up) quiz_.glide -= 90;
    else if (vk == key::Down) quiz_.glide += 90;
    invalidate();
}

void App::quizDump(const std::wstring& path) {
    ShiftGuard guard(lib_.canon);
    std::string out;
    int keepScope = quiz_.scope, keepBook = quiz_.book;
    std::vector<int> docs = quizDocs();
    if (quiz_.doc < 0 && !docs.empty()) quiz_.doc = docs[0];
    std::vector<std::string> problems;
    QuizBank bank;
    bank.load(base_ + L"/content/quiz.md", lib_.canon, &problems);
    bank.loadKeys(base_ + L"/content/keyverses.md", lib_.canon, &problems);
    bank.loadObjections(base_ + L"/content/objections.md", lib_.canon, &problems);
    out += "objections " + std::to_string(bank.objections().size()) + "\n";
    out += "written " + std::to_string(bank.size()) + " keys " + std::to_string(bank.keys().size()) + "\n";
    for (const std::string& p : problems) out += "PROBLEM " + p + "\n";
    int thin = 0;
    for (int b = 0; b < 66; ++b)
        if (bank.writtenFor(b, lib_.canon) < 2) {
            out += "THIN " + std::string(bookName(b, Lang::English)) + " " + std::to_string(bank.writtenFor(b, lib_.canon)) + "\n";
            ++thin;
        }
    out += "thin books " + std::to_string(thin) + "\n";
    auto show = [&](const std::string& title, int scope, int book) {
        quiz_.scope = scope;
        quiz_.book = book;
        std::vector<Question> qs = quizBank_.make(quizSources(), QuizScope(scope), book, 30, quiz_.rng);
        out += "\n==== " + title + " (" + std::to_string(qs.size()) + ")\n";
        for (const Question& q : qs) {
            out += "\n[" + narrow(q.kind) + "] mode " + std::to_string(int(q.mode)) + " topic " + std::to_string(int(q.topic)) + (q.ref.valid() ? " @ " + formatSpan(lib_.canon, q.ref, RefStyle::Abbrev) : "") + "\n";
            out += "Q: " + narrow(q.prompt) + "\n";
            if (!q.quote.empty()) out += "   \"" + narrow(q.quote) + "\"\n";
            for (size_t i = 0; i < q.options.size(); ++i) out += std::string(q.mode == QuizMode::Order ? "   = " : q.correct[i] ? "   + " : "   - ") + narrow(q.options[i]) + "\n";
            if (!q.answer.empty()) out += "   ~ " + narrow(q.answer) + "\n";
            if (q.place >= 0) out += "   place " + narrow(placeName(q.place)) + "\n";
            if (!q.note.empty()) out += "   > " + narrow(q.note) + "\n";
        }
    };
    for (int s = 0; s < int(QuizScope::Memory); ++s) show(kScopes[s][0], s, 44);
    show("Genesis", int(QuizScope::Book), 0);
    show("Psalms", int(QuizScope::Book), 18);
    show("Obadiah", int(QuizScope::Book), 30);
    show("John", int(QuizScope::Book), 42);
    show("Acts", int(QuizScope::Book), 43);
    quiz_.scope = keepScope;
    quiz_.book = keepBook;
    if (FILE* f = openFile(path, "wb")) {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
}

Layout App::quizRich(const std::wstring& s, const TextStyle& st, float width) {
    Layout l = g_.layout(s, st, width);
    auto kind = [](wchar_t ch) { return (ch >= 0x370 && ch <= 0x3FF) || (ch >= 0x1F00 && ch <= 0x1FFF) ? 1 : (ch >= 0x590 && ch <= 0x5FF) || (ch >= 0xFB1D && ch <= 0xFB4F) ? 2 : 0; };
    size_t i = 0;
    while (i < s.size()) {
        int k = kind(s[i]);
        if (!k) {
            ++i;
            continue;
        }
        size_t e = i;
        while (e < s.size() && (kind(s[e]) == k || (s[e] == L' ' && e + 1 < s.size() && kind(s[e + 1]) == k) || (s[e] >= 0x300 && s[e] <= 0x36F))) ++e;
        g_.face(l, uint32_t(i), uint32_t(e - i), k == 1 ? Face::Greek : Face::Hebrew);
        g_.size(l, uint32_t(i), uint32_t(e - i), st.size * (k == 2 ? 1.12f : 1.2f));
        i = e;
    }
    return l;
}

float App::quizText(const std::wstring& s, const TextStyle& st, float x, float y, float width, const Color& col) {
    Layout l = quizRich(s, st, width);
    g_.text(l, x, y, col);
    return g_.layoutHeight(l);
}

float App::quizWidth(const std::wstring& s, const TextStyle& st) { return g_.layoutWidth(quizRich(s, st, 4000)); }

float App::quizLink(const std::wstring& s, float x, float y, int hit, const Color& col, float size) {
    TextStyle st = style(size, 1.4f, true);
    float lw = quizWidth(s, st);
    bool hot = quiz_.hover == hit;
    quizText(s, st, x, y, 2000, hot ? theme_.ink : col);
    g_.fill(Rect{x, y + size * 1.48f, lw, 1}, hot ? theme_.rubric : alpha(col, 0.35f));
    quiz_.hits.push_back({Rect{x - 8, y - 8, lw + 16, size * 1.4f + 18}, hit});
    return lw;
}

float App::quizButton(const std::wstring& s, float x, float y, int hit, bool live) {
    const Theme& t = theme_;
    TextStyle st = style(16, 1.4f, true);
    Rect r{x, y, quizWidth(s, st) + 56, 46};
    bool hot = live && quiz_.hover == hit;
    g_.fillGeometry(g_.geometry(slab(r, 12)), live ? (hot ? mix(t.rubric, t.ink, 0.18f) : t.rubric) : t.rule);
    quizText(s, st, r.x + 28, r.y + 12, 600, live ? rgb(250, 244, 236) : t.faint);
    if (live) quiz_.hits.push_back({r, hit});
    return r.w;
}

void App::drawQuizChart(float x, float y, float w, float h) {
    const Theme& t = theme_;
    int day = quizDay();
    float grow = 1 - std::pow(1 - std::clamp(quiz_.chart.v, 0.0f, 1.0f), 3.0f);
    float gap = 18, bw = (w - gap * 7) / 66.0f, base = y + h;
    int group = 0;
    float bx = x, groupX = x;
    int shown = quiz_.hoverBook >= 0 ? quiz_.hoverBook : quiz_.scope == int(QuizScope::Book) ? quiz_.book : -1;
    for (int b = 0; b < 66; ++b) {
        float v = quizDeck_.edge(b, day) * grow;
        float tall = 5 + (h - 5) * v;
        bool picked = quiz_.scope == int(QuizScope::Book) && b == quiz_.book, hot = quiz_.hoverBook == b;
        float bladeW = std::max(3.0f, bw - 3);
        PathData shell;
        shell.begin(bx + 0.5f, base, false);
        shell.line(bx + 0.5f, y);
        shell.line(bx + bladeW - 0.5f, y + bladeW * 0.9f);
        shell.line(bx + bladeW - 0.5f, base);
        shell.end(false);
        g_.strokeGeometry(g_.geometry(shell), hot || picked ? t.faint : mix(t.rule, t.faint, 0.25f), 1.0f);
        PathData blade;
        blade.begin(bx, base, true);
        blade.line(bx, base - tall);
        blade.line(bx + bladeW, base - tall + std::min(tall - 1, bladeW * 0.9f));
        blade.line(bx + bladeW, base);
        blade.end(true);
        g_.fillGeometry(g_.geometry(blade), picked ? t.rubric : hot ? t.ink : v > 0.004f ? t.soft : mix(t.rule, t.faint, 0.35f));
        if (shelved(b)) quiz_.hits.push_back({Rect{bx, y - 6, bw, h + 12}, kHitBook + b});
        bx += bw;
        if (b + 1 == kGroupEnd[group]) {
            g_.fill(Rect{groupX, base + 5, bx - groupX - 3, 1}, t.rule);
            quizText(trw(kGroupName[group][0], kGroupName[group][1]), style(12.5f, 1.4f, true), groupX, base + 11, 400, t.faint);
            bx += gap;
            groupX = bx;
            ++group;
        }
    }
    TextStyle rs = style(14.5f, 1.4f, true);
    rs.right = true;
    if (shown >= 0) {
        std::wstring line = widen(bookName(shown, lang_)) + L"     " + trw("edge ", "skerpte ") + std::to_wstring(int(std::lround(quizDeck_.edge(shown, day) * 100))) + L"%     " + std::to_wstring(quizDeck_.answered(shown)) + trw(" answered", " beantwoord");
        quizText(line, rs, x + w - 700, y - 34, 700, t.soft);
    } else quizText(trw("Every blade is a book. It grows as you answer rightly and dulls when left alone.", "Elke lem is 'n boek. Dit groei soos jy reg antwoord en word stomp as dit bly lê."), rs, x + w - 700, y - 34, 700, t.faint);
}

void App::drawQuizHome(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    bool af = lang_ == Lang::Afrikaans;
    int day = quizDay();
    float w = std::min(1120.0f, W - 120), x = std::floor((W - w) * 0.5f);
    float grow = 1 - std::pow(1 - std::clamp(quiz_.chart.v, 0.0f, 1.0f), 3.0f);
    float chartH = H - top < 860 ? 104.0f : 150.0f;
    float lead = std::max(34.0f, (H - top - 658.0f - chartH) * 0.42f);
    float y = top + lead - quiz_.scroll, start = y;

    TextStyle big = style(128, 1.0f, true);
    std::wstring number = std::to_wstring(int(std::lround(quizEdge(int(QuizScope::Whole)) * 100 * grow)));
    quizText(number, big, x - 5, y - 26, 500, t.ink);
    float nw = quizWidth(number, big);
    quizText(L"%", style(34, 1.2f, true), x + nw + 6, y + 58, 80, t.faint);
    quizText(trw("edge across the Bible", "skerpte oor die Bybel"), style(13.5f, 1.4f, true), x, y + 112, 300, t.faint);

    float rx = x + std::max(300.0f, nw + 110), rw = x + w - rx;
    Span proverb;
    parseRef(lib_.canon, "Prov 27:17", proverb);
    int tr = lib_.findTranslation(af ? "AFR" : "KJV");
    std::wstring verse = proverb.valid() ? versePlain(tr >= 0 ? tr : 0, proverb.a) : std::wstring();
    float yy = y + 2;
    yy += quizText(verse, style(22, 1.4f), rx, yy, std::min({rw, 700.0f, W - 200.0f - rx}), t.ink) + 6;
    quizText(trw("Proverbs 27:17", "Spreuke 27:17"), style(13.5f, 1.4f, true), rx, yy, rw, t.faint);
    yy += 36;
    int due = quizDeck_.dueCount(day) + quizDeck_.memoDue(day);
    TextStyle fact = style(15.5f, 1.4f, true);
    std::wstring dueLine = due == 0 ? trw("Nothing is due today.", "Niks is vandag aan die beurt nie.") : due == 1 ? trw("1 question is due today.", "1 vraag is vandag aan die beurt.") : std::to_wstring(due) + trw(" questions are due today.", " vrae is vandag aan die beurt.");
    quizText(dueLine, fact, rx, yy, rw, due ? t.ink : t.soft);
    if (due) quizLink(trw("Sharpen what is due", "Slyp wat aan die beurt is"), rx + quizWidth(dueLine, fact) + 22, yy, kHitSharpen, t.rubric, 15.5f);
    yy += 27;
    std::wstring record;
    int streak = quizDeck_.streak(day);
    QuizDeck::Tally now = quizDeck_.onDay(day);
    if (streak > 1) record += std::to_wstring(streak) + trw(" days in a row. ", " dae na mekaar. ");
    if (now.answered) record += trw("Today ", "Vandag ") + std::to_wstring(now.right) + trw(" right of ", " reg uit ") + std::to_wstring(now.answered) + L". ";
    if (quizDeck_.waiting() || quizDeck_.mastered()) record += std::to_wstring(quizDeck_.waiting()) + trw(" still coming back, ", " kom nog terug, ") + std::to_wstring(quizDeck_.mastered()) + trw(" mastered.", " bemeester.");
    if (record.empty()) record = trw("What you miss comes back after 1, 3, 7, 16 and 35 days until you know it.", "Wat jy mis, kom terug na 1, 3, 7, 16 en 35 dae totdat jy dit ken.");
    quizText(record, fact, rx, yy, rw, t.soft);

    y += 214;
    drawQuizChart(x, y, w, chartH);
    y += chartH + 62;

    float colW = (w - 56) * 0.5f;
    std::vector<int> docs = quizDocs();
    for (int i = 0; i < int(QuizScope::Count); ++i) {
        float cx = x + (i / 5) * (colW + 56);
        Rect r{cx, y + (i % 5) * 48.0f, colW, 46};
        bool on = quiz_.scope == i, hot = quiz_.hover == kHitScope + i;
        if (hot) g_.fill(r, alpha(t.wash, 0.6f));
        if (on) g_.fillGeometry(g_.geometry(slab(Rect{r.x, r.y + 5, 5, r.h - 10}, 5)), t.rubric);
        std::wstring name = widen(kScopes[i][af ? 1 : 0]);
        if (i == int(QuizScope::Book)) name = widen(bookName(quiz_.book, lang_));
        if (i == int(QuizScope::Catechism) && quiz_.doc >= 0) name = widen(lib_.str(lib_.docs[quiz_.doc].title));
        quizText(cut(name, 34), style(22, 1.4f, true), cx + 22, r.y + 8, colW, on ? t.ink : t.soft);
        std::wstring detail;
        if (i == int(QuizScope::Debate)) detail = trw("live, with Claude", "regstreeks, met Claude");
        else if (i == int(QuizScope::Memory)) {
            int n = int(quizDeck_.memos().size());
            detail = n == 0 ? trw("none yet", "nog geen") : std::to_wstring(n) + (n == 1 ? trw(" verse, ", " vers, ") : trw(" verses, ", " verse, ")) + std::to_wstring(quizDeck_.memoDue(day)) + trw(" due", " aan die beurt");
        } else {
            int best = atoi(user_.get("quiz.top." + std::to_string(i), "0").c_str());
            detail = trw("edge ", "skerpte ") + std::to_wstring(int(std::lround(quizEdge(i) * 100))) + L"%";
            if (best) detail += L"     " + trw("best round ", "beste rondte ") + std::to_wstring(best) + L"%";
        }
        TextStyle ds = style(13.5f, 1.4f, true);
        ds.right = true;
        quizText(detail, ds, cx + colW - 330, r.y + 14, 320, on ? t.soft : t.faint);
        g_.fill(Rect{cx, r.b() + 0.5f, colW, 1}, t.rule);
        quiz_.hits.push_back({r, kHitScope + i});
    }
    y += 5 * 48.0f + 22;

    TextStyle about = style(15, 1.4f, true);
    if (quiz_.scope == int(QuizScope::Catechism)) {
        float lx = x;
        for (int d : docs) {
            std::wstring name = widen(lib_.str(lib_.docs[d].title));
            if (d == quiz_.doc) {
                quizText(name, about, lx, y, 600, t.ink);
                float nwid = quizWidth(name, about);
                g_.fill(Rect{lx, y + 23, nwid, 2}, t.rubric);
                lx += nwid + 26;
            } else lx += quizLink(name, lx, y, kHitDoc + d, t.faint) + 26;
        }
        if (quiz_.doc >= 0 && std::string(lib_.str(lib_.docs[quiz_.doc].title)).find("Heidelberg") != std::string::npos) {
            Today td = calendar_.day(Lectionary::LordsDay, today(), lang_);
            if (td.lordsDay > 0) {
                std::wstring label = trw("Only this week's Lord's Day, ", "Net hierdie week se Sondag, ") + std::to_wstring(td.lordsDay);
                quizLink(label, x, y + 34, kHitWeek, quiz_.week ? t.ink : t.faint);
                if (quiz_.week) g_.fill(Rect{x, y + 57, quizWidth(label, about), 2}, t.rubric);
                y += 34;
            }
        }
        if (docs.empty()) quizText(trw("No catechism is on your shelf. Settings, Church adds one.", "Geen kategismus is op jou rak nie. Instellings, Kerk voeg een by."), about, x, y, w, t.faint);
    } else if (quiz_.scope == int(QuizScope::Memory)) {
        ShiftGuard guard(lib_.canon);
        Span here = readingSpan();
        float lx = x;
        quizText(trw("You write the verse out from memory. It returns after 1, 3, 7, 16 and 35 days.", "Jy skryf die vers uit die geheue. Dit keer terug na 1, 3, 7, 16 en 35 dae."), about, lx, y, w, t.faint);
        y += 32;
        if (!quizDeck_.hasMemo(here) && here.b - here.a <= 11) lx += quizLink(trw("Add ", "Voeg ") + widen(formatSpan(lib_.canon, here, RefStyle::Full, lang_)) + trw("", " by"), lx, y, kHitMemoAdd, t.soft) + 28;
        quizLink(trw("See and add verses", "Sien en voeg verse by"), lx, y, kHitMemoOpen, t.soft);
    } else quizText(trw(kAbout[quiz_.scope][0], kAbout[quiz_.scope][1]), about, x, y, w, t.faint);
    y += 52;

    float lx = x;
    for (int n : {10, 20, 30}) {
        std::wstring s = std::to_wstring(n) + L" " + trw("questions", "vrae");
        TextStyle ls = style(15, 1.4f, true);
        float lw = quizWidth(s, ls);
        quizText(s, ls, lx, y + 12, 300, quiz_.length == n ? t.ink : quiz_.hover == kHitLength + n ? t.soft : t.faint);
        if (quiz_.length == n) g_.fill(Rect{lx, y + 36, lw, 2}, t.rubric);
        quiz_.hits.push_back({Rect{lx - 8, y, lw + 16, 46}, kHitLength + n});
        lx += lw + 28;
    }
    std::wstring go = quiz_.scope == int(QuizScope::Debate) ? trw("Set up the debate", "Stel die debat op") : trw("Sharpen", "Slyp");
    quizButton(go, x + w - quizWidth(go, style(16, 1.4f, true)) - 56, y, kHitStart, true);
    y += 60;
    quiz_.scroll = std::clamp(quiz_.scroll, 0.0f, std::max(0.0f, y - start + (start + quiz_.scroll - top) - (H - top)));
}

void App::drawQuizAsk(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    const Question& q = quiz_.questions[quiz_.at];
    bool placing = q.mode == QuizMode::Place;
    float w = placing ? std::min(1120.0f, W - 120) : std::min(780.0f, W - 96), x = std::floor((W - w) * 0.5f);
    float head = top + 40;
    Color good = themeMix_.v > 0.5f ? rgb(116, 178, 112) : rgb(46, 112, 50);
    float ease = 1 - std::pow(1 - std::clamp(quiz_.in.v, 0.0f, 1.0f), 3.0f);
    float graded = std::clamp(quiz_.grade.v, 0.0f, 1.0f);
    int total = int(quiz_.questions.size());
    bool wrong = quiz_.graded && !quiz_.lastRight;
    ShiftGuard guard(lib_.canon);

    float seg = (w - (total - 1) * 3.0f) / total;
    for (int i = 0; i < total; ++i) g_.fill(Rect{x + i * (seg + 3), head, seg, 3}, quiz_.outcome[i] == 1 ? good : quiz_.outcome[i] == 2 ? t.rubric : i == quiz_.at ? t.ink : t.rule);

    float bodyTop = head + 22, barY = H - 74;
    g_.pushClip(Rect{0, bodyTop, W, barY - 18 - bodyTop});
    float y = bodyTop + 16 - quiz_.scroll, start = y;
    float slide = (1 - ease) * 36;
    std::wstring kind = q.kind + L"     " + std::to_wstring(quiz_.at + 1) + trw(" of ", " van ") + std::to_wstring(total);
    quizText(kind, style(13.5f, 1.4f, true), x + slide, y, w, t.faint);
    y += 30;
    y += quizText(q.prompt, style(27, 1.35f), x + slide, y, w, t.ink) + 14;
    bool recallVerse = q.mode == QuizMode::Recall && verseRecall(q);
    bool argue = q.mode == QuizMode::Argue, longBox = recallVerse || argue;
    std::wstring quote = q.quote;
    if (quiz_.peek && !quiz_.graded) quote = firstAnswer(q.answer);
    if (!quote.empty()) {
        Layout l = quizRich(quote, style(19, 1.55f), w - 24);
        float h = g_.layoutHeight(l);
        g_.fill(Rect{x + slide, y + 5, 2, h - 10}, t.rubric);
        g_.text(l, x + 22 + slide, y, t.soft);
        y += h + 10;
        if (quiz_.peek && !quiz_.graded) y += quizText(trw("Read it. It is covered as soon as you start to write.", "Lees dit. Dit word bedek sodra jy begin skryf."), style(13.5f), x + slide, y, w, t.faint) + 6;
    }
    y += 8;

    bool hasMap = q.place >= 0 && q.place < atlas_.placeCount() && atlas_.ready() && (placing || q.mark);
    if (hasMap) {
        Rect area = placing ? Rect{x, y, w, std::max(200.0f, barY - 30 - y)} : Rect{x, y, w, std::clamp(H - 600.0f, 220.0f, 380.0f)};
        quizFit(area);
        drawQuizMap(area, quiz_.mcx, quiz_.mcy, quizScale(), 1.0f);
        g_.pushClip(area);
        const PlaceRec& p = atlas_.place(q.place);
        Point real = quizPoint(p.x, p.y);
        float km = quizScale() * 120.0f / 1000.0f, nice = 1;
        for (float n : {2.0f, 5.0f, 10.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f})
            if (n <= km) nice = n;
        float barW = nice * 1000.0f / quizScale();
        g_.fill(Rect{area.x + 13, area.b() - 39, std::max(barW, 54.0f) + 12, 30}, alpha(t.paper, 0.72f));
        g_.fill(Rect{area.x + 19, area.b() - 17, barW, 2}, t.ink);
        quizText(std::to_wstring(int(nice)) + L" km", style(12.5f, 1.4f, true), area.x + 19, area.b() - 37, 200, t.ink);
        auto plate = [&](const std::wstring& name, Point at, const Color& col) {
            TextStyle ns = style(15, 1.4f, true);
            float nwid = quizWidth(name, ns);
            float px = at.x + 14 + nwid + 10 > area.r() ? at.x - 22 - nwid : at.x + 14;
            g_.fill(Rect{px - 6, at.y - 12, nwid + 12, 25}, alpha(t.paper, 0.82f));
            quizText(name, ns, px, at.y - 11, 400, col);
        };
        if (q.mark) {
            g_.disc(real.x, real.y, 11, alpha(t.paper, 0.55f));
            g_.ring(real.x, real.y, 9, t.rubric, 2.0f);
            g_.disc(real.x, real.y, 3, t.rubric);
            if (quiz_.graded) plate(placeName(q.place), real, alpha(t.ink, graded));
        }
        if (placing && quiz_.pinSet) {
            Point pin = quizPoint(quiz_.pinX, quiz_.pinY);
            if (quiz_.graded) g_.line(pin.x, pin.y, pin.x + (real.x - pin.x) * graded, pin.y + (real.y - pin.y) * graded, t.ink, 1.3f);
            g_.disc(pin.x, pin.y, 10, alpha(t.paper, 0.5f));
            g_.line(pin.x - 13, pin.y, pin.x - 5, pin.y, t.rubric, 1.6f);
            g_.line(pin.x + 5, pin.y, pin.x + 13, pin.y, t.rubric, 1.6f);
            g_.line(pin.x, pin.y - 13, pin.x, pin.y - 5, t.rubric, 1.6f);
            g_.line(pin.x, pin.y + 5, pin.x, pin.y + 13, t.rubric, 1.6f);
            g_.ring(pin.x, pin.y, 5, t.rubric, 1.6f);
        }
        if (placing && quiz_.graded) {
            Color mark = quiz_.lastRight ? good : t.ink;
            g_.disc(real.x, real.y, 9 * graded, alpha(t.paper, 0.6f));
            g_.ring(real.x, real.y, 7 * graded, mark, 1.8f);
            g_.disc(real.x, real.y, 2.6f, mark);
            plate(placeName(q.place), real, alpha(t.ink, graded));
        }
        g_.popClip();
        g_.stroke(area, t.rule, 1);
        y = area.b() + 14;
    } else quiz_.mapFit = false;

    if (q.mode == QuizMode::Choice) {
        bool multi = q.multi || q.answers() > 1;
        if (multi) y += quizText(trw("Choose every right answer, then check.", "Kies elke regte antwoord en kyk dan na."), style(13.5f), x + slide, y, w, t.faint) + 8;
        for (size_t i = 0; i < q.options.size() && i < quiz_.picked.size(); ++i) {
            Layout l = quizRich(q.options[i], style(17.5f, 1.45f), w - 108);
            float h = std::max(52.0f, g_.layoutHeight(l) + 24);
            float own = std::clamp((quiz_.in.v - 0.07f * i) / std::max(0.1f, 1 - 0.07f * i), 0.0f, 1.0f);
            float dx = std::pow(1 - own, 3.0f) * 60;
            Rect r{x + dx, y, w, h};
            bool picked = quiz_.picked[i], right = q.correct[i];
            bool hot = !quiz_.graded && quiz_.hover == kHitOption + int(i);
            Color face = hot ? mix(t.raised, t.ink, 0.07f) : t.raised;
            if (picked && !quiz_.graded) face = mix(t.raised, t.rubric, 0.22f);
            if (quiz_.graded && right) face = mix(face, good, 0.24f * graded);
            else if (quiz_.graded && picked) face = mix(face, t.rubric, 0.28f * graded);
            g_.fillGeometry(g_.geometry(slab(r, 14)), face);
            Color edge = quiz_.graded ? (right ? good : picked ? t.rubric : t.rule) : (picked || hot ? t.rubric : t.rule);
            g_.fill(Rect{r.x, r.y, 4, r.h}, edge);
            Rect box{r.x + 22, r.y + r.h * 0.5f - 11, 22, 22};
            g_.stroke(box, picked ? t.ink : t.rule, 1.4f);
            if (picked) g_.fill(Rect{box.x + 5, box.y + 5, 12, 12}, t.ink);
            else quizText(std::to_wstring(i + 1), style(12, 1.4f, true), box.x + 7.5f, box.y + 2.5f, 20, t.faint);
            g_.text(l, r.x + 64, r.y + (r.h - g_.layoutHeight(l)) * 0.5f, quiz_.graded && !right && !picked ? t.faint : t.ink);
            if (quiz_.graded && (right || picked)) {
                float mx = r.r() - 30, my = r.y + r.h * 0.5f;
                if (right) {
                    g_.line(mx - 8, my, mx - 2, my + 6, alpha(good, graded), 2.5f);
                    g_.line(mx - 2, my + 6, mx + 9, my - 7, alpha(good, graded), 2.5f);
                } else {
                    g_.line(mx - 7, my - 7, mx + 7, my + 7, alpha(t.rubric, graded), 2.5f);
                    g_.line(mx + 7, my - 7, mx - 7, my + 7, alpha(t.rubric, graded), 2.5f);
                }
            }
            if (!quiz_.graded) quiz_.hits.push_back({r, kHitOption + int(i)});
            y += h + 8;
        }
    } else if (q.mode == QuizMode::Order) {
        y += quizText(trw("Click them in order. Click one again to take it back.", "Klik hulle in volgorde. Klik weer op een om dit terug te neem."), style(13.5f), x + slide, y, w, t.faint) + 8;
        int n = int(quiz_.deal.size());
        std::vector<Layout> layouts;
        float rowH = 52;
        for (int i = 0; i < n; ++i) {
            layouts.push_back(quizRich(q.options[i], style(17.5f, 1.45f), w - 108));
            rowH = std::max(rowH, g_.layoutHeight(layouts.back()) + 24);
        }
        std::vector<int> rows = quiz_.seq;
        for (int d : quiz_.deal)
            if (std::find(quiz_.seq.begin(), quiz_.seq.end(), d) == quiz_.seq.end()) rows.push_back(d);
        for (int row = n - 1; row >= 0; --row) {
            int i = rows[row];
            auto at = std::find(quiz_.seq.begin(), quiz_.seq.end(), i);
            bool picked = at != quiz_.seq.end();
            int place = picked ? int(at - quiz_.seq.begin()) : -1;
            bool right = quiz_.graded && place == i;
            float own = std::clamp((quiz_.in.v - 0.07f * row) / std::max(0.1f, 1 - 0.07f * row), 0.0f, 1.0f);
            Rect r{x + std::pow(1 - own, 3.0f) * 60, y + quiz_.slot[i].v * (rowH + 8), w, rowH};
            bool hot = !quiz_.graded && quiz_.hover == kHitOption + row;
            Color face = hot ? mix(t.raised, t.ink, 0.07f) : t.raised;
            if (picked && !quiz_.graded) face = mix(t.raised, t.rubric, 0.16f);
            if (quiz_.graded) face = mix(face, right ? good : t.rubric, (right ? 0.24f : 0.2f) * graded);
            g_.fillGeometry(g_.geometry(slab(r, 14)), face);
            g_.fill(Rect{r.x, r.y, 4, r.h}, quiz_.graded ? (right ? good : t.rubric) : picked || hot ? t.rubric : t.rule);
            Rect box{r.x + 22, r.y + r.h * 0.5f - 11, 22, 22};
            if (quiz_.graded) {
                quizText(std::to_wstring(i + 1), style(15, 1.4f, true), box.x + 6, box.y, 30, t.ink);
            } else if (picked) {
                g_.fill(box, t.ink);
                quizText(std::to_wstring(place + 1), style(13, 1.4f, true), box.x + 7, box.y + 2, 20, t.paper);
            } else g_.stroke(box, t.rule, 1.4f);
            g_.text(layouts[i], r.x + 64, r.y + (r.h - g_.layoutHeight(layouts[i])) * 0.5f, t.ink);
            if (quiz_.graded && place >= 0 && !right) {
                TextStyle ps = style(13, 1.4f, true);
                ps.right = true;
                quizText(trw("you put it ", "jy het dit ") + std::to_wstring(place + 1) + trw("", " gesit"), ps, r.r() - 180, r.y + r.h * 0.5f - 9, 160, alpha(t.faint, graded));
            }
        }
        if (!quiz_.graded)
            for (int row = 0; row < n; ++row) quiz_.hits.push_back({Rect{x, y + row * (rowH + 8), w, rowH}, kHitOption + row});
        y += n * (rowH + 8);
    } else if (q.mode == QuizMode::Recall || argue) {
        TextStyle es = style(longBox ? 19.0f : 22.0f, 1.55f);
        quiz_.edit.multiline = true;
        quiz_.edit.ensure(g_, es, w - 44);
        float h = std::max(argue && quiz_.shown ? 66.0f : longBox ? 124.0f : 66.0f, g_.layoutHeight(quiz_.edit.layout) + 36);
        Rect r{x + slide, y, w, h};
        g_.fillGeometry(g_.geometry(slab(r, 14)), t.raised);
        g_.fill(Rect{r.x, r.y, 4, r.h}, quiz_.graded ? (wrong ? t.rubric : good) : t.rubric);
        if (quiz_.edit.text.empty() && !quiz_.graded) quizText(argue ? trw("Write your reply here", "Skryf jou antwoord hier") : recallVerse ? trw("Write the verse here", "Skryf die vers hier") : trw("Write the answer here", "Skryf die antwoord hier"), es, r.x + 22, r.y + 18, w - 44, alpha(t.faint, 0.7f));
        quiz_.edit.draw(g_, r.x + 22, r.y + 18, t, !quiz_.graded && !quiz_.shown, time_);
        if (!quiz_.graded && !quiz_.shown) quiz_.hits.push_back({r, kHitEdit});
        y += h + 10;
        if (argue) {
            if (!quiz_.shown && !quiz_.graded) y += quizText(trw("Answer it as you would to the man who holds it. Enter shows the Reformed reply.", "Antwoord soos jy die man sou antwoord wat dit glo. Enter wys die Gereformeerde antwoord."), style(13.5f), x + slide, y, w, t.faint) + 6;
        } else if (!quiz_.graded && recallVerse) {
            std::wstring help = trw("Enter checks it. Tab gives the next word", "Enter kyk dit na. Tab gee die volgende woord");
            if (quiz_.hints) help += L",  " + std::to_wstring(quiz_.hints) + trw(" given so far", " tot dusver gegee");
            y += quizText(help + L".", style(13.5f), x + slide, y, w, t.faint) + 6;
        } else if (!quiz_.graded) y += quizText(trw("Enter checks it. Spelling counts, capitals do not.", "Enter kyk dit na. Spelling tel, hoofletters nie."), style(13.5f), x + slide, y, w, t.faint) + 6;
        if (argue && (quiz_.shown || quiz_.graded)) {
            y += 8;
            Layout rl = quizRich(q.answer, style(18, 1.55f), w - 24);
            float rh = g_.layoutHeight(rl);
            g_.fill(Rect{x, y + 5, 2, rh - 10}, good);
            g_.text(rl, x + 22, y, t.ink);
            y += rh + 14;
            if (!quiz_.graded) y += quizText(trw("Tick each point your reply made, then check. Two in three is enough.", "Merk elke punt wat jou antwoord gemaak het, en kyk dan na. Twee uit drie is genoeg."), style(13.5f), x, y, w, t.faint) + 8;
            for (size_t i = 0; i < q.options.size() && i < quiz_.picked.size(); ++i) {
                Layout l = quizRich(q.options[i], style(16.5f, 1.45f), w - 96);
                float ph = std::max(46.0f, g_.layoutHeight(l) + 20);
                Rect pr{x, y, w, ph};
                bool picked = quiz_.picked[i], hot = !quiz_.graded && quiz_.hover == kHitOption + int(i);
                Color face = hot ? mix(t.raised, t.ink, 0.07f) : t.raised;
                if (picked) face = mix(face, good, 0.2f);
                g_.fillGeometry(g_.geometry(slab(pr, 12)), face);
                g_.fill(Rect{pr.x, pr.y, 4, pr.h}, picked ? good : hot ? t.rubric : t.rule);
                Rect box{pr.x + 20, pr.y + pr.h * 0.5f - 10, 20, 20};
                g_.stroke(box, picked ? t.ink : t.rule, 1.4f);
                if (picked) g_.fill(Rect{box.x + 5, box.y + 5, 10, 10}, t.ink);
                else if (!quiz_.graded) quizText(std::to_wstring(i + 1), style(11.5f, 1.4f, true), box.x + 6.5f, box.y + 2.0f, 20, t.faint);
                g_.text(l, pr.x + 58, pr.y + (pr.h - g_.layoutHeight(l)) * 0.5f, picked || !quiz_.graded ? t.ink : t.soft);
                if (!quiz_.graded) quiz_.hits.push_back({pr, kHitOption + int(i)});
                y += ph + 6;
            }
        }
    }

    std::wstring verdict = wrong ? trw("Not so.", "Nie so nie.") : trw("Right.", "Reg.");
    std::wstring returns;
    if (quiz_.graded) {
        int step = q.topic == QuizTopic::Memory ? (quizDeck_.memo(q.ref) && !quiz_.practice ? quizDeck_.memo(q.ref)->step : -1) : quizDeck_.step(q);
        if (q.topic == QuizTopic::Memory && step >= 0 && quiz_.lastRight) {
            int days = quizDeck_.memo(q.ref)->due - quizDay();
            returns = days <= 1 ? trw("It comes back tomorrow.", "Dit kom more terug.") : trw("It comes back in ", "Dit kom oor ") + std::to_wstring(days) + trw(" days.", " dae terug.");
        } else if (step >= 0 && !quiz_.practice) {
            int days = QuizDeck::wait(step);
            returns = days == 0 ? trw("It comes back today.", "Dit kom vandag terug.") : days == 1 ? trw("It comes back tomorrow.", "Dit kom more terug.") : trw("It comes back in ", "Dit kom oor ") + std::to_wstring(days) + trw(" days.", " dae terug.");
        }
    }
    if (quiz_.graded && argue) {
        int made = 0, points = int(std::min(q.options.size(), quiz_.picked.size()));
        for (int i = 0; i < points; ++i) made += quiz_.picked[i] ? 1 : 0;
        verdict = std::to_wstring(made) + trw(" of ", " van ") + std::to_wstring(points) + trw(" points made.", " punte gemaak.");
    }
    if (quiz_.graded && !placing) {
        y += 10;
        if (!argue) y += quizText(verdict, style(20), x, y, w, alpha(wrong ? t.rubric : good, graded)) + 4;
        if (q.mode == QuizMode::Recall && recallVerse) {
            std::wstring answer = firstAnswer(q.answer);
            Layout l = quizRich(answer, style(18, 1.55f), w - 24);
            g_.setRoles(t);
            for (const RecallMark::Word& word : quiz_.recall.words)
                if (!word.hit) g_.tint(l, word.start, word.len, Role::Rubric);
            float h = g_.layoutHeight(l);
            g_.fill(Rect{x, y + 9, 2, h - 10}, alpha(t.rubric, graded));
            g_.text(l, x + 22, y + 4, alpha(t.soft, graded));
            y += h + 12;
            std::wstring count = std::to_wstring(quiz_.recall.right) + trw(" of ", " van ") + std::to_wstring(quiz_.recall.words.size()) + trw(" words", " woorde");
            if (quiz_.hints) count += L",  " + std::to_wstring(quiz_.hints) + trw(" of them given", " daarvan gegee");
            y += quizText(count + trw(". Nine in ten is enough.", ". Nege uit tien is genoeg."), style(14), x, y, w, alpha(t.faint, graded)) + 6;
        } else if (q.mode == QuizMode::Recall && wrong) y += quizText(trw("The answer is ", "Die antwoord is ") + firstAnswer(q.answer) + L".", style(17), x, y, w, alpha(t.ink, graded)) + 6;
        if (!returns.empty() && !argue) y += quizText(returns, style(14), x, y, w, alpha(t.faint, graded)) + 6;
        if (!q.note.empty()) y += quizText(q.note, style(15, 1.55f), x, y, w, alpha(t.soft, graded)) + 6;
    }
    float content = y - start + 30;
    quiz_.scroll = std::clamp(quiz_.scroll, 0.0f, std::max(0.0f, content - (barY - 18 - bodyTop)));
    g_.popClip();

    g_.fill(Rect{x, barY - 14, w, 1}, t.rule);
    bool ready = quiz_.graded;
    if (q.mode == QuizMode::Choice) ready = ready || std::count(quiz_.picked.begin(), quiz_.picked.end(), true) > 0;
    else if (q.mode == QuizMode::Order) ready = ready || quiz_.seq.size() == quiz_.deal.size();
    else if (q.mode == QuizMode::Recall || argue) ready = ready || quiz_.shown || quiz_.edit.text.find_first_not_of(L" \n") != std::wstring::npos;
    else ready = ready || quiz_.pinSet;
    std::wstring label = argue && !quiz_.shown && !quiz_.graded ? trw("Show the reply", "Wys die antwoord") : !quiz_.graded ? trw("Check", "Kyk na") : quiz_.at + 1 < total ? trw("Next question", "Volgende vraag") : trw("See how it went", "Sien hoe dit gegaan het");
    float bw = quizWidth(label, style(16, 1.4f, true)) + 56;
    quizButton(label, x + w - bw, barY, kHitCheck, ready);
    float lx = x;
    if (placing && quiz_.graded) {
        std::wstring line = verdict + L" " + std::to_wstring(int(std::lround(quiz_.km))) + trw(" km off.", " km daarvan af.");
        if (wrong) line += trw(" Within ", " Binne ") + std::to_wstring(int(quizFrame(atlas_.place(q.place).lon, atlas_.place(q.place).lat).tolerance)) + trw(" km counts.", " km tel.");
        line += L" " + returns;
        TextStyle vs = style(16, 1.4f, true);
        quizText(line, vs, lx, barY + 11, w, alpha(wrong ? t.rubric : good, graded));
        lx += quizWidth(line, vs) + 24;
    } else if (argue && quiz_.graded) {
        std::wstring line = verdict + L" " + returns;
        TextStyle vs = style(15.5f, 1.4f, true);
        quizText(line, vs, lx, barY + 12, w, alpha(wrong ? t.rubric : good, graded));
        lx += quizWidth(line, vs) + 24;
    } else if (placing) {
        quizText(quiz_.pinSet ? trw("Click again to move the mark. The wheel zooms and a drag moves the map.", "Klik weer om die merk te skuif. Die wiel zoem en sleep skuif die kaart.") : trw("Click where it lies. The wheel zooms and a drag moves the map.", "Klik waar dit lê. Die wiel zoem en sleep skuif die kaart."), style(14.5f, 1.4f, true), lx, barY + 13, w, t.faint);
    }
    if (quiz_.graded && q.ref.valid()) quizLink(trw("Read ", "Lees ") + widen(formatSpan(lib_.canon, q.ref, RefStyle::Full, lang_)), lx, barY + 12, kHitRead, t.soft);
    else if (!quiz_.graded && recallVerse) quizLink(trw("Give me the next word", "Gee my die volgende woord"), lx, barY + 12, kHitHint, t.soft);
}

void App::drawQuizDone(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    bool af = lang_ == Lang::Afrikaans;
    int day = quizDay();
    int total = int(quiz_.questions.size());
    float w = std::min(1120.0f, W - 120), x = std::floor((W - w) * 0.5f);
    float ease = 1 - std::pow(1 - std::clamp(quiz_.in.v, 0.0f, 1.0f), 3.0f);
    Color good = themeMix_.v > 0.5f ? rgb(116, 178, 112) : rgb(46, 112, 50);
    ShiftGuard guard(lib_.canon);
    float y = top + std::max(60.0f, H * 0.09f);
    std::wstring subject = quiz_.dueRound ? trw("What was due", "Wat aan die beurt was") : quiz_.practice ? trw("Practice, nothing is rescheduled", "Oefening, niks word herskeduleer nie") : widen(kScopes[quiz_.scope][af ? 1 : 0]);
    if (!quiz_.dueRound && !quiz_.practice && quiz_.scope == int(QuizScope::Book)) subject = widen(bookName(quiz_.book, lang_));
    quizText(subject, style(15, 1.4f, true), x, y, w, t.faint);
    TextStyle big = style(128, 1.0f, true);
    std::wstring score = std::to_wstring(int(std::lround(quiz_.score * ease)));
    quizText(score, big, x - 5, y + 20, 500, t.ink);
    quizText(trw("of ", "uit ") + std::to_wstring(total), style(30, 1.2f, true), x + quizWidth(score, big) + 16, y + 110, 300, t.faint);
    float leftW = 420;
    float ly = y + 190;
    g_.fill(Rect{x, ly, leftW, 2}, t.rule);
    g_.fillGeometry(g_.geometry(slab(Rect{x, ly - 1, std::max(6.0f, leftW * ease * quiz_.score / total), 5}, 4)), t.rubric);
    ly += 30;
    float lx = x + quizButton(trw("Another round", "Nog 'n rondte"), x, ly, kHitAgain, true) + 24;
    if (!quiz_.missed.empty()) lx += quizLink(trw("Retry the missed", "Probeer die foutes weer"), lx, ly + 12, kHitMissed, t.soft) + 26;
    quizLink(trw("Subjects", "Onderwerpe"), lx, ly + 12, kHitHome, t.soft);
    ly += 78;

    float rx = x + 520, rw = w - 520, ry = y + 2;
    TextStyle row = style(16, 1.4f, true), rowR = row;
    rowR.right = true;
    for (int k = 0; k < int(QuizTopic::Count); ++k) {
        if (!quiz_.asked[k]) continue;
        quizText(trw(kTopics[k][0], kTopics[k][1]), row, rx, ry, 260, t.soft);
        quizText(std::to_wstring(quiz_.got[k]) + trw(" of ", " van ") + std::to_wstring(quiz_.asked[k]), rowR, rx + rw - 200, ry, 200, t.ink);
        float track = rw - 380;
        g_.fill(Rect{rx + 250, ry + 12, track, 1}, t.rule);
        g_.fill(Rect{rx + 250, ry + 10, track * ease * quiz_.got[k] / float(quiz_.asked[k]), 5}, quiz_.got[k] == quiz_.asked[k] ? good : t.soft);
        ry += 32;
    }
    ry += 14;
    std::vector<std::pair<float, int>> moved;
    for (const auto& [book, before] : quiz_.edgeBefore) moved.push_back({std::fabs(quizDeck_.edge(book, day) - before), book});
    std::sort(moved.rbegin(), moved.rend());
    for (size_t k = 0; k < moved.size() && k < 4; ++k) {
        int book = moved[k].second;
        int was = int(std::lround(quiz_.edgeBefore[book] * 100)), now = int(std::lround(quizDeck_.edge(book, day) * 100));
        quizText(widen(bookName(book, lang_)), row, rx, ry, 260, t.soft);
        quizText(trw("edge ", "skerpte ") + std::to_wstring(was) + L"%" + trw(" to ", " na ") + std::to_wstring(now) + L"%", rowR, rx + rw - 300, ry, 300, now > was ? good : now < was ? t.rubric : t.faint);
        ry += 32;
    }
    if (!quiz_.practice) {
        std::map<int, int> waits;
        for (int i = 0; i < total; ++i) {
            const Question& q = quiz_.questions[i];
            if (q.topic == QuizTopic::Memory) {
                if (const QuizDeck::Memo* m = quizDeck_.memo(q.ref)) waits[std::max(0, m->due - day)]++;
            } else if (quizDeck_.step(q) >= 0) waits[QuizDeck::wait(quizDeck_.step(q))]++;
        }
        std::wstring line;
        for (const auto& [days, n] : waits) {
            line += std::to_wstring(n) + (n == 1 ? trw(" comes back ", " kom ") : trw(" come back ", " kom "));
            line += days == 0 ? trw("today. ", "vandag terug. ") : days == 1 ? trw("tomorrow. ", "more terug. ") : trw("in ", "oor ") + std::to_wstring(days) + trw(" days. ", " dae terug. ");
        }
        if (!line.empty()) ry += quizText(line, style(15, 1.5f), rx, ry + 10, rw, t.faint) + 10;
    }

    y = std::max(ly, ry + 24);
    if (quiz_.missed.empty()) return;
    quizText(trw("To read again", "Om weer te lees"), style(15, 1.4f, true), x, y, w, t.faint);
    y += 34;
    g_.fill(Rect{x, y - 6, w, 1}, t.rule);
    g_.pushClip(Rect{0, y, W, H - y - 16});
    float ry2 = y - quiz_.scroll, start = ry2;
    for (int i : quiz_.missed) {
        const Question& q = quiz_.questions[i];
        std::wstring where = q.ref.valid() ? widen(formatSpan(lib_.canon, q.ref, RefStyle::Full, lang_)) : q.kind;
        std::wstring answer;
        if (q.mode == QuizMode::Choice) {
            for (size_t k = 0; k < q.options.size(); ++k)
                if (q.correct[k]) answer += (answer.empty() ? L"" : L"; ") + cut(q.options[k], 80);
        } else if (q.mode == QuizMode::Order) answer = trw("First ", "Eerste ") + cut(q.options[0], 70);
        else if (q.mode == QuizMode::Recall || q.mode == QuizMode::Argue) answer = cut(q.mode == QuizMode::Argue ? q.answer : firstAnswer(q.answer), 110);
        else answer = placeName(q.place);
        float mid = (w - 210) * 0.5f;
        Layout l = quizRich(q.prompt, style(16, 1.45f), mid - 30);
        Layout al = quizRich(answer, style(16, 1.45f), mid);
        float h = std::max({40.0f, g_.layoutHeight(l) + 16, g_.layoutHeight(al) + 16});
        if (quiz_.hover == kHitReview + i) g_.fill(Rect{x - 10, ry2, w + 20, h}, t.wash);
        quizText(cut(where, 26), style(14, 1.4f, true), x, ry2 + 10, 200, t.rubric);
        g_.text(l, x + 210, ry2 + 8, t.soft);
        g_.text(al, x + 210 + mid, ry2 + 8, t.ink);
        if (q.ref.valid() && ry2 >= y - 4) quiz_.hits.push_back({Rect{x - 10, ry2, w + 20, h}, kHitReview + i});
        ry2 += h + 4;
    }
    quiz_.scroll = std::clamp(quiz_.scroll, 0.0f, std::max(0.0f, ry2 - start - (H - y - 16)));
    g_.popClip();
}

void App::drawQuizMemo(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    int day = quizDay();
    float w = std::min(860.0f, W - 96), x = std::floor((W - w) * 0.5f);
    ShiftGuard guard(lib_.canon);
    float y = top + std::max(60.0f, H * 0.08f);
    quizText(trw("Memory verses", "Geheueverse"), style(40, 1.2f, true), x, y, w, t.ink);
    y += 62;
    y += quizText(trw("Write a verse out from memory and it returns after 1, 3, 7, 16 and 35 days. Miss it and it starts again.", "Skryf 'n vers uit die geheue en dit keer terug na 1, 3, 7, 16 en 35 dae. Mis dit en dit begin weer."), style(15.5f, 1.5f), x, y, w, t.soft) + 22;
    Rect field{x, y, w, 52};
    g_.fillGeometry(g_.geometry(slab(field, 14)), t.raised);
    g_.fill(Rect{field.x, field.y, 4, field.h}, t.rubric);
    TextStyle fs = style(18, 1.4f, true);
    quiz_.memoEdit.ensure(g_, fs, w - 44);
    if (quiz_.memoEdit.text.empty()) quizText(trw("Type a reference, such as Rom 8:28, and press Enter", "Tik 'n verwysing, soos Rom 8:28, en druk Enter"), fs, x + 22, y + 13, w - 44, alpha(t.faint, 0.7f));
    quiz_.memoEdit.draw(g_, x + 22, y + 13, t, true, time_);
    quiz_.hits.push_back({field, kHitMemoField});
    y += 76;
    const std::vector<QuizDeck::Memo>& memos = quizDeck_.memos();
    float listBottom = H - 96;
    g_.pushClip(Rect{0, y, W, listBottom - y});
    float ry = y - quiz_.scroll, start = ry;
    for (size_t i = 0; i < memos.size(); ++i) {
        const QuizDeck::Memo& m = memos[i];
        Rect r{x, ry, w, 46};
        bool hot = quiz_.hover == kHitRemove + int(i);
        quizText(widen(formatSpan(lib_.canon, m.ref, RefStyle::Full, lang_)), style(16, 1.4f, true), x, ry + 11, 230, t.rubric);
        quizText(cut(spanText(m.ref), 46), style(16, 1.4f, true), x + 240, ry + 11, w - 520, t.soft);
        int days = m.due - day;
        std::wstring state = m.kept == 0 && m.misses == 0 ? trw("new", "nuut") : days <= 0 ? trw("due today", "vandag aan die beurt") : days == 1 ? trw("returns tomorrow", "keer more terug") : trw("returns in ", "keer oor ") + std::to_wstring(days) + trw(" days", " dae terug");
        TextStyle ss = style(14, 1.4f, true);
        ss.right = true;
        quizText(state, ss, x + w - 300, ry + 13, 190, days <= 0 ? t.ink : t.faint);
        for (int k = 0; k < QuizDeck::kSteps; ++k) g_.fill(Rect{x + w - 300 + 200 + k * 9.0f, ry + 17, 6, 12}, k < m.step ? t.soft : t.rule);
        TextStyle xs = style(14, 1.4f, true);
        float rwid = quizWidth(trw("Remove", "Verwyder"), xs);
        quizText(trw("Remove", "Verwyder"), xs, x + w - rwid, ry + 13, 200, hot ? t.rubric : t.faint);
        if (ry >= y - 4 && ry < listBottom - 30) quiz_.hits.push_back({Rect{x + w - rwid - 8, ry + 4, rwid + 16, 38}, kHitRemove + int(i)});
        g_.fill(Rect{x, r.b() + 0.5f, w, 1}, t.rule);
        ry += 48;
    }
    if (memos.empty()) quizText(trw("None yet. In the reader, Ctrl J adds the verse you have selected.", "Nog geen. In die leser voeg Ctrl J die vers by wat jy gekies het."), style(16), x, ry + 8, w, t.faint);
    quiz_.scroll = std::clamp(quiz_.scroll, 0.0f, std::max(0.0f, ry - start - (listBottom - y)));
    g_.popClip();
    float by = H - 74;
    g_.fill(Rect{x, by - 14, w, 1}, t.rule);
    quizLink(trw("Subjects", "Onderwerpe"), x, by + 12, kHitHome, t.soft);
    std::wstring go = trw("Write them out", "Skryf hulle uit");
    quizButton(go, x + w - quizWidth(go, style(16, 1.4f, true)) - 56, by, kHitMemoStart, !memos.empty());
}

void App::drawQuiz() {
    float a = std::clamp(quiz_.t.v, 0.0f, 1.0f);
    if (a < 0.005f) return;
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    float top = prefs_.classic && ownTitle_ ? 22.0f : 0.0f;
    quiz_.hits.clear();
    g_.fill(Rect{0, top, W, H - top}, alpha(t.paper, a));
    g_.pushOpacity(a, Rect{0, top, W, H - top});
    if (quiz_.stage == kAsk && quiz_.at < int(quiz_.questions.size())) drawQuizAsk(top);
    else if (quiz_.stage == kDone && !quiz_.questions.empty()) drawQuizDone(top);
    else if (quiz_.stage == kMemo) drawQuizMemo(top);
    else if (quiz_.stage == kStageDebateSetup) drawDebateSetup(top);
    else if (quiz_.stage == kStageDebate) drawDebate(top);
    else drawQuizHome(top);
    std::wstring close = quiz_.stage == kHome ? trw("Close   Esc", "Maak toe   Esc") : trw("Subjects   Esc", "Onderwerpe   Esc");
    TextStyle cs = style(15, 1.4f, true);
    float cw = quizWidth(close, cs);
    float cap = capWidth();
    float cx = W - (cap > 0 ? cap + 20 : 48) - cw, cy = cap > 0 ? 18 : top + 32;
    quizText(close, cs, cx, cy, 400, quiz_.hover == kHitClose ? t.ink : t.faint);
    quiz_.hits.push_back({Rect{cx - 8, cy - 10, cw + 16, 40}, kHitClose});
    g_.popOpacity();
}

}
