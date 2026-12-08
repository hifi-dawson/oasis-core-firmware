#ifndef OASIS_UPDATE_ONLINE_SONIX_H
#define OASIS_UPDATE_ONLINE_SONIX_H
/* The player's update over Wi-Fi on the player itself (D336 to D339): update_online.c's host, through Sonix's HTTPS
 * client, clock and Oasis's radios. Sonix build, Oasis alone, a player with Wi-Fi only. */
#include <stdbool.h>

/* Mozilla's list written to Oasis's folder once, and named as the one HTTPS trusts (D337): before Wi-Fi first comes
 * up, as Sonix's TLS loads its list once and keeps a failure. */
void oasis_online_certificates(void);
/* Started with the session, its card and the Over Wi-Fi setting: oasis_online is then set. */
void oasis_online_begin(const char *card, int automatic);
/* Each pass of the session: what the thread may read of the player, and a check by itself when one is due. */
void oasis_online_poll(bool card_free, int battery, bool charging);
/* The thread out before the card goes: the session's end, which a lend, a format or a restore comes through. */
void oasis_online_end(void);
#endif
