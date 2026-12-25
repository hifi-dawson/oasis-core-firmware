#ifndef TRANSFERSERVER_H
#define TRANSFERSERVER_H

#include <stddef.h>

// What Wi-Fi transfer puts right around the firmware's own server and upload
// program (wifitransfer.c runs them).
//
// thttpd 2.29, which SonixOS has in place of the stock 2.27, was built with
// thttpd's default config.h, whose CGI_TIMELIMIT ends every program the server
// runs after 30 seconds: cgi_kill() sends it SIGINT, and SIGKILL five seconds
// later. The stock one has no such limit. An upload is such a program, so one
// of more than 30 seconds always failed, at about 150 MB on a good network. A
// download is another.
//
// The server is in the system image, so a copy of it is run instead, in which
// cgi_kill() returns at once. The limit is not made longer: thttpd counts it by
// the clock on the wall, which the player sets once it has a network.

// Makes cgi_kill() do nothing in a thttpd held in memory: its first two words
// become a return, and nothing else changes. 1 when done, 0 when the program
// has no limit in it, -1 when it has one that is not as known here, and is left
// as it was.
int transferserver_lift(unsigned char *elf, size_t size);

// The server to run: `copy`, written without the limit, where `firmware` has
// one; `firmware` itself where it has none or the copy cannot be made. The file
// is to keep the server's name, which is how it is found and ended.
const char *transferserver_program(const char *firmware, const char *copy);

// Removes the copy and its directory, once the servers run.
void transferserver_forget(const char *copy);

// Removes what cut-off uploads left on the card, and says how many. The upload
// program (the CGIC library's) gathers a file as "cgic" and six letters or
// digits at the card's root, and moves it into place once it is whole. One that
// is ended first leaves it there. Only files of exactly such a name, and only at
// the root. Not to be called with an upload under way.
int transferserver_sweep(const char *card);

// Ends an upload program whose sender has gone, and removes the file it was
// gathering; says how many. HiBy's upload.cgi does not notice the end of what it
// reads: it goes round asking for more, at nearly the whole of a single core,
// for as long as it is let. thttpd's limit used to end it.
//
// Such a one is told by what it does: for some seconds its file has not grown
// while it was at work all along. One whose sender is only slow waits, and uses
// nothing. To be called every second or so while the server runs, always from
// the same thread.
int transferserver_end_stuck(const char *card);

#endif /* TRANSFERSERVER_H */
