#ifndef OASIS_FDS_H
#define OASIS_FDS_H
/* Every file this program has open marked to close in the programs it starts (D160). Sonix's decoders
 * open the track without that, and the daemons the R1's radios run outlive Oasis: one that kept a track
 * open kept the card from being let go of, for a computer (D73) or at power off (D76). Run before
 * anything that starts a program, and once a second while Oasis runs alone. */
void fds_kept_from_children(void);
#endif
