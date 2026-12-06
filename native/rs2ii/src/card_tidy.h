#ifndef OASIS_CARD_TIDY_H
#define OASIS_CARD_TIDY_H
/* The card after a computer has put Oasis's side of it back (D293): Oasis Core for Mac and for Windows write each
 * file as ".<name>.oasis-partial" beside its place and rename it once its SHA-256 checks out, and put a backup back
 * as "Oasis Backups/.making <name>", named once whole (sync-spec, "Putting back"). A put-back cut short (the card
 * pulled, the cable gone) leaves those behind. At a start with the card, before anything reads it, they are taken
 * away: ".*.oasis-partial" files at the top of the card (firmware files), in .oasis (device.json) and its settings*
 * folders, anywhere in Oasis Backups and in the M1 Plus's oasis folder (the places a put-back writes); unfinished
 * ".making " backups; and the ".part" files Oasis's own settings copy can leave in .oasis/settings*. Nothing else is touched: no music folder, and not the computer's own
 * .oasis-sync, which the computer tidies at its next sync. A whole backup is looked through once, at the first start
 * that finds it, and then noted in .oasis/tidied-backups.txt, as nothing writes into it afterwards (D311). Plain C.
 * Returns how many were taken away. */
int card_tidy(const char *card_root);
#endif
