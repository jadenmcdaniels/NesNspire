/* The device layer's on-screen sentences in NesNspire's words (dev_words.c). */
#ifndef DEV_WORDS_H
#define DEV_WORDS_H

/* text as the player reads it: NesNspire's sentence for one of gpSP's, else text itself. NULL stays NULL. The
 * answer lasts until the next call. */
const char *dev_words(const char *text);

/* The table, for its test: gpSP's sentence i ("*" for a name or what follows it) and NesNspire's. 0: no such line. */
int dev_words_line(int i, const char **from, const char **to);

#endif
