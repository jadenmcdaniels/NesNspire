/* The touchpad as keys (touch.h). */
#include "touch.h"

static int root(int32_t v)   /* the whole part of a square root */
{
  int32_t r = 0, bit = 1 << 14;
  for (; bit; bit >>= 1)
    if ((r + bit) * (r + bit) <= v)
      r += bit;
  return (int)r;
}

/* (a place that is no place, as a pad may say once, squares to what fits all the same) */
static int bound(int d) { return d > 16000 ? 16000 : d < -16000 ? -16000 : d; }

static unsigned swipe(touch_t *t, const touch_in *in, int ways)
{
  const int far = in->width / 8, near = far * 5 / 8, reach = far * 5 / 4;
  int dx, dy, ax, ay, d;
  unsigned dirs = 0;

  if (!in->contact || in->pressed || far <= 0)
  {
    t->looks = 0;   /* (a click starts over from where the finger then is) */
    return 0;
  }
  if (t->looks < 2)
  {
    /* (the second look, not the first: a finger still landing says a place of its own) */
    t->looks++;
    t->x0 = in->x;
    t->y0 = in->y;
    return 0;
  }
  dx = bound(in->x - t->x0);
  dy = bound(in->y - t->y0);
  ax = dx < 0 ? -dx : dx;
  ay = dy < 0 ? -dy : dy;
  d = root((int32_t)dx * dx + (int32_t)dy * dy);
  /* begun at far, held down to near: a finger that rests doesn't flicker */
  if (d < (t->dirs ? near : far))
    return 0;
  /* eight ways: a direction from 22 degrees of it (tan 22 = 2/5); four: the longer side's */
  if (ways == 8 ? ax * 5 > ay * 2 : ax >= ay)
    dirs |= dx > 0 ? TOUCH_RIGHT : TOUCH_LEFT;
  if (ways == 8 ? ay * 5 > ax * 2 : ay > ax)
    dirs |= dy > 0 ? TOUCH_UP : TOUCH_DOWN;
  /* the place it is measured from follows at arm's length, so turning back is as short as beginning was */
  if (d > reach)
  {
    t->x0 = in->x - dx * reach / d;
    t->y0 = in->y - dy * reach / d;
  }
  return dirs;
}

void touch_look(touch_t *t, const touch_in *in, int ways, unsigned own, uint32_t *arrows, uint32_t *more)
{
  unsigned c = in->pressed ? in->clicked : 0, was = t->dirs;

  *arrows = 0;
  *more = 0;
  if ((c & (TOUCH_UP | TOUCH_DOWN)) && (c & (TOUCH_LEFT | TOUCH_RIGHT)))
  {
    unsigned corner = 1u << ((c & TOUCH_DOWN ? 2 : 0) + (c & TOUCH_RIGHT ? 1 : 0));
    *more |= corner;
    if (own & corner)
      c = 0;
  }
  if (c & TOUCH_UP)    *arrows |= 0x00010000;
  if (c & TOUCH_RIGHT) *arrows |= 0x00040000;
  if (c & TOUCH_DOWN)  *arrows |= 0x00100000;
  if (c & TOUCH_LEFT)  *arrows |= 0x00400000;
  if (in->pressed && !in->clicked)
    *arrows |= 0x00000002;
  t->dirs = swipe(t, in, ways);
  *more |= (uint32_t)t->dirs << (TOUCH_SWIPE - TOUCH_CORNER);
  t->done = !in->contact && !in->pressed ? was : 0;
}

int touch_swiped(const touch_t *t)
{
  int i;
  for (i = 0; i < 4; i++)
    if (t->done >> i & 1)
      return TOUCH_SWIPE + i;
  return 0;
}
