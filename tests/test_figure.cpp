// Host tests of src/figure.h: the INI value, and the field (untouched where head and hands join, no folds) over the
// whole range.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/figure.h"

using figure::Figure;
using outfit::Vec3;

static bool same(const Vec3 &a, const Vec3 &b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) < 1e-9; }

int main() {
    Figure f;
    assert(figure::parse("110,95,105", f) && f.bust == 110 && f.waist == 95 && f.hips == 105 && figure::format(f) == "110,95,105");
    assert(!figure::parse("", f) && !figure::parse("110,95", f) && !figure::parse("110,95,105,1", f));
    assert(figure::parse("180,200,200", f) && figure::parse("50,50,50", f));
    assert(!figure::parse("185,100,100", f) && !figure::parse("100,205,100", f) && !figure::parse("100,100,205", f) && !figure::parse("45,100,100", f));
    assert(Figure().plain() && !f.plain());
    // thighs and calves: two more values, written only when shaped
    assert(figure::parse("100,100,100,160,50", f) && f.thighs == 160 && f.calves == 50 && figure::format(f) == "100,100,100,160,50");
    assert(figure::parse("110,95,105", f) && f.thighs == 100 && figure::format(f) == "110,95,105");
    assert(!figure::parse("100,100,100,165,100", f) && !figure::parse("100,100,100,100", f));
    // A mod's own shape lands on the sliders' steps; none, or not a shape, is plain.
    assert(figure::format(figure::brought("152,93,105,110,100")) == "150,95,105,110,100");
    assert(figure::brought("").plain() && figure::brought("900,1,1").plain());

    Figure big{180, 200, 200}, small{50, 50, 50};
    for (const Figure &g : {big, small, Figure{180, 50, 200}, Figure{50, 200, 50}}) {
        // the neck seam, a shoulder, a hand's wrist and a knee stay
        for (Vec3 p : {Vec3{0, 140, -2}, Vec3{15, 138, 0}, Vec3{-60, 140, -1.7}, Vec3{8, 52, -2}})
            assert(std::fabs(figure::moved(p, g).x - p.x) + std::fabs(figure::moved(p, g).y - p.y) + std::fabs(figure::moved(p, g).z - p.z) < 0.05);
        // no folds: points along a ray from a breast's center keep their order
        for (Vec3 dir : {Vec3{0, 0, 1}, Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0.6, 0.3, 0.7}}) {
            double last = -1e9; // the point itself moves: the growth's center lies deeper
            for (double t = 0; t < 14; t += 0.05) {
                Vec3 p{7 + dir.x * t, 126 + dir.y * t, 7 + dir.z * t}, q = figure::moved(p, g);
                double along = (q.x - 7) * dir.x + (q.y - 126) * dir.y + (q.z - 7) * dir.z;
                assert(along > last);
                last = along;
            }
        }
        // and from a buttock's center
        for (Vec3 dir : {Vec3{0, 0, -1}, Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{0.6, -0.3, -0.7}}) {
            double last = -1e9;
            for (double t = 0; t < 26; t += 0.05) {
                Vec3 p{6.5 + dir.x * t, 90 + dir.y * t, -6.5 + dir.z * t}, q = figure::moved(p, g);
                double along = (q.x - 6.5) * dir.x + (q.y - 90) * dir.y + (q.z + 6.5) * dir.z;
                assert(along > last);
                last = along;
            }
        }
        // the cleavage keeps its order across the middle
        for (double z : {7.0, 9.0, 11.0}) {
            double last = -99;
            for (double x = -4; x <= 4; x += 0.05) {
                assert(figure::moved({x, 126, z}, g).x > last);
                last = figure::moved({x, 126, z}, g).x;
            }
        }
        // the back keeps its order
        for (double y = 85; y <= 120; y += 1) {
            double last = -99;
            for (double z = -15; z < 0; z += 0.05) {
                double v = figure::moved({0, y, z}, g).z;
                assert(v > last);
                last = v;
            }
        }
    }
    // the bust grows, the waist narrows, the hips widen
    assert(figure::moved({7, 126, 12}, Figure{130, 100, 100}).z > 12 + 1.4);
    assert(std::fabs(figure::moved({10, 113, -1}, Figure{100, 80, 100}).x - 8) < 1e-6);
    assert(figure::moved({18, 93, -1}, Figure{100, 100, 120}).x > 18.5 && figure::moved({18, 93, -1}, Figure{100, 100, 120}).x < 19.5);
    // the thighs grow round the leg's bone line, the calves too; the knee and the middle between the legs stay
    assert(figure::moved({14, 70, -2}, Figure{100, 100, 100, 150, 100}).x > 16.5 && figure::moved({8.2, 70, -9}, Figure{100, 100, 100, 150, 100}).z < -12);
    assert(figure::moved({13, 30, -2}, Figure{100, 100, 100, 100, 150}).x > 15);
    assert(std::fabs(figure::moved({0, 70, -2}, Figure{100, 100, 100, 160, 160}).x) < 1e-9);
    // the knee follows: 0.8 of the thigh's and calf's mean (160 and 140: 0.8 * 0.5 = 0.4)
    assert(std::fabs(figure::moved({12, 52, -2}, Figure{100, 100, 100, 160, 140}).x - (12 + (12 - 7.3) * 0.4)) < 1e-9);
    assert(same(figure::moved({12, 10, -2}, Figure{100, 100, 100, 160, 160}), {12, 10, -2}));
    // the buttocks grow backward more than sideways; the front of the hips stays; the bust grows
    Figure wide{100, 100, 130};
    assert(figure::moved({6.5, 90, -14}, wide).z < -14 - 2 && same(figure::moved({0, 90, 10}, wide), {0, 90, 10}));
    for (double at : {124.0, 127.5, 129.0}) { // the dome lies on the body's own breast, whatever its height
        const Figure most{180, 100, 100};
        auto grow = [&](double x, double y, double z) { Vec3 q = figure::moved({x, y, z}, most, at); return Vec3{q.x - x, q.y - y, q.z - z}; };
        const double top = grow(5.5, at, 11).z;
        assert(top > 4.5 && top < 5.5);
        for (double y = 112; y < 140; y += 0.25)
            for (double x = 0; x < 18; x += 0.5)
                assert(grow(x, y, 11).z <= top + 1e-9);
        // less all the way out: no flat front; the middle comes along; it grows outward too
        assert(grow(5.5, at + 4, 11).z < top * 0.95 && grow(5.5, at - 4, 11).z < top * 0.9 && grow(10.5, at, 11).z < top * 0.7);
        assert(grow(0, at, 11).z > top * 0.6 && grow(9, at, 10).x > 3.5 && grow(12, at, 6).x > 2.5);
        // the belly and the fold on it stay; the most forward point sinks a little
        for (double x = 0; x <= 16; x += 0.5)
            for (double y = 105; y <= 118.5; y += 0.5)
                assert(same(figure::moved({x, y, 10.2 - 0.037 * x * x}, most, at), {x, y, 10.2 - 0.037 * x * x}));
        assert(grow(5.5, at, 11).y < -1 && grow(5.5, at - 4, 10).y < -0.3 && grow(5.5, at + 4, 11).z < top * 0.95);
        // a normal and its tangent turn with the surface and stay square; they stay where nothing moves
        double n[3] = {0, 0, 1}, t[3] = {0, 1, 0}, back[3] = {0, 0, -1}, side[3] = {1, 0, 0};
        auto to = [&](const Vec3 &p) { return figure::moved(p, most, at); };
        assert(figure::turned(Vec3{5.5, 121, 10}, to, n, t) && n[1] < -0.5 && std::fabs(n[0] * t[0] + n[1] * t[1] + n[2] * t[2]) < 1e-9 && std::fabs(std::hypot(t[0], t[1], t[2]) - 1) < 1e-9);
        assert(!figure::turned(Vec3{0, 126, -12}, to, back, side) && back[2] == -1 && side[0] == 1);
    }
    { // the buttocks too (Ada A's back outline)
        const Figure most{100, 100, 200};
        Vec3 a = figure::moved({6.5, 90, -12.3}, most), b = figure::moved({6.5, 83, -11}, most), c = figure::moved({6.5, 76, -9}, most);
        assert(b.z - (c.z + (a.z - c.z) * (b.y - c.y) / (a.y - c.y)) < -1);
        // a dome: most at y 90.5, less all the way up to the waist and down to the thigh, no shelf under the waist
        double last = 0;
        for (double y = 106; y >= 90.5; y -= 0.5) {
            const double back = -12 - figure::moved({6.5, y, -12}, most).z;
            assert(back >= last && back - last < 0.6);
            last = back;
        }
        assert(last > 6.5 && figure::moved({6.5, 80, -10}, most).z > -10 - last && figure::moved({6.5, 72, -9}, most).z == -9);
        // the sides too: one round curve from the waist to the knee, no point
        double before = 0, slope = 0;
        for (double y = 52; y <= 110; y += 1) {
            const double wide = figure::moved({17, y, 0}, most).x - 17;
            assert(y == 52 || std::fabs(wide - before - slope) < 0.14);
            slope = y == 52 ? 0 : wide - before, before = wide;
        }
        assert(figure::moved({17, 86, 0}, most).x > 22 && figure::moved({15, 72, 0}, most).x > 17);
    }
    // nothing turns inside out anywhere in the trunk
    for (const Figure &g : {Figure{50, 100, 100}, Figure{180, 100, 100}, Figure{100, 100, 50}, Figure{100, 100, 200}})
        for (double at : {124.0, 127.5, 129.0})
        for (double x = 0; x <= 20; x += 0.5)
            for (double y = 70; y <= 140; y += 0.5)
                for (double z = -20; z <= 20; z += 0.5) {
                    const double h = 0.01;
                    Vec3 o = figure::moved({x, y, z}, g, at), i = figure::moved({x + h, y, z}, g, at), j = figure::moved({x, y + h, z}, g, at), k = figure::moved({x, y, z + h}, g, at);
                    double A[3] = {i.x - o.x, i.y - o.y, i.z - o.z}, B[3] = {j.x - o.x, j.y - o.y, j.z - o.z}, C[3] = {k.x - o.x, k.y - o.y, k.z - o.z};
                    double det = A[0] * (B[1] * C[2] - B[2] * C[1]) - A[1] * (B[0] * C[2] - B[2] * C[0]) + A[2] * (B[0] * C[1] - B[1] * C[0]);
                    if (det <= 0)
                        printf("folds at %.1f %.1f %.1f (%s)\n", x, y, z, figure::format(g).c_str()), assert(false);
                }
    // the bust grows forward, its upper side a little, and the front between the breasts comes along; where the arm joins it stays
    assert(figure::moved({0, 126, 11}, Figure{180, 100, 100}).z > 11 + 2.4 && figure::moved({0, 126, 11}, Figure{180, 100, 100}).x == 0);
    assert(figure::moved({7, 126, 13.5}, Figure{180, 100, 100}).z > 13.5 + 4 && figure::moved({7, 133, 8}, Figure{180, 100, 100}).y < 133 && figure::moved({7, 133, 8}, Figure{180, 100, 100}).z > 8 + 1.2);
    for (Vec3 p : {Vec3{15, 128, 0}, Vec3{15, 132, -2}, Vec3{14, 134, -4}, Vec3{15, 124, 2}})
        assert(std::fabs(figure::moved(p, Figure{180, 100, 100}).x - p.x) < 0.1);
    assert(same(figure::moved({6.5, 126, 12}, Figure()), {6.5, 126, 12}));
    // a leg's ring: as it is for the plain figure, half as wide again for a 150 % calf's outer half, wider at the hips
    assert(std::fabs(figure::leg_growth(Figure(), 72, 7.4) - 1) < 1e-9);
    assert(figure::leg_growth(Figure{100, 100, 100, 100, 150}, 30, 4) > 1.3 && std::fabs(figure::leg_growth(Figure{100, 100, 100, 100, 150}, 82, 8) - 1) < 0.01);
    assert(figure::leg_growth(Figure{100, 100, 160}, 88, 8.6) > 1.1 && figure::leg_growth(Figure{100, 100, 100, 70}, 72, 7.4) < 0.9);
    { // a costume mod's own body: every other file stays the mod's, the game's names included; a body that does not read fails
        std::vector<ArcEntry> mod(3);
        mod[0].path = "data\\chara\\pl\\pl0500\\model\\pl0590_dress_BM", mod[0].type = kTexType;
        mod[1].path = "data\\chara\\pl\\pl0500\\model\\pl0590", mod[1].type = kModelType;
        mod[2].path = "soft\\chara\\pl\\pl0590", mod[2].type = outfit::kSoftType;
        outfit::Sources src;
        src.tables = {&mod};
        outfit::Plan plan;
        std::string why;
        assert(!figure::plan_shaped(plan, src, [](int, size_t, std::vector<uint8_t> &) { return false; }, Figure{120, 100, 100}, why) && !why.empty());
        assert(plan.size() == 1 && plan[""].size() == 3);
        for (size_t i = 0; i < 3; i++)
            assert(plan[""][i].source == 0 && plan[""][i].index == i && plan[""][i].entry.path == mod[i].path);
        assert(figure::shapeable(1) && figure::shapeable(5) && figure::shapeable(6) && !figure::shapeable(0) && !figure::shapeable(2));
    }
    puts("test_figure: ok");
}
