// Which build orders of a small cabinet are physically possible? Parts are unions of integer boxes
// (mm). A part can be added when it can travel in a straight line from far away without hitting
// placed parts.
#include <algorithm>
#include <array>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>
using namespace std;
struct Box {
  array<int, 3> lo, hi;
};
struct Part {
  string name;
  vector<Box> solid;
};

bool overlap(const Box& a, const Box& b) {
  for (int i = 0; i < 3; i++)
    if (a.hi[i] <= b.lo[i] || b.hi[i] <= a.lo[i]) return false;
  return true;
}
vector<Box> cut(const vector<Box>& in, const Box& c) {
  vector<Box> out;
  for (Box b : in) {
    if (!overlap(b, c)) {
      out.push_back(b);
      continue;
    }
    for (int i = 0; i < 3; i++) {
      if (b.lo[i] < c.lo[i]) {
        Box p = b;
        p.hi[i] = c.lo[i];
        out.push_back(p);
        b.lo[i] = c.lo[i];
      }
      if (b.hi[i] > c.hi[i]) {
        Box p = b;
        p.lo[i] = c.hi[i];
        out.push_back(p);
        b.hi[i] = c.hi[i];
      }
    }
  }
  return out;
}
bool touches(const Part& a, const Part& b) {
  for (Box p : a.solid) {
    for (int i = 0; i < 3; i++) {
      Box g = p;
      g.lo[i]--;
      g.hi[i]++;
      for (auto& q : b.solid)
        if (overlap(g, q)) return true;
    }
  }
  return false;
}
const char* DIR[] = {"from the left", "from the right", "from the front",
                     "from the back", "from below",     "from above"};
bool blocked(const Part& a, const Part& b, int d) {  // b stops a from arriving along d
  for (Box p : a.solid) {
    (d % 2 ? p.hi : p.lo)[d / 2] = d % 2 ? 100000 : -100000;
    for (auto& q : b.solid)
      if (overlap(p, q)) return true;
  }
  return false;
}
// The part turned half a circle about the vertical axis through its own centre.
Part turned(const Part& p) {
  Box all = p.solid[0];
  for (auto& b : p.solid)
    for (int i = 0; i < 3; i++) {
      all.lo[i] = min(all.lo[i], b.lo[i]);
      all.hi[i] = max(all.hi[i], b.hi[i]);
    }
  Part q = p;
  for (auto& b : q.solid)
    for (int i = 0; i < 2; i++) {
      int lo = all.lo[i] + all.hi[i] - b.hi[i], hi = all.lo[i] + all.hi[i] - b.lo[i];
      b.lo[i] = lo;
      b.hi[i] = hi;
    }
  return q;
}
long volume(const vector<Box>& v) {
  long t = 0;
  for (auto& b : v) t += 1L * (b.hi[0] - b.lo[0]) * (b.hi[1] - b.lo[1]) * (b.hi[2] - b.lo[2]);
  return t;
}
bool same(const Part& a, const Part& b) {
  auto rest = a.solid;
  for (auto& c : b.solid) rest = cut(rest, c);
  return volume(rest) == 0;
}

int main(int argc, char**) {
  bool centred = argc > 1;  // any argument: tongues centred on the shelf, a common shortcut
  int t0 = centred ? 40 : 50, t1 = centred ? 240 : 250;
  Box sockL{{5, 100, 10}, {15, 200, 20}}, sockR{{385, 100, 10}, {395, 200, 20}};
  Box topL{{5, 100, 580}, {15, 200, 590}}, topR{{385, 100, 580}, {395, 200, 590}};
  auto side = [&](int x0, int in0, Box bottom, Box top) {
    vector<Box> s{{{x0, 0, 20}, {x0 + 20, 300, 580}}};
    s = cut(s, {{in0, t0, 300}, {in0 + 10, t1, 320}});   // pocket for the shelf
    s = cut(s, {{in0, 285, 20}, {in0 + 10, 290, 580}});  // groove for the back panel
    s.push_back(bottom);
    s.push_back(top);
    return s;
  };
  vector<Part> P{{"bottom", cut(cut({{{0, 0, 0}, {400, 300, 20}}}, sockL), sockR)},
                 {"left side", side(0, 10, sockL, topL)},
                 {"right side", side(380, 380, sockR, topR)},
                 {"shelf", cut({{{20, 0, 300}, {380, 280, 320}},
                                {{10, t0, 300}, {20, t1, 320}},
                                {{380, t0, 300}, {390, t1, 320}}},
                               {{180, 265, 300}, {220, 280, 320}})},  // cable cut-out at the back
                 {"back panel", {{{10, 285, 20}, {390, 290, 580}}}},
                 {"top", cut(cut({{{0, 0, 580}, {400, 300, 600}}}, topL), topR)}};
  int n = P.size();
  for (int a = 0; a < n; a++)
    for (int b = a + 1; b < n; b++)
      for (auto& p : P[a].solid)
        for (auto& q : P[b].solid)
          if (overlap(p, q)) {
            printf("model error: %s overlaps %s\n", P[a].name.c_str(), P[b].name.c_str());
            return 1;
          }
  auto way = [&](int a, const vector<int>& placed) {
    for (int d : {5, 0, 1, 2, 3, 4})
      if (none_of(placed.begin(), placed.end(), [&](int b) { return blocked(P[a], P[b], d); }))
        return d;
    return -1;
  };
  auto attached = [&](int a, const vector<int>& placed) {
    return placed.empty() ||
           any_of(placed.begin(), placed.end(), [&](int b) { return touches(P[a], P[b]); });
  };
  auto fails = [&](const vector<int>& o) {
    vector<int> placed;
    for (int i = 0; i < n; i++) {
      if (way(o[i], placed) < 0) return i;
      if (!attached(o[i], placed)) return 100 + i;
      placed.push_back(o[i]);
    }
    return -1;
  };
  vector<int> o(n), best;
  iota(o.begin(), o.end(), 0);
  vector<int> guess = o;
  int total = 0, possible = 0, good = 0, bestBelow = 99;
  do {
    total++;
    int f = fails(o);
    vector<int> placed;
    bool motion = true;
    int below = 0;
    for (int a : o) {
      int d = way(a, placed);
      motion &= d >= 0;
      below += d == 4;
      placed.push_back(a);
    }
    possible += motion;
    if (f == -1) {
      good++;
      if (below < bestBelow) {
        bestBelow = below;
        best = o;
      }
    }
  } while (next_permutation(o.begin(), o.end()));
  printf("%d orders, %d without a collision, %d where each part also touches the build\n", total,
         possible, good);
  int f = fails(guess);
  printf("obvious order:");
  for (int a : guess) printf(" %s,", P[a].name.c_str());
  if (f < 0)
    puts(" works");
  else
    printf(" fails at step %d: the %s cannot get in\n", f % 100 + 1,
           P[guess[f % 100]].name.c_str());
  vector<int> placed;
  for (int a : best) {
    int d = way(a, placed);
    printf("  %zu. %s%s%s\n", placed.size() + 1, P[a].name.c_str(), placed.empty() ? "" : " ",
           placed.empty() ? "" : DIR[d]);
    placed.push_back(a);
  }
  for (int a = 0; a < n; a++) {
    Part q = turned(P[a]);
    if (same(P[a], q)) continue;
    bool fits = true;
    for (int b = 0; b < n; b++)
      if (b != a)
        for (auto& p : q.solid)
          for (auto& r : P[b].solid) fits &= !overlap(p, r);
    printf("%s turned back to front: %s\n", P[a].name.c_str(),
           fits ? "FITS, so a customer can build it wrong" : "does not fit, safe");
  }
}
