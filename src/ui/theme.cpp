#include "gfx.h"
#include <cmath>

namespace skrif {

static bool classicPalette = false;

void setClassicPalette(bool on) { classicPalette = on; }

static Theme classicTheme(bool night) {
    Theme t;
    t.paper = night ? rgb(32, 34, 40) : rgb(255, 255, 255);
    t.raised = night ? rgb(84, 86, 94) : rgb(192, 192, 192);
    t.ink = night ? rgb(236, 234, 226) : rgb(0, 0, 0);
    t.soft = night ? rgb(214, 212, 206) : rgb(32, 32, 32);
    t.faint = night ? rgb(186, 188, 194) : rgb(72, 72, 72);
    t.rule = night ? rgb(116, 118, 128) : rgb(128, 128, 128);
    t.rubric = night ? rgb(255, 150, 130) : rgb(128, 0, 0);
    t.wash = night ? rgb(80, 120, 255, 0.35f) : rgb(0, 0, 128, 0.16f);
    t.mark = night ? rgb(160, 160, 0, 0.5f) : rgb(255, 255, 0, 0.55f);
    return t;
}

Theme lightTheme() {
    if (classicPalette) return classicTheme(false);
    Theme t;
    t.paper = rgb(246, 242, 234);
    t.raised = rgb(238, 232, 221);
    t.ink = rgb(26, 23, 20);
    t.soft = rgb(72, 64, 57);
    t.faint = rgb(124, 113, 103);
    t.rule = rgb(214, 205, 190);
    t.rubric = rgb(139, 30, 22);
    t.wash = rgb(139, 30, 22, 0.09f);
    t.mark = rgb(196, 148, 42, 0.30f);
    return t;
}

Theme darkTheme() {
    if (classicPalette) return classicTheme(true);
    Theme t;
    t.paper = rgb(9, 8, 8);
    t.raised = rgb(18, 16, 15);
    t.ink = rgb(238, 231, 218);
    t.soft = rgb(188, 178, 163);
    t.faint = rgb(124, 114, 102);
    t.rule = rgb(44, 38, 33);
    t.rubric = rgb(222, 72, 44);
    t.wash = rgb(222, 72, 44, 0.16f);
    t.mark = rgb(214, 168, 60, 0.26f);
    return t;
}

Theme mixTheme(const Theme& a, const Theme& b, float t) {
    Theme r;
    r.paper = mix(a.paper, b.paper, t);
    r.raised = mix(a.raised, b.raised, t);
    r.ink = mix(a.ink, b.ink, t);
    r.soft = mix(a.soft, b.soft, t);
    r.faint = mix(a.faint, b.faint, t);
    r.rule = mix(a.rule, b.rule, t);
    r.rubric = mix(a.rubric, b.rubric, t);
    r.wash = mix(a.wash, b.wash, t);
    r.mark = mix(a.mark, b.mark, t);
    return r;
}

Affine Affine::rotate(float degrees, Point at) {
    float r = degrees * 3.14159265358979323846f / 180.0f;
    float c = std::cos(r), s = std::sin(r);
    return Affine{c, s, -s, c, at.x - c * at.x + s * at.y, at.y - s * at.x - c * at.y};
}

Affine operator*(const Affine& m, const Affine& n) {
    return Affine{m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d, m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d, m.x * n.a + m.y * n.c + n.x, m.x * n.b + m.y * n.d + n.y};
}

int Gfx::hitTest(const Layout& layout, float x, float y, bool* inside) {
    TextHit h = hit(layout, x, y);
    if (inside) *inside = h.inside;
    return h.position;
}

void Gfx::label(std::wstring_view text, const TextStyle& style, float x, float y, float maxWidth, const Color& c) {
    this->text(layout(text, style, maxWidth), x, y, c);
}

}
