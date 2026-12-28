// unit-sources: src/ndless/touch.c
// unit-flags: -Isrc/ndless
/* The touchpad as keys (src/ndless/touch.h): a finger that clicks, slides and lifts, on a pad of the calculator's
 * size (2328 x 1691). */
#include "unit.h"
#include "touch.h"

enum { W = 2328, FAR = W / 8, UP = 0x10000, RIGHT = 0x40000, DOWN = 0x100000, LEFT = 0x400000, CLICK = 2,
       S_UP = 0x10, S_DOWN = 0x20, S_LEFT = 0x40, S_RIGHT = 0x80 };
static touch_t t;
static uint32_t arrows, more;

static void look(int contact, int pressed, unsigned clicked, int x, int y, int ways, unsigned own)
{
  touch_in in = { contact, pressed, clicked, x, y, W };
  touch_look(&t, &in, ways, own, &arrows, &more);
}
static void land(int x, int y) { memset(&t, 0, sizeof t); look(1, 0, 0, x, y, 8, 0); look(1, 0, 0, x, y, 8, 0); }
static void at(int x, int y) { look(1, 0, 0, x, y, 8, 0); }

int main(void)
{
  static const struct { unsigned clicked; uint32_t arrows, corner; } click[] = {
    { TOUCH_UP, UP, 0 }, { TOUCH_DOWN, DOWN, 0 }, { TOUCH_LEFT, LEFT, 0 }, { TOUCH_RIGHT, RIGHT, 0 }, { 0, CLICK, 0 },
    { TOUCH_UP | TOUCH_LEFT, UP | LEFT, 1 }, { TOUCH_UP | TOUCH_RIGHT, UP | RIGHT, 2 },
    { TOUCH_DOWN | TOUCH_LEFT, DOWN | LEFT, 4 }, { TOUCH_DOWN | TOUCH_RIGHT, DOWN | RIGHT, 8 } };
  unsigned i, own;

  /* clicks: an edge is its arrow; a corner both and its own key, or that alone once the player set it */
  for (i = 0; i < sizeof click / sizeof click[0]; i++)
    for (own = 0; own < 16; own++)
    {
      memset(&t, 0, sizeof t);
      look(1, 1, click[i].clicked, 100, 100, 8, own);
      CHECK_EQ(arrows, (own & click[i].corner) ? 0 : click[i].arrows);
      CHECK_EQ(more, click[i].corner);
      CHECK_EQ(touch_swiped(&t), 0);
      look(0, 0, 0, 0, 0, 8, own);
      CHECK_EQ(arrows | more, 0);
      CHECK_EQ(touch_swiped(&t), 0);
    }

  /* a finger that rests, or moves less than an eighth of the pad, is nothing */
  land(1000, 800);
  at(1000 + FAR - 2, 800);
  CHECK_EQ(more, 0);
  look(0, 0, 0, 0, 0, 8, 0);
  CHECK_EQ(touch_swiped(&t), 0);

  /* the first look's place doesn't count: a finger still landing */
  memset(&t, 0, sizeof t);
  at(0, 0);
  at(1000, 800);
  at(1000, 800);
  CHECK_EQ(more, 0);

  /* each way, held while the finger stays, over when it lifts; and said once then */
  {
    static const struct { int dx, dy; uint32_t keys; } go[] = {
      { 1, 0, S_RIGHT }, { -1, 0, S_LEFT }, { 0, 1, S_UP }, { 0, -1, S_DOWN },
      { 1, 1, S_RIGHT | S_UP }, { 1, -1, S_RIGHT | S_DOWN }, { -1, 1, S_LEFT | S_UP }, { -1, -1, S_LEFT | S_DOWN } };
    for (i = 0; i < 8; i++)
    {
      land(1100, 850);
      at(1100 + go[i].dx * (FAR + 5), 850 + go[i].dy * (FAR + 5));
      CHECK_EQ(more, go[i].keys);
      CHECK_EQ(arrows, 0);
      at(1100 + go[i].dx * (FAR + 5), 850 + go[i].dy * (FAR + 5));
      CHECK_EQ(more, go[i].keys);
      look(0, 0, 0, 0, 0, 8, 0);
      CHECK_EQ(more, 0);
      CHECK(touch_swiped(&t) >= TOUCH_SWIPE && touch_swiped(&t) <= TOUCH_LAST);
      look(0, 0, 0, 0, 0, 8, 0);
      CHECK_EQ(touch_swiped(&t), 0);
    }
  }

  /* in the menus one way at a time: a crooked swipe to the right is right */
  memset(&t, 0, sizeof t);
  for (i = 0; i < 2; i++)
    look(1, 0, 0, 1000, 800, 4, 0);
  look(1, 0, 0, 1400, 1100, 4, 0);
  CHECK_EQ(more, S_RIGHT);
  look(0, 0, 0, 0, 0, 4, 0);
  CHECK_EQ(touch_swiped(&t), TOUCH_SWIPE + 3);

  /* back the other way without lifting: about as far as the swipe took, wherever the finger had got to */
  land(200, 800);
  for (i = 200; i <= 2200; i += 50)
    at((int)i, 800);
  CHECK_EQ(more, S_RIGHT);
  at(2200 - FAR, 800);
  CHECK_EQ(more, 0);
  at(2200 - FAR * 5 / 2, 800);
  CHECK_EQ(more, S_LEFT);

  /* right, then up: through the diagonal, to up alone */
  land(200, 200);
  for (i = 200; i <= 1200; i += 50)
    at((int)i, 200);
  for (i = 200; i <= 1500; i += 50)
  {
    at(1200, (int)i);
    CHECK(more == S_RIGHT || more == (S_RIGHT | S_UP) || more == S_UP);
  }
  CHECK_EQ(more, S_UP);

  /* a finger that trembles where a swipe begins holds it, or doesn't: it never flickers */
  land(1000, 800);
  at(1000 + FAR + 10, 800);
  for (i = 0; i < 40; i++)
  {
    at(1000 + FAR + (i & 1 ? 30 : -30), 800);
    CHECK_EQ(more, S_RIGHT);
  }

  /* a click ends a swipe, and is not one when the finger lifts after it */
  land(1000, 800);
  at(1500, 800);
  CHECK_EQ(more, S_RIGHT);
  look(1, 1, TOUCH_RIGHT, 1500, 800, 8, 0);
  CHECK_EQ(more, 0);
  CHECK_EQ(arrows, RIGHT);
  look(1, 0, 0, 1500, 800, 8, 0);
  CHECK_EQ(more | arrows, 0);
  look(0, 0, 0, 0, 0, 8, 0);
  CHECK_EQ(touch_swiped(&t), 0);

  /* a pad that says no width, and any place at all */
  {
    touch_in none = { 1, 0, 0, 500, 500, 0 };
    uint32_t seed = 1;
    for (i = 0; i < 4; i++)
      touch_look(&t, &none, 8, 0, &arrows, &more);
    CHECK_EQ(arrows | more, 0);
    for (i = 0; i < 200000; i++)
    {
      seed = seed * 1103515245u + 12345u;
      look(seed >> 30 != 0, (seed >> 27 & 7) == 0, seed >> 20 & 15, seed >> 3 & 0xFFFF, seed >> 9 & 0xFFFF, seed & 4096 ? 8 : 4, seed >> 13 & 15);
      CHECK((more & (S_UP | S_DOWN)) != (S_UP | S_DOWN) && (more & (S_LEFT | S_RIGHT)) != (S_LEFT | S_RIGHT));
    }
  }
  return unit_done();
}
