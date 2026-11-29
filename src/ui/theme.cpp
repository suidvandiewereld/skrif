#include "gfx.h"
#include <cmath>

namespace skrif {

Theme lightTheme() {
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
    Theme t;
    t.paper = rgb(17, 15, 13);
    t.raised = rgb(25, 22, 19);
    t.ink = rgb(229, 221, 208);
    t.soft = rgb(184, 174, 160);
    t.faint = rgb(128, 118, 106);
    t.rule = rgb(48, 42, 36);
    t.rubric = rgb(204, 78, 62);
    t.wash = rgb(204, 78, 62, 0.14f);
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
