#pragma once
#include "canon.h"
#include "tradition.h"
#include <map>
#include <string>
#include <vector>

namespace skrif {

class Library;

struct Date {
    int y = 2000, m = 1, d = 1;
};

int dayNumber(Date d);
Date fromDayNumber(int n);
int weekday(int day);
int easterDay(int year);

enum class Colour { None, Violet, Rose, White, Green, Red, Black };

struct DayPart {
    std::string label;
    std::vector<Span> spans;
};

struct Devotion {
    bool evening = false;
    std::string ref, quote;
    std::vector<std::string> paras;
    std::vector<Span> spans;
};

struct Today {
    std::string title, subtitle, note;
    Colour colour = Colour::None;
    std::vector<DayPart> parts;
    int lordsDay = 0, firstQ = 0, lastQ = 0;
    std::vector<Devotion> devotions;
};

class Calendar {
public:
    void load(const Library& lib);
    Today day(Tradition t, Date date, Lang lang) const;
    Today day(Lectionary l, Date date, Lang lang) const;

private:
    struct Row {
        std::string cycle, label;
        std::vector<std::vector<Span>> parts;
    };
    struct Saint {
        int month = 0, day = 0;
        std::string number, rank, name;
        std::vector<std::string> readings;
    };
    struct Plan {
        std::vector<std::vector<Span>> parts;
    };
    struct Luther {
        std::string slug, title;
        std::vector<std::vector<Span>> parts;
    };
    struct Devo {
        int month = 0, day = 0;
        bool evening = false;
        std::string osis, ref, quote, body;
    };

    Today roman(Date date, Lang lang) const;
    Today lutheran(Date date, Lang lang) const;
    Today lordsDay(Date date, Lang lang) const;
    Today mcheyne(Date date, Lang lang) const;
    Today spurgeon(Date date, Lang lang) const;
    const Row* find(const std::string& key, const std::string& cycle) const;
    std::vector<Span> spans(std::string_view osis) const;

    const Canon* canon_ = nullptr;
    std::multimap<std::string, Row> roman_;
    std::vector<Saint> saints_;
    std::vector<Plan> plan_;
    std::map<std::string, Luther> luther_;
    std::vector<Devo> devos_;
};

}
