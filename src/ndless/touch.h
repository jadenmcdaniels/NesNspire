/* The touchpad as keys: its four edges and its middle are the keypad's own arrows and click; its corners and a swipe
 * in each direction are keys too, numbered after the keypad's 128, so Settings > Keys can set them. No hardware here:
 * nes_platform.cpp reads the pad (tests/unit/touch_test.c moves a finger). */
#ifndef NES_TOUCH_H
#define NES_TOUCH_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Directions, a bit each, in the order of the swipes' keys */
enum { TOUCH_UP = 1, TOUCH_DOWN = 2, TOUCH_LEFT = 4, TOUCH_RIGHT = 8 };
/* The keys' numbers: the corners up left, up right, down left, down right; then the swipes up, down, left, right */
#define TOUCH_CORNER 129
#define TOUCH_SWIPE  133
#define TOUCH_LAST   136

/* What the pad says: a finger is on it, and where (x to the right, y up, width: x's range); it is clicked, and on which
 * edge, or two for a corner (none: the middle). */
typedef struct { int contact, pressed; unsigned clicked; int x, y, width; } touch_in;
/* What is kept between two looks. Zeros to begin with. */
typedef struct { int looks, x0, y0; unsigned dirs, done; } touch_t;

/* A look at the pad. *arrows: the arrows' and the click's bits in the keypad's fourth word; *more: the keys from
 * TOUCH_CORNER up, a bit each.
 * A clicked corner is its two arrows as well, unless the player set it as a key (own: a bit a corner).
 * A swipe is held from when the finger has moved an eighth of the pad's width until it lifts, stops short or clicks;
 * it turns with the finger, which need not go back to where it began. ways 8: two at once for a diagonal (a game);
 * 4: the nearer one alone (the menus). */
void touch_look(touch_t *t, const touch_in *in, int ways, unsigned own, uint32_t *arrows, uint32_t *more);
/* The swipe that ended with the last look, the finger lifted: its key's number, or 0. (A key to set is taken here: a
 * finger that slides on its way to a click is no swipe.) */
int touch_swiped(const touch_t *t);

#ifdef __cplusplus
}
#endif
#endif
