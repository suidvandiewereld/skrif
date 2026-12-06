#pragma once
#include "canon.h"
#include <map>
#include <string>
#include <vector>

namespace skrif {

enum class LineKind { Blank, Title, Heading, Sub, Body, Define, Example, Objection, Reply, Question, Answer, Bullet, Number, Premise, Conclusion, Quote, Cont };

struct NoteLine {
    LineKind kind = LineKind::Body;
    int lead = 0;
    int depth = 0;
    int head = 0;
    int owner = -1;
    std::wstring marker;
};

std::vector<NoteLine> parseNote(const std::vector<std::wstring>& lines);

enum class LogicForm { None, ModusPonens, ModusTollens, Hypothetical, Disjunctive, Affirming, Denying };

struct Verdict {
    bool checked = false, valid = false;
    LogicForm form = LogicForm::None;
    std::vector<std::pair<wchar_t, bool>> counter;
};

Verdict checkArgument(const std::vector<std::wstring>& premises, const std::wstring& conclusion);
bool isFormula(const std::wstring& text);
bool logicSymbol(std::wstring& text, int& caret);

struct Note {
    std::wstring file;
    std::vector<std::wstring> lines;
    std::vector<NoteLine> parsed;
    bool dirty = false;
    std::wstring title() const;
};

struct Term {
    std::wstring name, key, body, example;
    int note = -1, line = -1;
    bool question = false;
};

struct Cite {
    Span span;
    int note = -1, line = -1;
    uint32_t start = 0, len = 0;
    bool alone = false;
};

struct NoteLink {
    std::wstring target;
    int note = -1, line = -1;
    uint32_t start = 0, len = 0;
};

class Notebook {
public:
    void open(const std::wstring& dir, const Canon& canon);
    int count() const { return int(notes_.size()); }
    Note& note(int i) { return notes_[i]; }
    const Note& note(int i) const { return notes_[i]; }
    int find(const std::wstring& title) const;
    int create(const std::wstring& title);
    bool remove(int i);
    void changed(int i);
    void save();
    bool unsaved() const;

    const std::vector<Term>& terms() const { return terms_; }
    const std::vector<Cite>& cites() const { return cites_; }
    const std::vector<NoteLink>& links() const { return links_; }
    int termAt(int note, int line) const;
    int termNamed(const std::wstring& key) const;
    int sameWording(int term) const;
    int otherDefinition(int term) const;
    std::vector<const Cite*> citing(int vid) const;
    bool cited(int vid) const { return vid >= 0 && vid < int(citedMask_.size()) && citedMask_[vid]; }
    std::vector<int> linkedFrom(int note) const;
    Verdict verdict(int note, int line) const;

    std::vector<int> due(int day) const;
    int dueCount(int day) const { return int(due(day).size()); }
    int step(const Term& t) const;
    int dueDay(const Term& t) const;
    void answer(const Term& t, bool right, int day);

    static std::wstring keyOf(const std::wstring& name);
    static std::wstring tidy(const std::wstring& name);

private:
    struct Sched {
        int step = 0, due = 0;
    };
    void index();
    void loadReview();
    void saveReview() const;
    std::wstring fileFor(int i) const;

    std::wstring dir_;
    const Canon* canon_ = nullptr;
    std::vector<Note> notes_;
    std::vector<Term> terms_;
    std::vector<Cite> cites_;
    std::vector<NoteLink> links_;
    std::vector<uint8_t> citedMask_;
    std::map<std::wstring, Sched> review_;
};

}
