/* The device layer's on-screen sentences in NesNspire's words. The files that say them are gpSP's, byte for byte
 * (README.md), so they stay as they are and what they say is put in plain words here, on its way to the screen. The
 * log keeps gpSP's sentences. tests/unit/dev_words_test.c checks that each sentence at the left is still in the
 * files, and that each at the right fits its place. */
#include "dev_words.h"
#include <stdio.h>
#include <string.h>

/* "*" first: any name, then this; "*" last: this, then anything (which is dropped). */
static const struct { const char *from, *to; } words[] = {
  /* USB sound (nspire_audio.c) */
  { "USB audio: the adapter takes no sound", "The USB audio adapter isn't responding." },
  { "USB audio idle (Output Bluetooth)", "Sound is playing over Bluetooth." },
  { "USB audio stopped; unplug and reconnect", "USB audio stopped. Unplug it and try again." },
  { "USB sound: not supported (USB Audio 2 device)", "This USB audio device isn't supported." },
  { "USB sound: this device isn't supported", "This USB audio device isn't supported." },
  /* the USB drive (nspire_drive.c) */
  { "Plug in a USB drive (into the adapter or a USB hub)", "Plug in a USB drive." },
  { "USB drive removed; game is in memory", "USB drive removed. You can keep playing." },
  { "This USB game must fit entirely in memory. Close open documents, or copy it to the calculator and try again.",
    "There isn't enough free memory for this game. Close any open documents and try again." },
  /* the Bluetooth page (nspire_bt_page.c, nspire_padstatus.h) */
  { "Other headphones are in use.", "Other headphones are already connected." },
  { "Two controllers are in already.", "Two controllers are already connected." },
  { "This build can't connect LE controllers.", "This controller isn't supported." },
  { "This dongle can't connect LE controllers.", "Your dongle doesn't support this controller." },
  { "This dongle can't connect LE devices.", "Your dongle doesn't support this device." },
  { "Only controllers and headphones connect.", "Only controllers and headphones can connect." },
  { "Hub lost power: use a powered hub.", "The USB hub lost power. Use a powered hub." },
  { "Too much on the hub: Bluetooth only listens.", "Not enough power. Unplug something." },
  { "Bluetooth stopped: the dongle failed.", "The Bluetooth dongle stopped working." },
  { "A hub is in: its devices take up to 15 s.", "Checking the USB hub. Can take 15 seconds." },
  { "Plug a USB Bluetooth dongle in.", "Plug in a USB Bluetooth dongle." },
  { "Dock power off. Replug OTG with the dongle.", "No power. Unplug the adapter and try again." },
  /* the message line: Bluetooth (nspire_bt_glue.c) */
  { "Bluetooth: dongle unplugged", "Bluetooth dongle unplugged" },
  { "Bluetooth dongle stopped answering: restarting it", "Restarting the Bluetooth dongle..." },
  { "Bluetooth dongle stopped answering: replug it", "Bluetooth stopped. Replug the dongle." },
  { "Bluetooth: the dongle's firmware file is missing", "The dongle's firmware file is missing." },
  { "Bluetooth: restarting the dongle", "Restarting the Bluetooth dongle..." },
  { "Bluetooth stopped: see Settings > Bluetooth", "Bluetooth stopped. See Settings > Bluetooth." },
  { "Two controllers in already: *", "Two controllers are already connected." },
  { "* didn't answer: in pairing mode?", " didn't answer. In pairing mode?" },
  { "* refused the pairing", " wouldn't pair." },
  { "*: replug the Bluetooth dongle", " failed. Replug the dongle." },
  { "* dropped the link", " disconnected." },
  { "*: not a controller or headphones", " isn't a controller or headphones." },
  /* the message line: USB controllers and hubs (nspire_usbpad_glue.c, nspire_padstatus.h, nspire_usbquiet.h) */
  { "USB device in: connecting...", "Connecting USB device..." },
  { "USB hub: connecting...", "Connecting USB hub..." },
  { "A hub device didn't start: try another port", "Hub device didn't start. Try another port." },
  { "Hub draws too much current: use a powered hub", "The hub needs more power. Use a powered hub." },
  { "Hub needs its own power, or fewer devices", "The hub needs more power. Use a powered hub." },
  { "Hub lost power, restarted it. A powered hub helps", "The hub lost power. Try a powered hub." },
  { "USB hub stopped answering: restarted it", "Restarted the USB hub." },
  { "USB hub still dead: unplug it and plug it back in", "The USB hub stopped. Unplug it and try again." },
  { "USB problem: Settings > Controller", "USB problem. Unplug it and plug it back in." },
  { "*: plug it straight in, not the hub", " needs to be plugged in directly." },
  { "Controller needs more power: try a powered hub", "Not enough power. Try a powered hub." },
  { "Waiting for USB to settle...", "Waiting for USB..." },
};
#define WORDS ((int)(sizeof(words) / sizeof(words[0])))

int dev_words_line(int i, const char **from, const char **to)
{
  if (i < 0 || i >= WORDS)
    return 0;
  *from = words[i].from;
  *to = words[i].to;
  return 1;
}

const char *dev_words(const char *text)
{
  static char named[96];
  size_t length = text ? strlen(text) : 0;
  int i;

  for (i = 0; text && i < WORDS; i++)
  {
    const char *from = words[i].from;
    size_t n = strlen(from);
    if (from[0] == '*')
    {
      n--;
      if (length > n && !strcmp(text + length - n, from + 1))
      {
        snprintf(named, sizeof(named), "%.*s%s", (int)(length - n), text, words[i].to);
        return named;
      }
    }
    else if (from[n - 1] == '*' ? !strncmp(text, from, n - 1) : !strcmp(text, from))
      return words[i].to;
  }
  return text;
}
