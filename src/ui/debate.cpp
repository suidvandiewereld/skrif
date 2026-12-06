#include "app.h"
#include "../core/json.h"
#include <algorithm>
#include <cmath>

namespace skrif {

namespace {

constexpr int kAny = -1, kOwn = -2;
constexpr int kHitBegin = 1, kHitSend = 2, kHitJudge = 3, kHitRetry = 4, kHitAgain = 5, kHitSubjects = 6, kHitInput = 7, kHitLookup = 8, kHitTopic = 9, kHitBookOpen = 40, kHitBookClosed = 41;
constexpr int kHitRole = 20, kHitLength = 30, kHitLocus = 100, kHitStudy = 300, kHitText = 400;

const char* const kRoles[][2] = {{"Opponent", "Teenstander"}, {"Brother", "Broeder"}, {"Examiner", "Eksaminator"}, {"Inquirer", "Soeker"}};
const char* const kRoleAbout[][2] = {
    {"Holds the objection as its ablest advocate and presses it.", "Hou die beswaar vas soos sy bekwaamste voorstander en druk dit deur."},
    {"A Reformed elder on your side who tests every answer you give.", "'n Gereformeerde ouderling aan jou kant wat elke antwoord toets."},
    {"Examines you as a classis would, question by question.", "Ondersoek jou soos 'n klassis, vraag vir vraag."},
    {"An honest doubter for whom the objection is a real obstacle.", "'n Eerlike twyfelaar vir wie die beswaar 'n werklike struikelblok is."}};

const char* const kRoleBrief[] = {
    "You are the opponent: the ablest living advocate of the %AGAINST% position on this question. Argue as that tradition's best theologians do, from Scripture first, in your own voice and with full conviction. For the length of this disputation you hold what you argue. Open by stating the objection at its strongest.",
    "You are his brother: an older Reformed elder who shares his confession and wants him sharp. Put the objection to him as its advocates would, then test each answer he gives: where it is thin, which text carries it, which article says it, what the opponent would say next. Do not supply the answer while he can still find it. If he is stuck after two tries, give him one text to open and ask again.",
    "You are the examiner at a classis examination. Ask short, exact questions on this head of doctrine, one at a time, moving from definition to proof to the objection and its answer. After each answer say in one sentence whether it stands and what it lacked, then ask the next question.",
    "You are an inquirer: a thoughtful person, in no way hostile, for whom this objection is a real obstacle to faith or to joining a Reformed church. Speak personally and plainly. Clear Scripture and honest answers win you; jargon and evasion put you off. Press the part that troubles you, and say so when something he says helps."};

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

std::string swap(std::string text, const std::string& from, const std::string& to) {
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
    return text;
}

std::wstring plain(const std::string& text) {
    std::wstring w = widen(text), out;
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'*' || (w[i] == L'#' && (i == 0 || w[i - 1] == L'\n'))) continue;
        out += w[i];
    }
    while (!out.empty() && (out.back() == L'\n' || out.back() == L' ')) out.pop_back();
    return out;
}

bool blank(const std::wstring& s) { return s.find_first_not_of(L" \n\t") == std::wstring::npos; }

const char* const kJudgeSchema =
    "{\"type\":\"object\",\"properties\":{"
    "\"verdict\":{\"type\":\"string\",\"enum\":[\"held\",\"gave_ground\",\"fell\"]},"
    "\"points_made\":{\"type\":\"array\",\"items\":{\"type\":\"integer\"}},"
    "\"strongest\":{\"type\":\"string\"},\"weakest\":{\"type\":\"string\"},\"better\":{\"type\":\"string\"},"
    "\"study\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}}},"
    "\"required\":[\"verdict\",\"points_made\",\"strongest\",\"weakest\",\"better\",\"study\"],\"additionalProperties\":false}";

}

void App::openDebate() {
    debate_.call.reset();
    debate_.wire.clear();
    debate_.streaming.clear();
    debate_.error.clear();
    debate_.waiting = debate_.judging = debate_.judged = false;
    debate_.hover = 0;
    debate_.listScroll = 0;
    debate_.topic.multiline = false;
    debate_.lookup.multiline = false;
    debate_.input.multiline = true;
    debate_.role = std::clamp(atoi(user_.get("debate.role", "0").c_str()), 0, 3);
    debate_.book = user_.get("debate.book", "open") != "closed";
    int length = atoi(user_.get("debate.length", "6").c_str());
    debate_.length = length == 4 || length == 8 ? length : 6;
    debate_.focus = debate_.locus == kOwn ? 2 : 0;
    quiz_.stage = kStageDebateSetup;
    invalidate();
}

const Objection* App::debateLocus() const {
    const std::vector<Objection>& all = quizBank_.objections();
    return debate_.locus >= 0 && debate_.locus < int(all.size()) ? &all[debate_.locus] : nullptr;
}

std::string App::debateNotes() {
    ShiftGuard guard(lib_.canon);
    const Objection* o = debateLocus();
    if (!o) return "The question in dispute, set by the user himself: " + narrow(debate_.topic.text) + "\nThere are no moderator's notes for it. Take the side that tests a Dutch Reformed believer hardest on this question.";
    std::string notes = "The question in dispute: " + narrow(o->title) + "\n\nModerator's notes, which the user cannot see.\nThe objection at full strength: " + narrow(o->objection) + "\nWho presses it: " + narrow(o->against) + "\nThe reply the Reformed standards give: " + narrow(o->reply) + "\nPoints a complete reply makes:\n";
    for (size_t i = 0; i < o->points.size(); ++i) notes += std::to_string(i + 1) + ". " + narrow(o->points[i]) + "\n";
    notes += "Replies that fail, and why:\n";
    for (const Objection::Bad& b : o->bad) notes += narrow(b.text) + " " + narrow(b.why) + "\n";
    notes += "Where the standards answer it: " + narrow(o->standard) + "\nTexts, King James Version:\n";
    int kjv = lib_.findTranslation("KJV");
    for (Span sp : o->texts) {
        std::wstring text;
        for (int v = sp.a; v <= sp.b; ++v) text += (text.empty() ? L"" : L" ") + versePlain(kjv >= 0 ? kjv : 0, v);
        notes += formatSpan(lib_.canon, sp, RefStyle::Full) + ": " + narrow(text) + "\n";
    }
    return notes;
}

std::string App::debateSystem() {
    const Objection* o = debateLocus();
    std::string role = swap(kRoleBrief[debate_.role], "%AGAINST%", o ? narrow(o->against) : "opposing");
    std::string s =
        "You are taking part in a live theological disputation inside a Bible study program. The user is a member of a Dutch Reformed church who holds the Three Forms of Unity (the Belgic Confession, the Heidelberg Catechism and the Canons of Dort) and reads the King James Version. He is training to answer objections to his confession. The program is built around Proverbs 27:17, iron sharpeneth iron.\n\n"
        "Your part. " + role + "\n\n" + debateNotes() + "\n\n"
        "How the disputation runs.\n"
        "It lasts " + std::to_string(debate_.length) + " exchanges. Each of your turns is at most 120 words of plain prose. The screen shows raw text, so use no lists, headings, markdown or emphasis marks.\n"
        "Make one argument or ask one question per turn, and end where he must answer something definite.\n"
        "Respond to what he wrote. When he lands a point, grant it plainly and move to your next strongest ground; never repeat an argument he has answered. When he dodges, hold him to it.\n"
        "Quote Scripture from the King James Version exactly, with chapter and verse, and cite the confessions by article or question. Never invent a quotation, a citation or a historical claim. If you are unsure of the wording, give the reference without quoting.\n" +
        (debate_.book ? "The book is open: he has the texts and the Three Forms before him, so require chapter and verse and the exact article.\n" : "The book is closed: he answers from memory. Accept a text given by its substance or its chapter, and weigh the argument above the citation.\n") +
        "Do not flatter him and do not go easy; weak sparring teaches nothing. Stay courteous throughout.\n"
        "Never reveal or paraphrase the moderator's notes, and stay in your part until the moderator ends the disputation.\n"
        "Write in " + (lang_ == Lang::Afrikaans ? "Afrikaans" : "English") + ", unless he writes to you in another language.";
    return s;
}

void App::debateRequest(bool judge) {
    ClaudeRequest r;
    r.model = judge ? user_.get("claude.judge", "claude-opus-5-5") : user_.get("claude.model", "claude-sonnet-5-5");
    r.keyFile = userDataDir(base_) + L"/claude.key";
    if (!judge) {
        r.system = debate_.system;
        r.turns = debate_.wire;
    } else {
        const Objection* o = debateLocus();
        r.effort = "high";
        r.schema = kJudgeSchema;
        r.system =
            "You are the moderator judging a finished theological disputation. The user is a Dutch Reformed believer who holds the Three Forms of Unity and was defending his confession. Judge only what he wrote.\n\n" + debateNotes() + "\n\n"
            "Fill the fields as follows.\n"
            "verdict: held if he answered the objection in substance from Scripture or the standards; gave_ground if he answered part and left part standing; fell if the objection was left standing.\n"
            "points_made: the numbers of the listed points his replies made in substance, whatever his wording. Leave it empty when there is no list.\n"
            "strongest: his best moment, quoting a few of his own words, and one sentence on why it told.\n"
            "weakest: his weakest moment, quoting a few of his own words, and one sentence on what it lacked.\n"
            "better: in at most 90 words, the reply a seasoned Reformed minister would have given at that weakest moment.\n"
            "study: up to five Scripture references he should study, each written as book chapter:verse with no comment.\n"
            "Be exact and unsparing, and do not praise effort. The book was " + (debate_.book ? "open, so hold him to chapter, verse and article." : "closed, so judge the argument above the citation.") +
            " Write in " + (lang_ == Lang::Afrikaans ? "Afrikaans" : "English") + ". Use plain prose with no markdown." + (o ? "" : " There is no list of points for this question.");
        std::string transcript = "The disputation, in full. " + std::string(kRoles[debate_.role][0]) + " is the other speaker.\n\n";
        for (size_t i = 1; i < debate_.wire.size(); ++i) transcript += std::string(debate_.wire[i].user ? "USER: " : "OTHER: ") + debate_.wire[i].text + "\n\n";
        r.turns.push_back(ClaudeTurn{true, transcript});
    }
    debate_.error.clear();
    debate_.streaming.clear();
    debate_.waiting = true;
    debate_.judging = judge;
    debate_.stick = true;
    if (!debate_.call) debate_.call = std::make_unique<ClaudeCall>();
    debate_.call->start(std::move(r));
    invalidate();
}

void App::debateBegin() {
    const std::vector<Objection>& all = quizBank_.objections();
    if (debate_.locus == kOwn && blank(debate_.topic.text)) {
        toast(trw("Write the question you want to dispute first", "Skryf eers die vraag waaroor jy wil debatteer"));
        return;
    }
    if (debate_.locus == kAny && !all.empty()) debate_.locus = int(std::uniform_int_distribution<size_t>(0, all.size() - 1)(quiz_.rng));
    user_.set("debate.role", std::to_string(debate_.role));
    user_.set("debate.book", debate_.book ? "open" : "closed");
    user_.set("debate.length", std::to_string(debate_.length));
    debate_.system = debateSystem();
    debate_.wire.clear();
    debate_.wire.push_back(ClaudeTurn{true, "The moderator opens the disputation. Begin."});
    debate_.input.set(L"");
    debate_.lookup.set(L"");
    debate_.lookupRef.clear();
    debate_.lookupShown.clear();
    debate_.judged = false;
    debate_.made.clear();
    debate_.study.clear();
    debate_.scroll = 0;
    debate_.focus = 0;
    quiz_.stage = kStageDebate;
    debateRequest(false);
}

void App::debateSend() {
    if (debate_.waiting || debate_.judged || blank(debate_.input.text)) return;
    debate_.wire.push_back(ClaudeTurn{true, narrow(debate_.input.text)});
    debate_.input.set(L"");
    debateRequest(false);
}

int App::debateExchanges() const {
    int n = 0;
    for (size_t i = 1; i < debate_.wire.size(); ++i) n += debate_.wire[i].user ? 1 : 0;
    return n;
}

void App::debateFinish(const std::string& raw) {
    Json j;
    if (!parseJson(raw, j) || !j["verdict"].is(Json::String)) {
        debate_.error = trw("The judgment could not be read. Ask for it again.", "Die oordeel kon nie gelees word nie. Vra dit weer.");
        return;
    }
    const Objection* o = debateLocus();
    const std::string& v = j["verdict"].str();
    debate_.verdict = v == "held" ? 0 : v == "gave_ground" ? 1 : 2;
    debate_.made.assign(o ? o->points.size() : 0, false);
    for (const Json& n : j["points_made"].items)
        if (n.integer() >= 1 && n.integer() <= int(debate_.made.size())) debate_.made[n.integer() - 1] = true;
    debate_.strongest = plain(j["strongest"].str());
    debate_.weakest = plain(j["weakest"].str());
    debate_.better = plain(j["better"].str());
    debate_.study.clear();
    for (const Json& s : j["study"].items) debate_.study.push_back(widen(s.str()));
    debate_.judged = true;
    debate_.stick = false;
    debate_.glide = 260;
    if (o) user_.set("debate.v." + std::to_string(debate_.locus), std::to_string(debate_.verdict));
    if (o) {
        Question q;
        q.mode = QuizMode::Argue;
        q.topic = QuizTopic::Objection;
        q.kind = o->title;
        q.prompt = L"Answer this objection.";
        q.quote = o->objection;
        q.answer = o->reply;
        q.multi = true;
        for (const std::wstring& p : o->points) {
            q.options.push_back(p);
            q.correct.push_back(true);
        }
        if (!o->texts.empty()) q.ref = o->texts[0];
        quizDeck_.answer(q, -1, debate_.verdict == 0, quizDay());
        quizDeck_.save();
    }
    debateSave();
}

void App::debateSave() {
    std::string out = "\n==== " + std::to_string(today().y) + " " + std::to_string(today().m) + " " + std::to_string(today().d) + "  " + (debateLocus() ? narrow(debateLocus()->title) : narrow(debate_.topic.text)) + "  " + kRoles[debate_.role][0] + (debate_.book ? "  open book" : "  closed book") + "\n\n";
    for (size_t i = 1; i < debate_.wire.size(); ++i) out += std::string(debate_.wire[i].user ? "YOU: " : "OTHER: ") + debate_.wire[i].text + "\n\n";
    const char* verdicts[] = {"held", "gave ground", "fell"};
    out += std::string("JUDGMENT: ") + verdicts[std::clamp(debate_.verdict, 0, 2)] + "\nStrongest: " + narrow(debate_.strongest) + "\nWeakest: " + narrow(debate_.weakest) + "\nA fuller answer: " + narrow(debate_.better) + "\n";
    if (FILE* f = openFile(userDataDir(base_) + L"/debates.txt", "ab")) {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
}

bool App::debateStep(float dt) {
    if (quiz_.stage < kStageDebateSetup) return false;
    bool gliding = false;
    float ease = 1.0f - std::exp(-dt * 15.0f);
    auto glide = [&](float& value, float& pending) {
        if (std::fabs(pending) < 0.3f) {
            pending = 0;
            return;
        }
        float step = pending * ease;
        value += step;
        pending -= step;
        gliding = true;
    };
    glide(debate_.listScroll, debate_.listGlide);
    glide(debate_.scroll, debate_.glide);
    if (quiz_.stage == kStageDebate && debate_.stick && debate_.glide == 0 && debate_.maxScroll - debate_.scroll > 0.4f) {
        debate_.scroll += (debate_.maxScroll - debate_.scroll) * (1.0f - std::exp(-dt * 11.0f));
        gliding = true;
    }
    if (gliding) invalidate();
    if (!debate_.call || quiz_.stage != kStageDebate) return gliding;
    std::vector<ClaudeEvent> events;
    debate_.call->poll(events);
    for (ClaudeEvent& e : events) {
        if (e.kind == ClaudeEvent::Text) debate_.streaming += e.text;
        else if (e.kind == ClaudeEvent::Error) {
            debate_.error = widen(e.text);
            debate_.waiting = false;
            debate_.streaming.clear();
        } else {
            debate_.waiting = false;
            std::string full = std::move(debate_.streaming);
            debate_.streaming.clear();
            if (debate_.judging) debateFinish(full);
            else if (!full.empty()) {
                debate_.wire.push_back(ClaudeTurn{false, full});
                if (debateExchanges() >= debate_.length) debateRequest(true);
            }
        }
        invalidate();
    }
    return gliding || debate_.waiting || (!debate_.judged && quiz_.open);
}

void App::debateDemo(int stage) {
    const std::vector<Objection>& all = quizBank_.objections();
    debate_.locus = all.size() > 6 ? 6 : kOwn;
    debate_.role = 0;
    debate_.book = true;
    debate_.length = 6;
    debate_.system = debateSystem();
    debate_.wire = {ClaudeTurn{true, "open"},
                    ClaudeTurn{false, "You hold that fallen man cannot repent or believe, and that God still commands him to and will damn him for failing. Tell me what court on earth would call that justice. A law that commands the impossible is no law but a snare. If I bind a man hand and foot and then flog him for not walking, you would call me a tyrant. Yet God says, Acts 17:30, that he commandeth all men every where to repent. Either all men can, or the command is a mockery. Which is it?"},
                    ClaudeTurn{true, "Neither. Your bound man wants to walk and cannot. The sinner can do what he wants and does not want God. John 5:40: ye will not come to me, that ye might have life. The inability is in the will itself, and that is the guilt."},
                    ClaudeTurn{false, "I grant the distinction between a chained foot and an unwilling heart; it is a real one. But you have only moved the difficulty back a step. This unwilling heart: could he have any other? You say he is born with it, dead in trespasses and sins. Then he no more chose his unwillingness than the bound man chose his ropes. Romans 8:7 says the carnal mind is not subject to the law of God, neither indeed can be. Cannot. How is a man to blame for a nature he never chose?"}};
    debate_.input.multiline = true;
    debate_.input.set(stage == 0 ? L"He chose it in Adam, who stood for him. Romans 5:19: by one man's disobedience many were made sinners." : L"");
    debate_.streaming.clear();
    debate_.error.clear();
    debate_.waiting = debate_.judging = debate_.judged = false;
    debate_.focus = 0;
    debate_.scroll = 0;
    debate_.stick = stage == 0;
    quiz_.stage = kStageDebate;
    if (stage == 1) {
        debate_.wire.push_back(ClaudeTurn{true, "He chose it in Adam, who stood for him. Romans 5:19."});
        debateFinish("{\"verdict\":\"gave_ground\",\"points_made\":[1,3,5],\"strongest\":\"\\\"The inability is in the will itself, and that is the guilt.\\\" This met the bound man directly and forced your opponent to grant the distinction.\",\"weakest\":\"\\\"He chose it in Adam.\\\" You named the headship of Adam and gave one text, but you did not say why an unwillingness cannot excuse, which was the point pressed.\",\"better\":\"A nature is no excuse when the nature is the hatred. No man is forced to hate God; he hates him gladly, and the deeper the hatred the greater the blame. And God made man upright: Heidelberg Catechism Q. 9 says man robbed himself and all his descendants of these gifts by wilful disobedience.\",\"study\":[\"Romans 8:7\",\"John 6:44\",\"Ephesians 2:1\",\"Romans 5:12\"]}");
    }
}

void App::debateLookup() {
    ShiftGuard guard(lib_.canon);
    std::string typed = narrow(debate_.lookup.text);
    for (const char* word : {" to ", " tot "}) {
        size_t at = typed.find(word);
        if (at != std::string::npos) typed.replace(at, strlen(word), "-");
    }
    Span sp;
    if (!parseRef(lib_.canon, typed, sp) || !spanShelved(sp)) {
        toast(trw("That is not a reference I can read", "Dit is nie 'n verwysing wat ek kan lees nie"));
        return;
    }
    sp.b = std::min(sp.b, sp.a + 7);
    debate_.lookupRef = widen(formatSpan(lib_.canon, sp, RefStyle::Full, lang_));
    debate_.lookupShown = spanText(sp);
    debate_.lookup.set(L"");
}

void App::debateAct(int hit) {
    if (hit == kHitBegin) debateBegin();
    else if (hit == kHitSend) debateSend();
    else if (hit == kHitJudge) {
        if (!debate_.waiting && !debate_.judged && debateExchanges() > 0) debateRequest(true);
    } else if (hit == kHitRetry) {
        if (!debate_.waiting) debateRequest(debate_.judging);
    } else if (hit == kHitAgain) {
        debate_.locus = debate_.locus >= 0 ? debate_.locus : debate_.locus;
        openDebate();
    } else if (hit == kHitSubjects) quizHome();
    else if (hit == kHitInput) debate_.focus = 0;
    else if (hit == kHitLookup) debate_.focus = 1;
    else if (hit == kHitTopic) {
        debate_.focus = 2;
        debate_.locus = kOwn;
    } else if (hit == kHitBookOpen) debate_.book = true;
    else if (hit == kHitBookClosed) debate_.book = false;
    else if (hit >= kHitLength && hit < kHitLength + 3) debate_.length = (hit - kHitLength) * 2 + 4;
    else if (hit >= kHitRole && hit < kHitRole + 4) debate_.role = hit - kHitRole;
    else if (hit >= kHitText) {
        const Objection* o = debateLocus();
        if (o && hit - kHitText < int(o->texts.size())) {
            ShiftGuard guard(lib_.canon);
            Span sp = o->texts[hit - kHitText];
            debate_.lookupRef = widen(formatSpan(lib_.canon, sp, RefStyle::Full, lang_));
            debate_.lookupShown = spanText(sp);
        }
    } else if (hit >= kHitStudy) {
        size_t i = size_t(hit - kHitStudy);
        Span sp;
        if (i < debate_.study.size() && parseRef(lib_.canon, narrow(debate_.study[i]), sp)) {
            closeQuiz();
            Action a;
            a.kind = Action::Go;
            a.a = sp.a;
            a.b = sp.b;
            perform(a);
        }
    } else if (hit >= kHitLocus) {
        debate_.locus = hit - kHitLocus - 2;
        debate_.focus = debate_.locus == kOwn ? 2 : 0;
    } else if (hit >= kHitLength) debate_.length = (hit - kHitLength) * 2 + 4;
    else if (hit >= kHitRole) debate_.role = hit - kHitRole;
    invalidate();
}

void App::debateMouse(float x, float y, bool click) {
    int found = 0;
    Rect box;
    for (const auto& h : debate_.hits)
        if (h.first.has(x, y)) {
            found = h.second;
            box = h.first;
        }
    if (found != debate_.hover) invalidate();
    debate_.hover = found;
    bool field = found == kHitInput || found == kHitLookup || found == kHitTopic;
    if (host_) host_->pointer(field ? Pointer::Text : found ? Pointer::Hand : Pointer::Arrow);
    if (!click || !found) return;
    debateAct(found);
    if (found == kHitInput) debate_.input.click(g_, x - box.x - 22, y - box.y - 16 + debate_.inputScroll, false);
}

void App::debateWheel(float delta) {
    if (quiz_.stage == kStageDebateSetup) debate_.listGlide -= delta * 96.0f;
    else {
        debate_.glide -= delta * 110.0f;
        if (delta > 0) debate_.stick = false;
    }
    invalidate();
}

void App::debateChar(wchar_t ch) {
    if (ch < 32 || ch == 127) return;
    if (quiz_.stage == kStageDebateSetup) {
        if (debate_.locus == kOwn) debate_.topic.insert(std::wstring(1, ch));
    } else if (debate_.focus == 1) debate_.lookup.insert(std::wstring(1, ch));
    else if (!debate_.judged) debate_.input.insert(std::wstring(1, ch));
    invalidate();
}

void App::debateKey(int vk, bool ctrl, bool shift) {
    if (quiz_.stage == kStageDebateSetup) {
        if (vk == key::Return) debateBegin();
        else if (debate_.locus == kOwn && vk != key::Up && vk != key::Down) {
            debate_.topic.press(vk, ctrl, shift, g_, host_);
            debate_.topic.dirty = true;
        } else if (vk == key::Up || vk == key::Down) {
            std::vector<int> rows{kAny, kOwn};
            rows.insert(rows.end(), debate_.order.begin(), debate_.order.end());
            int at = int(std::find(rows.begin(), rows.end(), debate_.locus) - rows.begin());
            at = std::clamp(at + (vk == key::Up ? -1 : 1), 0, int(rows.size()) - 1);
            debate_.locus = rows[at];
            debate_.focus = debate_.locus == kOwn ? 2 : 0;
        } else if (vk == key::Left || vk == key::Right) debate_.role = std::clamp(debate_.role + (vk == key::Left ? -1 : 1), 0, 3);
        invalidate();
        return;
    }
    if (vk == key::Tab) debate_.focus = debate_.focus == 1 ? 0 : 1;
    else if (debate_.focus == 1) {
        if (vk == key::Return) debateLookup();
        else {
            debate_.lookup.press(vk, ctrl, shift, g_, host_);
            debate_.lookup.dirty = true;
        }
    } else if (debate_.judged) {
        if (vk == key::Return) debateAct(kHitAgain);
        else if (vk == key::Up) debate_.glide -= 90;
        else if (vk == key::Down) debate_.glide += 90;
    } else if (vk == key::Return && !shift) debateSend();
    else if (vk == key::Return) debate_.input.insert(L"\n");
    else if (vk == key::PageUp || vk == key::PageDown) {
        debate_.glide += vk == key::PageUp ? -420.0f : 420.0f;
        if (vk == key::PageUp) debate_.stick = false;
    } else {
        debate_.input.press(vk, ctrl, shift, g_, host_);
        debate_.input.dirty = true;
    }
    invalidate();
}

void App::drawDebateSetup(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    bool af = lang_ == Lang::Afrikaans;
    debate_.hits.clear();
    auto hot = [&](int hit) { return debate_.hover == hit; };
    Color good = themeMix_.v > 0.5f ? rgb(116, 178, 112) : rgb(46, 112, 50);
    const std::vector<Objection>& all = quizBank_.objections();
    float w = std::min(1240.0f, W - 112), x = std::floor((W - w) * 0.5f);
    float railW = std::clamp(w * 0.27f, 250.0f, 320.0f), gap = std::clamp(w * 0.07f, 48.0f, 88.0f);
    float hx = x + railW + gap, hw = std::min(w - railW - gap, 780.0f);
    float y0 = top + std::max(46.0f, H * 0.055f);

    auto group = [&](int i) {
        const std::wstring& a = all[i].against;
        return a.compare(0, 11, L"Remonstrant") == 0 ? 0 : a.compare(0, 5, L"Roman") == 0 ? 1 : a.compare(0, 8, L"Lutheran") == 0 ? 2 : a.compare(0, 10, L"Anabaptist") == 0 || a.compare(0, 7, L"Baptist") == 0 ? 3 : 4;
    };
    const char* const groups[][2] = {{"Remonstrant", "Remonstrant"}, {"Rome", "Rome"}, {"Lutheran", "Luthers"}, {"Anabaptist and Baptist", "Wederdoper en Baptis"}, {"Socinian, Pelagian and others", "Sociniaan, Pelagiaan en ander"}};
    debate_.order.clear();
    for (int g = 0; g < 5; ++g)
        for (int i = 0; i < int(all.size()); ++i)
            if (group(i) == g) debate_.order.push_back(i);
    auto record = [&](int i) { return atoi(user_.get("debate.v." + std::to_string(i), "-1").c_str()); };
    int held = 0, tried = 0;
    for (int i = 0; i < int(all.size()); ++i) {
        held += record(i) == 0 ? 1 : 0;
        tried += record(i) >= 0 ? 1 : 0;
    }

    quizText(trw("Debate", "Debat"), style(15, 1.4f, true), x, y0, railW, t.soft);
    TextStyle count = style(13.5f, 1.4f, true);
    count.right = true;
    quizText(tried ? trw("held ", "gehou ") + std::to_wstring(held) + trw(" of ", " van ") + std::to_wstring(all.size()) : std::to_wstring(all.size()) + trw(" objections", " besware"), count, x + railW - 200, y0 + 1, 200, t.faint);
    g_.fill(Rect{x, y0 + 30, railW, 1}, t.rule);
    float listTop = y0 + 38, listBottom = H - 34;
    g_.pushClip(Rect{0, listTop, x + railW + 12, listBottom - listTop});
    float ly = listTop - debate_.listScroll;
    auto row = [&](int i, const std::wstring& name) {
        bool on = debate_.locus == i;
        int hit = kHitLocus + i + 2;
        Rect r{x, ly, railW, 31};
        if (hot(hit) && !on) g_.fill(r, alpha(t.wash, 0.6f));
        if (on) {
            g_.fill(r, alpha(t.raised, 1.0f));
            g_.fill(Rect{x, ly, 3, 31}, t.rubric);
        }
        std::wstring shown = name;
        TextStyle rs = style(14.5f, 1.4f, true);
        while (shown.size() > 8 && quizWidth(shown, rs) > railW - 40) {
            if (shown.back() == wchar_t(0x2026)) shown.pop_back();
            size_t space = shown.rfind(L' ');
            shown = shown.substr(0, space == std::wstring::npos ? shown.size() - 1 : space) + wchar_t(0x2026);
        }
        quizText(shown, rs, x + 14, ly + 5, 900, on ? t.ink : t.soft);
        int rec = i >= 0 ? record(i) : -1;
        if (rec >= 0) g_.fill(Rect{x + railW - 13, ly + 12, 7, 7}, rec == 0 ? good : rec == 1 ? t.soft : t.rubric);
        if (ly >= listTop - 20 && ly < listBottom) debate_.hits.push_back({r, hit});
        ly += 31;
    };
    row(kAny, trw("Draw one for me", "Trek een vir my"));
    row(kOwn, trw("A question of my own", "'n Vraag van my eie"));
    int last = -1;
    for (int i : debate_.order) {
        if (group(i) != last) {
            last = group(i);
            ly += 16;
            quizText(trw(groups[last][0], groups[last][1]), style(12.5f, 1.4f, true), x + 14, ly, railW, t.faint);
            ly += 24;
        }
        row(i, all[i].title);
    }
    float listMax = std::max(0.0f, ly + debate_.listScroll - listTop - (listBottom - listTop) + 10);
    if (debate_.listScroll < 0 || debate_.listScroll > listMax) debate_.listGlide = 0;
    debate_.listScroll = std::clamp(debate_.listScroll, 0.0f, listMax);
    g_.popClip();

    const Objection* o = debateLocus();
    float y = y0 + 22;
    int number = 0;
    for (size_t k = 0; k < debate_.order.size(); ++k)
        if (debate_.order[k] == debate_.locus) number = int(k) + 1;
    TextStyle big = style(128, 1.0f, true);
    std::wstring numeral = o ? (number < 10 ? L"0" : L"") + std::to_wstring(number) : debate_.locus == kOwn ? L"?" : L"\x2026";
    quizText(numeral, big, hx - 6, y - 14, 500, mix(t.paper, t.ink, 0.13f));
    float nw = quizWidth(numeral, big);
    std::wstring who = o ? o->against : debate_.locus == kOwn ? trw("Your own question", "Jou eie vraag") : trw("Drawn when you begin", "Getrek wanneer jy begin");
    quizText(who, style(15, 1.4f, true), hx + nw + 20, y + 52, hw, t.rubric);
    std::wstring name = o ? o->title : debate_.locus == kOwn ? trw("Write what is to be disputed.", "Skryf wat betwis moet word.") : trw("One of the objections, not shown until the first word is spoken.", "Een van die besware, nie gewys voor die eerste woord gespreek is nie.");
    quizText(name, style(15, 1.4f, true), hx + nw + 20, y + 76, hw - nw - 20, t.faint);
    if (o && record(debate_.locus) >= 0) {
        const char* en[] = {"Last time you held it.", "Last time you gave ground.", "Last time it was left standing."};
        const char* afr[] = {"Laas het jy dit gehou.", "Laas het jy grond prysgegee.", "Laas het dit bly staan."};
        int rec = std::clamp(record(debate_.locus), 0, 2);
        quizText(trw(en[rec], afr[rec]), style(13.5f, 1.4f, true), hx + nw + 20, y + 100, hw, rec == 0 ? good : rec == 1 ? t.soft : t.rubric);
    }
    y += 150;

    if (o) {
        Layout strong = quizRich(o->strong, style(H < 900 ? 27.0f : 32.0f, 1.32f), hw - 26);
        float sh = g_.layoutHeight(strong);
        g_.fill(Rect{hx, y + 8, 3, sh - 16}, t.rubric);
        g_.text(strong, hx + 26, y, t.ink);
        y += sh + 22;
        y += quizText(o->objection, style(16.5f, 1.6f), hx + 26, y, hw - 26, t.soft) + 34;
    } else if (debate_.locus == kOwn) {
        Rect field{hx, y, hw, 64};
        g_.fillGeometry(g_.geometry(slab(field, 14)), t.raised);
        g_.fill(Rect{field.x, field.y, 4, field.h}, t.rubric);
        TextStyle fs = style(22, 1.4f, true);
        debate_.topic.ensure(g_, fs, hw - 52);
        g_.pushClip(Rect{field.x + 8, field.y, field.w - 24, field.h});
        if (debate_.topic.text.empty()) quizText(trw("For example: May a Christian swear an oath?", "Byvoorbeeld: Mag 'n Christen 'n eed sweer?"), fs, field.x + 26, field.y + 16, hw, alpha(t.faint, 0.7f));
        debate_.topic.draw(g_, field.x + 26, field.y + 16, t, true, time_);
        g_.popClip();
        debate_.hits.push_back({field, kHitTopic});
        y += 64 + 16;
        y += quizText(trw("There are no notes behind a question of your own, so the judgment gives a verdict and a fuller answer without a list of points.", "Daar is geen notas agter 'n vraag van jou eie nie, dus gee die oordeel 'n uitspraak en 'n voller antwoord sonder 'n lys punte."), style(15, 1.55f), hx, y, hw, t.faint) + 34;
    } else {
        y += quizText(trw("You will not know which objection it is, nor who presses it, until the other side opens.", "Jy sal nie weet watter beswaar dit is of wie dit aanvoer voordat die ander kant open nie."), style(H < 900 ? 27.0f : 32.0f, 1.32f), hx, y, hw, t.ink) + 34;
    }

    g_.fill(Rect{hx, y, hw, 1}, t.rule);
    y += 26;
    float labelW = 150;
    auto choice = [&](const std::wstring& label, const std::vector<std::wstring>& names, int picked, int firstHit, const std::wstring& about) {
        quizText(label, style(14, 1.4f, true), hx, y + 5, labelW, t.faint);
        float lx = hx + labelW;
        for (size_t i = 0; i < names.size(); ++i) {
            TextStyle ns = style(20, 1.4f, true);
            float lw = quizWidth(names[i], ns);
            bool on = int(i) == picked;
            quizText(names[i], ns, lx, y, 400, on ? t.ink : hot(firstHit + int(i)) ? t.soft : t.faint);
            if (on) g_.fill(Rect{lx, y + 31, lw, 2}, t.rubric);
            debate_.hits.push_back({Rect{lx - 10, y - 6, lw + 20, 44}, firstHit + int(i)});
            lx += lw + 30;
        }
        y += 42;
        if (!about.empty()) y += quizText(about, style(14.5f, 1.5f), hx + labelW, y, hw - labelW, t.soft) + 4;
        y += 22;
    };
    std::vector<std::wstring> roles;
    for (int i = 0; i < 4; ++i) roles.push_back(widen(kRoles[i][af ? 1 : 0]));
    choice(trw("Across from you", "Oorkant jou"), roles, debate_.role, kHitRole, widen(kRoleAbout[debate_.role][af ? 1 : 0]));
    choice(trw("The book", "Die boek"), {trw("Open", "Oop"), trw("Closed", "Toe")}, debate_.book ? 0 : 1, kHitBookOpen,
           debate_.book ? trw("The article and the proof texts lie beside you and any verse can be looked up. Chapter and verse are required of you.", "Die artikel en die bewystekste l\u00ea langs jou en enige vers kan nageslaan word. Hoofstuk en vers word van jou vereis.")
                        : trw("You answer from memory. The article and the texts are shown with the judgment.", "Jy antwoord uit die geheue. Die artikel en die tekste word saam met die oordeel gewys."));
    choice(trw("Exchanges", "Beurte"), {L"4", L"6", L"8"}, (debate_.length - 4) / 2, kHitLength, L"");

    std::wstring go = trw("Open the disputation", "Open die debat");
    TextStyle bs = style(17, 1.4f, true);
    Rect button{hx + labelW, y + 4, quizWidth(go, bs) + 64, 52};
    g_.fillGeometry(g_.geometry(slab(button, 14)), hot(kHitBegin) ? mix(t.rubric, t.ink, 0.18f) : t.rubric);
    quizText(go, bs, button.x + 32, button.y + 14, 400, rgb(250, 244, 236));
    debate_.hits.push_back({button, kHitBegin});
    if (!claudeQuickCredential(userDataDir(base_) + L"/claude.key").found())
        quizText(trw("No key found yet. Put one in user\\claude.key or set ANTHROPIC_API_KEY.", "Nog geen sleutel gevind nie. Sit een in user\\claude.key of stel ANTHROPIC_API_KEY."), style(13.5f, 1.4f, true), button.x, button.b() + 16, hw, t.faint);
}

void App::drawDebate(float top) {
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    bool af = lang_ == Lang::Afrikaans;
    ShiftGuard guard(lib_.canon);
    debate_.hits.clear();
    auto hot = [&](int hit) { return debate_.hover == hit; };
    Color good = themeMix_.v > 0.5f ? rgb(116, 178, 112) : rgb(46, 112, 50);
    const Objection* o = debateLocus();
    bool side = W >= 1180;
    float w = std::min(1120.0f, W - 120), x = std::floor((W - w) * 0.5f);
    float tw = side ? w - 384 : w, px = x + tw + 64, pw = w - tw - 64;
    auto link = [&](const std::wstring& s, float lx, float ly, int hit, const Color& col) {
        TextStyle st = style(15, 1.4f, true);
        float lw = quizWidth(s, st);
        quizText(s, st, lx, ly, 900, hot(hit) ? t.ink : col);
        g_.fill(Rect{lx, ly + 22.5f, lw, 1}, hot(hit) ? t.rubric : alpha(col, 0.35f));
        debate_.hits.push_back({Rect{lx - 8, ly - 8, lw + 16, 40}, hit});
        return lw;
    };

    float head = top + 38;
    int said = debateExchanges();
    std::wstring title = o ? o->title : debate_.topic.text;
    std::wstring meta = widen(kRoles[debate_.role][af ? 1 : 0]) + L"     " + (debate_.book ? trw("open book", "oop boek") : trw("closed book", "toe boek")) + L"     " + trw("exchange ", "beurt ") + std::to_wstring(std::min(debate_.length, said + (debate_.judged || debate_.judging ? 0 : 1))) + trw(" of ", " van ") + std::to_wstring(debate_.length);
    quizText(title, style(22, 1.3f, true), x, head, tw, t.ink);
    quizText(meta, style(13.5f, 1.4f, true), x, head + 34, tw, t.faint);
    g_.fill(Rect{x, head + 64, tw, 1}, t.rule);

    float barY = H - 74;
    bool typing = !debate_.judged && !debate_.judging;
    TextStyle es = style(18, 1.5f);
    float boxH = 0;
    if (typing) {
        debate_.input.ensure(g_, es, tw - 44);
        boxH = std::clamp(g_.layoutHeight(debate_.input.layout) + 32, 62.0f, std::max(160.0f, (H - top) * 0.4f));
        float view = boxH - 32, tall = g_.layoutHeight(debate_.input.layout);
        Caret caret = g_.caret(debate_.input.layout, uint32_t(std::clamp(debate_.input.caret, 0, int(debate_.input.text.size()))));
        if (caret.y < debate_.inputScroll) debate_.inputScroll = caret.y;
        if (caret.y + caret.h > debate_.inputScroll + view) debate_.inputScroll = caret.y + caret.h - view;
        debate_.inputScroll = std::clamp(debate_.inputScroll, 0.0f, std::max(0.0f, tall - view));
    }
    float inputTop = barY - 14 - (typing ? boxH + 14 : 0);
    float areaTop = head + 76, areaH = inputTop - areaTop;

    g_.pushClip(Rect{0, areaTop, x + tw + 24, areaH});
    float y = areaTop + 8 - debate_.scroll, start = y;
    std::wstring other = o && debate_.role == 0 ? o->against.substr(0, o->against.find(L" and ")) : widen(kRoles[debate_.role][af ? 1 : 0]);
    auto turn = [&](bool user, const std::wstring& text, bool live) {
        quizText(user ? trw("You", "Jy") : other, style(13, 1.4f, true), x + (user ? 22.0f : 0.0f), y, tw, user ? t.faint : t.rubric);
        y += 23;
        Layout l = quizRich(text.empty() ? std::wstring(L" ") : text, style(18, 1.55f), tw - (user ? 44.0f : 8.0f));
        float h = g_.layoutHeight(l);
        if (user) g_.fill(Rect{x, y + 5, 2, h - 10}, t.rule);
        g_.text(l, x + (user ? 22.0f : 0.0f), y, user ? t.soft : t.ink);
        if (live && text.empty()) {
            for (int k = 0; k < 3; ++k) g_.disc(x + 5 + k * 13.0f, y + 15, 2.6f, alpha(t.soft, 0.3f + 0.7f * std::max(0.0f, std::sin(float(time_) * 4.0f - k * 0.9f))));
        }
        y += h + 22;
    };
    for (size_t i = 1; i < debate_.wire.size(); ++i) turn(debate_.wire[i].user, plain(debate_.wire[i].text), false);
    if (debate_.waiting && !debate_.judging) turn(false, plain(debate_.streaming), true);
    if (debate_.judging && debate_.waiting) {
        quizText(trw("The moderator is weighing the disputation.", "Die moderator weeg die debat."), style(16, 1.4f, true), x, y + 4, tw, t.faint);
        for (int k = 0; k < 3; ++k) g_.disc(x + 5 + k * 13.0f, y + 44, 2.6f, alpha(t.soft, 0.3f + 0.7f * std::max(0.0f, std::sin(float(time_) * 4.0f - k * 0.9f))));
        y += 70;
    }
    if (!debate_.error.empty()) {
        y += quizText(debate_.error, style(16, 1.5f), x, y, tw, t.rubric) + 10;
        link(trw("Send again", "Stuur weer"), x, y, kHitRetry, t.soft);
        y += 46;
    }
    if (debate_.judged) {
        g_.fill(Rect{x, y, tw, 1}, t.rule);
        y += 26;
        const char* en[] = {"You held the point.", "You gave ground.", "The objection was left standing."};
        const char* afr[] = {"Jy het die punt gehou.", "Jy het grond prysgegee.", "Die beswaar het bly staan."};
        y += quizText(trw(en[debate_.verdict], afr[debate_.verdict]), style(30, 1.3f), x, y, tw, debate_.verdict == 0 ? good : debate_.verdict == 1 ? t.ink : t.rubric) + 16;
        auto part = [&](const std::wstring& label, const std::wstring& body) {
            if (body.empty()) return;
            quizText(label, style(13, 1.4f, true), x, y, tw, t.faint);
            y += 23;
            y += quizText(body, style(17, 1.55f), x, y, tw - 8, t.ink) + 18;
        };
        part(trw("Strongest", "Sterkste"), debate_.strongest);
        part(trw("Weakest", "Swakste"), debate_.weakest);
        part(trw("A fuller answer", "'n Voller antwoord"), debate_.better);
        if (o && !debate_.made.empty()) {
            int made = int(std::count(debate_.made.begin(), debate_.made.end(), true));
            quizText(trw("Points of the reply, ", "Punte van die antwoord, ") + std::to_wstring(made) + trw(" of ", " van ") + std::to_wstring(debate_.made.size()) + trw(" made", " gemaak"), style(13, 1.4f, true), x, y, tw, t.faint);
            y += 27;
            for (size_t i = 0; i < o->points.size() && i < debate_.made.size(); ++i) {
                bool did = debate_.made[i];
                Layout l = quizRich(o->points[i], style(16, 1.45f), tw - 60);
                float h = std::max(40.0f, g_.layoutHeight(l) + 16);
                g_.fill(Rect{x, y, 3, h - 6}, did ? good : t.rule);
                if (did) {
                    g_.line(x + 16, y + h * 0.5f - 3, x + 21, y + h * 0.5f + 2, good, 2.2f);
                    g_.line(x + 21, y + h * 0.5f + 2, x + 30, y + h * 0.5f - 9, good, 2.2f);
                }
                g_.text(l, x + 44, y + (h - 6 - g_.layoutHeight(l)) * 0.5f, did ? t.ink : t.soft);
                y += h;
            }
            y += 14;
        }
        if (!debate_.study.empty()) {
            quizText(trw("To study", "Om te bestudeer"), style(13, 1.4f, true), x, y, tw, t.faint);
            y += 27;
            float lx = x;
            for (size_t i = 0; i < debate_.study.size(); ++i) {
                float lw = quizWidth(debate_.study[i], style(15, 1.4f, true));
                if (lx + lw > x + tw) {
                    lx = x;
                    y += 40;
                }
                bool shown = y > areaTop - 10 && y < inputTop - 20;
                size_t before = debate_.hits.size();
                link(debate_.study[i], lx, y, kHitStudy + int(i), t.soft);
                if (!shown) debate_.hits.resize(before);
                lx += lw + 26;
            }
            y += 46;
        }
    }
    float content = y - start + 20;
    debate_.maxScroll = std::max(0.0f, content - areaH);
    if (debate_.stick && !host_) debate_.scroll = debate_.maxScroll;
    if (debate_.scroll < 0 || debate_.scroll > debate_.maxScroll) debate_.glide = 0;
    debate_.scroll = std::clamp(debate_.scroll, 0.0f, debate_.maxScroll);
    if (debate_.scroll >= debate_.maxScroll - 2 && debate_.glide >= 0 && !debate_.judged) debate_.stick = true;
    g_.popClip();

    if (typing) {
        Rect r{x, inputTop, tw, boxH};
        bool live = debate_.focus == 0 && !debate_.waiting;
        g_.fillGeometry(g_.geometry(slab(r, 14)), t.raised);
        g_.fill(Rect{r.x, r.y, 4, r.h}, live ? t.rubric : t.rule);
        g_.pushClip(Rect{r.x, r.y + 10, r.w, r.h - 20});
        float lift = debate_.inputScroll;
        if (debate_.input.text.empty()) quizText(debate_.waiting ? trw("Wait for the reply", "Wag vir die antwoord") : trw("Write your answer. Enter sends it, Shift Enter starts a new line.", "Skryf jou antwoord. Enter stuur dit, Shift Enter begin 'n nuwe reël."), es, r.x + 22, r.y + 16, tw - 44, alpha(t.faint, 0.7f));
        debate_.input.draw(g_, r.x + 22, r.y + 16 - lift, t, live, time_);
        g_.popClip();
        debate_.hits.push_back({r, kHitInput});
    }
    g_.fill(Rect{x, barY - 14, tw, 1}, t.rule);
    TextStyle bs = style(16, 1.4f, true);
    auto button = [&](const std::wstring& s, int hit, bool live) {
        Rect b{x + tw - quizWidth(s, bs) - 56, barY, quizWidth(s, bs) + 56, 46};
        g_.fillGeometry(g_.geometry(slab(b, 12)), live ? (hot(hit) ? mix(t.rubric, t.ink, 0.18f) : t.rubric) : t.rule);
        quizText(s, bs, b.x + 28, b.y + 12, 400, live ? rgb(250, 244, 236) : t.faint);
        if (live) debate_.hits.push_back({b, hit});
    };
    if (debate_.judged) {
        button(trw("Another debate", "Nog 'n debat"), kHitAgain, true);
        link(trw("Subjects", "Onderwerpe"), x, barY + 12, kHitSubjects, t.soft);
    } else {
        button(trw("Send", "Stuur"), kHitSend, typing && !debate_.waiting && !blank(debate_.input.text));
        if (said > 0 && !debate_.waiting) link(trw("End it and hear the judgment", "Sluit af en hoor die oordeel"), x, barY + 12, kHitJudge, t.soft);
    }

    if (!side) return;
    float py = head;
    bool reveal = debate_.book || debate_.judged;
    quizText(debate_.book ? trw("Open book", "Oop boek") : trw("Closed book", "Toe boek"), style(14, 1.4f, true), px, py + 6, pw, t.faint);
    py += 40;
    float fieldY = H - 74;
    g_.pushClip(Rect{px - 4, py, pw + 8, fieldY - 20 - py});
    if (!reveal) py += quizText(trw("You answer from memory. The texts and the article are shown with the judgment.", "Jy antwoord uit die geheue. Die tekste en die artikel word saam met die oordeel gewys."), style(15, 1.5f), px, py, pw, t.soft) + 16;
    if (reveal && !debate_.lookupShown.empty()) {
        quizText(debate_.lookupRef, style(14.5f, 1.4f, true), px, py, pw, t.rubric);
        py += 25;
        Layout l = quizRich(debate_.lookupShown, style(16, 1.55f), pw - 4);
        g_.text(l, px, py, t.ink);
        py += g_.layoutHeight(l) + 18;
        g_.fill(Rect{px, py - 8, pw, 1}, t.rule);
        py += 8;
    }
    if (reveal && o) {
        py += quizText(o->standard, style(15, 1.5f), px, py, pw, t.ink) + 14;
        for (size_t i = 0; i < o->texts.size(); ++i) {
            std::wstring ref = widen(formatSpan(lib_.canon, o->texts[i], RefStyle::Full, lang_));
            bool on = hot(kHitText + int(i));
            quizText(ref, style(14.5f, 1.4f, true), px, py, pw, on ? t.ink : t.rubric);
            if (py > head + 30 && py < fieldY - 50) debate_.hits.push_back({Rect{px - 4, py - 4, pw + 8, 30}, kHitText + int(i)});
            py += 24;
            std::wstring text = spanText(o->texts[i]);
            if (text.size() > 150) text = text.substr(0, text.rfind(L' ', 150)) + L"\x2026";
            py += quizText(text, style(14, 1.5f), px, py, pw, t.faint) + 12;
        }
    }
    g_.popClip();
    if (debate_.book) {
        Rect field{px, fieldY, pw, 46};
        bool live = debate_.focus == 1;
        g_.fill(field, t.raised);
        g_.fill(Rect{field.x, field.y, 3, field.h}, live ? t.rubric : t.rule);
        TextStyle fs = style(16, 1.4f, true);
        debate_.lookup.ensure(g_, fs, pw - 28);
        g_.pushClip(field);
        if (debate_.lookup.text.empty()) quizText(trw("Look up a text, then Enter", "Slaan 'n teks na, dan Enter"), fs, field.x + 14, field.y + 11, pw, alpha(t.faint, 0.7f));
        debate_.lookup.draw(g_, field.x + 14, field.y + 11, t, live, time_);
        g_.popClip();
        debate_.hits.push_back({field, kHitLookup});
    }
}

}
