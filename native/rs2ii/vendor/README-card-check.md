# The card checkers (Check card)

Two checkers, compiled into Oasis and run as a child process by `src/card_check.c`. Their files are as they come; only
`exfatprogs/config.h`, `dosfstools/config.h` and `dosfstools/version.h` are Oasis Core's, standing in for what each
package's `configure` makes.

## exfatprogs 1.4.5 (`exfatprogs/`)

- From `https://github.com/exfatprogs/exfatprogs/releases/download/1.4.5/exfatprogs-1.4.5.tar.gz`, SHA-256
  `51b7e06691c583a35f5cc51a346843ffe3a68324dbe1c8beeaa34ac1d61dba81`, the same as the release's own `.sha256` file and
  GitHub's digest. Its signature, `exfatprogs-1.4.5.tar.gz.asc`, is good from "Hyunchul Lee (Exfatprogs Release Signing
  Key)", key `D58529CC5376E36D6E1E6F6234F230FAF78E48D3` (read 2026-12-16).
- Kept: `fsck/` (`fsck.c`, `fsck.h`, `repair.c`, `repair.h`), `lib/` (`libexfat.c`, `exfat_fs.c`, `exfat_dir.c`,
  `utils.c`, `crc.c`, the sources `lib/Makefile.am` builds `libexfat.a` from), `include/`, `COPYING` and `NEWS`.
- Licence: every file kept says `SPDX-License-Identifier: GPL-2.0-or-later`. `COPYING` is GPL v2.
- Left out: the other tools (mkfs, tune, label, dump, exfat2img, dosattr), the tests, the build system and the manuals.

## dosfstools 4.2 (`dosfstools/`)

- From `https://github.com/dosfstools/dosfstools/releases/download/v4.2/dosfstools-4.2.tar.gz`, SHA-256
  `64926eebf90092dca21b14259a5301b7b98e7b1943e8a201c7d726084809b527`. Its signature, `dosfstools-4.2.tar.gz.sig`, is
  good from "Andreas Bombe", key `FDF277140B6DF9E8CDC8A9823164705B1DA31D4C` (read 2026-12-16).
- Kept: the sources `src/Makefile.am` builds `fsck.fat` from (`fsck.fat.c`, `check.c`, `file.c`, `lfn.c`, `boot.c`,
  `common.c`, `fat.c`, `io.c`, `charconv.c` and their headers, `msdos_fs.h`, `endian_compat.h`) and `COPYING`.
- Licence: each file kept says GPL version 3 or later, but `endian_compat.h`, which has no notice of its own and comes
  under the package's `COPYING` (GPL v3).
- Built without iconv: names are read in the code pages built into `charconv.c`. Left out: mkfs.fat, fatlabel, the
  tests, the build system and the manuals.

## How they are built

Each package's files are compiled with its `main` renamed (`-Dmain=card_check_exfat_main`, `-Dmain=card_check_fat_main`),
linked into one relocatable object, and every symbol in it but that one made local (`objcopy --keep-global-symbol`), so
nothing of theirs meets Oasis's names or each other's (`Makefile.sonix`; `tools/asan-check.sh` the same for the PC).
Oasis Core is GPL v3, which both licences allow.
