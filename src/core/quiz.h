#pragma once
#include "atlas.h"
#include "intros.h"
#include "library.h"
#include "parallels.h"
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace skrif {

enum class QuizScope { Whole, Old, New, Book, Tongues, Land, Catechism, Objections, Memory, Debate, Count };
enum class QuizMode { Choice, Order, Recall, Place, Argue };
enum class QuizTopic { Text, Knowledge, Tongues, Land, Doctrine, Memory, Objection, Count };

struct Question {
    QuizMode mode = QuizMode::Choice;
    QuizTopic topic = QuizTopic::Text;
    std::wstring kind, prompt, quote, note, answer;
    std::vector<std::wstring> options;
    std::vector<bool> correct;
    Span ref;
    int place = -1;
    bool multi = false, mark = false;
    int answers() const {
        int n = 0;
        for (bool c : correct) n += c ? 1 : 0;
        return n;
    }
    bool sound() const;
};

struct Objection {
    struct Bad {
        std::wstring text, why;
    };
    std::wstring title, against, standard, objection, strong, reply;
    std::vector<std::wstring> weak, points;
    std::vector<Bad> bad;
    std::vector<Span> texts;
};

struct QuizRoute {
    std::wstring title;
    std::vector<std::wstring> stops;
    Span range;
};

struct QuizSources {
    const Library* lib = nullptr;
    const Atlas* atlas = nullptr;
    const Parallels* parallels = nullptr;
    const Intros* intros = nullptr;
    std::vector<QuizRoute> routes;
    std::function<std::wstring(int)> verse;
    std::function<bool(int)> shelved;
    Lang lang = Lang::English;
    float level = 0;
    int doc = -1, firstQ = 0, lastQ = 0, translation = 0;
};

struct RecallMark {
    struct Word {
        uint32_t start = 0, len = 0;
        bool hit = false;
    };
    std::vector<Word> words;
    int right = 0, typed = 0;
    float score = 0;
};

RecallMark markRecall(const std::wstring& answer, const std::wstring& typed);
bool shortAnswerRight(const std::wstring& answer, const std::wstring& typed);
std::wstring firstAnswer(const std::wstring& answer);
std::wstring nextWord(const std::wstring& answer, const std::wstring& typed);

struct MapFrame {
    double lon0 = 0, lat0 = 0, lon1 = 0, lat1 = 0;
    float tolerance = 0;
};

MapFrame quizFrame(double lon, double lat);

class QuizBank {
public:
    void load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems = nullptr);
    std::vector<Question> make(const QuizSources& src, QuizScope scope, int book, int count, std::mt19937& rng) const;
    int size() const { return int(written_.size()); }
    int writtenFor(int book, const Canon& canon) const;
    void loadKeys(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems = nullptr);
    const std::vector<Span>& keys() const { return keys_; }
    void loadObjections(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems = nullptr);
    const std::vector<Objection>& objections() const { return objections_; }

private:
    std::vector<Question> written_;
    std::vector<Span> keys_;
    std::vector<Objection> objections_;
};

class QuizDeck {
public:
    static constexpr int kSteps = 5;
    struct Card {
        Question q;
        int step = 0, due = 0;
    };
    struct Edge {
        float sharp = 0;
        int answered = 0, last = -1;
    };
    struct Memo {
        Span ref;
        int step = 0, due = 0, added = 0, misses = 0, kept = 0;
    };
    struct Tally {
        int answered = 0, right = 0;
    };
    void load(const std::wstring& path);
    void save() const;
    void answer(const Question& q, int book, bool right, int day);
    std::vector<Question> due(int day, int limit) const;
    int dueCount(int day) const;
    int dueOn(int day) const;
    int waiting() const { return int(cards_.size()); }
    int mastered() const { return mastered_; }
    int step(const Question& q) const;
    float edge(int book, int day) const;
    int answered(int book) const { return book >= 0 && book < kBooks ? edges_[book].answered : 0; }
    int touched() const;
    int streak(int day) const;
    Tally onDay(int day) const;
    Tally topic(QuizTopic t) const { return topics_[int(t)]; }
    int total() const;

    const std::vector<Memo>& memos() const { return memos_; }
    bool hasMemo(Span ref) const;
    void addMemo(Span ref, int day);
    void removeMemo(Span ref);
    void answerMemo(Span ref, bool right, int day);
    const Memo* memo(Span ref) const;
    int memoDue(int day) const;
    static int wait(int step);

private:
    static std::wstring key(const Question& q) { return q.prompt + L"|" + q.quote; }
    void tally(QuizTopic t, bool right, int day);
    std::wstring path_;
    std::map<std::wstring, Card> cards_;
    std::vector<Memo> memos_;
    std::map<int, Tally> days_;
    Tally topics_[int(QuizTopic::Count)];
    Edge edges_[kBooks];
    int mastered_ = 0;
};

}
