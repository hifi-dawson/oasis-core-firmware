"""Dev sessions of Oasis on the Sonix backend (build/sonix/oasis-ui, from Makefile.sonix).

  check          offscreen checks on the player (RS2 II, R1, R3 Pro II, AP80 Pro Max or TempoTec V1): the bounded-trial
                 checks, plus the card's library through the backend (no sound, no screen, the player keeps running).
                 On the AP80 Pro Max and the V1, which run HiBy OS, there is no room beside HiBy: it is stopped for
                 the check and the player restarts into it after (D185); the card is bound at /mnt/sd_0 meanwhile.
                 There, alone --ready runs Oasis from the card with HiBy stopped, and stop (or any end of Oasis)
                 starts HiBy again (D178); check, status, alone, stop and remove-alone are all that work there
  start --ready  pause Sonix and run Oasis with the card's music until Exit, a 3-second
                 hold of power, or `stop`; runs detached, so the cable can come out
  status         whether a session is running, and the end of its log
  stop           end a running session; Sonix resumes where it was. On an image with no SonixOS
                 (image 9), the player restarts and rests: the logo, ADB and the card, nothing
                 running, for a check and an install; a reboot, or power, starts Oasis again
  install        put this checked build on the card with launch.sh, for SonixOS's "Open Oasis"
                 (D58) to start without a computer; nothing is started
  launch --ready start the installed copy as SonixOS does, through launch.sh
  alone --ready  stop SonixOS and run Oasis with nothing behind it (D70), from its own folder on
                 the player, /usr/data/oasis, under SonixOS's own launcher (D72): whatever ends it
                 reboots, and the reboot is SonixOS again. `stop` ends it
  remove-alone   delete that folder; nothing else on the player's own storage is Oasis's
  charge-test --ready  the charging screen as the boot script would start it, then Oasis (D83)
  boot on|off|once|status  what the next power-on starts (docs/FLASH-PLAN.md), by the files the
                 boot script reads. An image without that script ignores them, so on and once
                 refuse there
  update-file    build/oasis-update.bin from this checked build (or --binary), for Settings,
                 Software update (D107), signed with the development key or --key (D315,
                 tools/update_file.py); no player needed
  update-address [--address URL]  where a development build looks for its update over Wi-Fi (D338):
                 a stand-in's address, or with none the plain one again; no access code is taken

Nothing here flashes anything."""
from pathlib import Path
from datetime import datetime, timezone
import argparse, hashlib, json, re, shlex, subprocess, sys, time, uuid, os, shutil, zlib, struct
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'tools'))
from capture import normalize_output, select_device

BINARY = ROOT / 'build/sonix/oasis-ui'
CARD = '/mnt/sd_0'
HOME = CARD + '/.oasis'
SESSION_DIR = HOME + '/session'
LOG = HOME + '/session.log'
# The one place on the player's own storage Oasis writes (D72), the user's agreed
# exception to D21. Its log is in memory, off the card that may leave.
ALONE_HOME = '/usr/data/oasis'
IMAGE_HOME = '/usr/oasis'  # Oasis in the image (docs/OASIS-IN-IMAGE-PLAN.md): an image without it has no such folder
ALONE_LOG = '/tmp/oasis.log'
ALONE_KEPT = ALONE_HOME + '/last-session.log'
# The players this knows, by the product name in /usr/resource/config.json, and for each the
# Sonix installation this was built and checked against. RS2 II (also in device.py): rs2ii 016910c
# with the Open Oasis patch (D58), build 011120261037. R1: SonixOS 1.3.0 as the user's unit has it,
# build 161020262142, read November 5, 2026. R3 Pro II: the same SonixOS 1.3.0 build, the same program as the
# R1's, read on the user's unit November 9, 2026 (D171).
PLAYERS = {
    'RS2II': {'name': 'RS2 II', 'sonix_sha256': '95e3594bbab1f61010ef823c0d2b76c00483bb19f8874982483e6eb48e427380'},
    'R1': {'name': 'R1', 'sonix_sha256': 'f4a2beefdd113ae53f64a2879df1dc1fe0db0c17c1f7100b304ee7840316e345'},
    'R3PROII': {'name': 'R3 Pro II', 'sonix_sha256': 'f4a2beefdd113ae53f64a2879df1dc1fe0db0c17c1f7100b304ee7840316e345'},
    # The AP80 Pro Max runs HiBy OS as Hidizs ships it, version 1.2 (D177): no SonixOS, its stock player checked by
    # its own hash, the card mounted by HiBy at /usr/data/mnt/sd_0. HiBy holds 13.7 MB of its 57 and leaves about
    # 15, and a check peaks near 18, so a check stops HiBy (its watchdog script first, which would reboot at its
    # exit) and starts it again after. Sessions on it are not here yet.
    'AP80 PRO MAX': {'name': 'AP80 Pro Max', 'sonix_sha256': None,
                     'stock_sha256': 'be3a36eb71c1a33b6b2b96627f3f99c5f0dbd55adbea2f0c3254849076046608',
                     'card': '/usr/data/mnt/sd_0'},
    # The Surfans F28 (D275, docs/F28-PORT.md): the older HiBy OS, Surfans' V2.5 with ADB from boot (D274), named by its
    # model_info.ini. HiBy holds 21.5 MB of its 57.7 and draws on /dev/fb0 itself; the card is at /mnt/sd_0 already.
    # Its own binary, built for glibc 2.16 (make -f Makefile.sonix GLIBC=2.16), silent (D276). Oasis's own folder is
    # /data/oasis, as there is no /usr/data. A check, Oasis alone and its end so far.
    'F28': {'name': 'F28', 'sonix_sha256': None,
            'stock_sha256': '0960caf23cfb097dabc1835852858c7d0f9ccfbeac944292ce9a9520e848e4ec',
            'card': '/mnt/sd_0', 'binary': ROOT / 'build/sonix-f28/oasis-ui', 'draws': 'fb0', 'home': '/data/oasis',
            'session': '/data/oasis/session',  # off the card, so that the card can be lent to a computer (D273)
            'actions': ('check', 'status', 'alone', 'stop')},
    # The TempoTec Variations V1 runs HiBy OS as TempoTec ships it, version 1.2 (D260): no SonixOS, its stock player
    # (920ec0fa..., the one in v1.upt, which the unit runs byte for byte) checked by its own hash, the card at
    # /usr/data/mnt/sd_0 as on the AP80. HiBy leaves about 18.6 MB of its 57: a check stops it and the player restarts
    # into it after (D185), as on the AP80. Built against Sonix's v1 (8fe2221), which has its model row.
    'V1': {'name': 'V1', 'sonix_sha256': None,
           'stock_sha256': '920ec0fab1d965ee6abf92b6fd38eec6a7de088f8a8185a8045752db34cb3c80',
           'card': '/usr/data/mnt/sd_0'},
}
NOT_ON_STOCK = 'Not on the AP80 Pro Max yet: check, status, alone, stop, remove-alone, install and boot are (docs/AP80-PORT.md)'
CAPTURES = ['now-playing-modes-night', 'now-playing-modes-day', 'music-settings-sound', 'home-sound', 'quick-settings', 'quick-settings-all', 'quick-settings-full', 'shade-six', 'shade-lit', 'files-root', 'files-folder', 'files-many', 'file-words', 'file-picture', 'lyrics', 'lyrics-lit', 'lyrics-untimed', 'lyrics-none', 'peq', 'peq-band-off', 'peq-band', 'peq-high-pass', 'peq-on', 'peq-bottom', 'peq-presets', 'peq-type-pregain', 'peq-type', 'eq', 'eq-bottom', 'eq-presets', 'eq-rock', 'mseb', 'mseb-on', 'clock', 'clock-12h', 'power-menu', 'no-card', 'card-lent', 'card-ask', 'audiobooks', 'book', 'book-playing', 'podcasts', 'show', 'episode-playing', 'splash', 'live-music', 'live-flow', 'live-albums', 'live-albums-m', 'live-album', 'live-album-numbered',
            'live-album-discs', 'live-album-disc-two', 'live-album-pick', 'live-artists',
            'live-tracks', 'live-artists-letters', 'live-tracks-letters', 'live-albums-letters', 'live-albums-years', 'live-home', 'home', 'home-player', 'album',
            'context', 'now-playing', 'now-playing-compact', 'queue', 'queue-clear', 'shade', 'settings', 'music-settings', 'replay-gain', 'replay-gain-everything', 'display', 'controls', 'playlist-order', 'playback', 'lock-notice', 'screen-off', 'large-text', 'large-settings', 'search', 'keyboard-pressed', 'search-all', 'live-search', 'live-search-artists', 'home-customize', 'library', 'library-scanning', 'library-ask', 'library-clear', 'empty-home', 'empty-music', 'empty-albums', 'scanning-albums', 'folders', 'live-library', 'live-library-done', 'live-folders', 'darwin', 'darwin-set', 'home-darwin', 'playlist-picker', 'playlist-name',
            'r3p2-home', 'r3p2-music', 'r3p2-albums', 'r3p2-now-playing', 'r3p2-now-playing-regular', 'r3p2-queue',
            'r3p2-settings', 'r3p2-display', 'r3p2-controls', 'r3p2-wifi', 'r3p2-bluetooth', 'r3p2-search-keyboard',
            'r3p2-shade', 'r3p2-power', 'r3p2-now-playing-immersive', 'r3p2-now-playing-immersive-regular',
            'now-playing-immersive', 'now-playing-immersive-regular', 'tiles-on-oasis', 'tiles-on-day', 'tiles-on-night',
            'ap80-home', 'ap80-home-wall', 'ap80-music', 'ap80-albums', 'ap80-album', 'ap80-now-playing',
            'ap80-now-playing-immersive', 'ap80-now-playing-regular', 'ap80-queue', 'ap80-settings', 'ap80-display',
            'ap80-controls', 'ap80-shade', 'ap80-search-keyboard', 'ap80-power',
            'f28-home', 'f28-music', 'f28-albums', 'f28-album', 'f28-now-playing', 'f28-queue', 'f28-settings', 'f28-display',
            'f28-controls', 'f28-dac', 'f28-shade', 'f28-music-settings']


def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def ppm_to_png(ppm, png):
    """The PPM captures as PNG, for looking at them; standard library only."""
    data = Path(ppm).read_bytes()
    head = re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', data)
    w, h = int(head[1]), int(head[2])
    pixels = data[head.end():]
    raw = b''.join(b'\0' + pixels[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    Path(png).write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                          + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


class Device:
    def __init__(self, adb, serial):
        listing = subprocess.check_output([adb, 'devices'], text=True, timeout=20)
        self.serial = select_device(listing, serial)
        self.base = [adb, '-s', self.serial]
        self.unit = self.read_unit()

    def read_unit(self):
        """Which unit this is (D256): the hash tools/players.py keeps for the player's chip ID, else its
        Bluetooth or own Wi-Fi address; the serial alone is shared between players. Read only."""
        import players
        try:
            keys = players.unit_keys(players.parse_probe(self.shell(players.PROBE, timeout=15)))
        except (subprocess.SubprocessError, OSError):
            return None
        return keys[0][1] if keys else None

    def shell(self, script, timeout=25):
        p = subprocess.run(self.base + ['shell', 'sh -c ' + shlex.quote(script)], stdin=subprocess.DEVNULL,
                           capture_output=True, check=True, timeout=timeout)
        return normalize_output(p.stdout + p.stderr).decode(errors='replace')

    def push(self, local, remote):
        """Pushed until the player's copy has the file's hash, three times at most. An old adbd drops the odd transfer,
        and the F28's says nothing when it does: the push returns 0 with no file there (D276), so each try is checked."""
        want = sha(local)
        for attempt in range(3):
            subprocess.run(self.base + ['push', str(local), remote], capture_output=True, timeout=60)
            if self.shell('sha256sum ' + shlex.quote(remote) + ' 2>/dev/null; true').split()[:1] == [want]:
                return
            time.sleep(1)
        raise AssertionError('Push hash mismatch: ' + remote)

    def pull(self, remote, local):
        subprocess.run(self.base + ['pull', remote, str(local)], capture_output=True, check=True, timeout=30)

    def player(self):
        """Which of PLAYERS this is: its config.json's product name, or on the older HiBy OS, which has no config.json,
        the <model> in its model_info.ini (the F28, D275)."""
        text = self.shell('cat /usr/resource/config.json 2>/dev/null')
        if text.strip():
            device = next(x for x in json.loads(text) if x.get('type') == 'product').get('device')
        else:
            model = re.search(r'<model>([^<]+)</model>', self.shell('cat /usr/resource/model_info.ini 2>/dev/null'))
            device = model[1].strip() if model else None
        assert device in PLAYERS, f'Expected one of {", ".join(PLAYERS)}, found {device}'
        return device

    def has_sonix(self):
        return 'YES' in self.shell('[ -x /usr/bin/sonix_player ] && echo YES')

    def is_stock(self):
        """A player on its maker's own HiBy OS, which this knows by its player's hash (the AP80 Pro Max), and whose
        player is there: the AP80's image with no HiBy OS (D340) is Oasis alone, as the R1's is."""
        return (bool(PLAYERS[self.player()].get('stock_sha256')) and not self.has_sonix()
                and 'YES' in self.shell('[ -x /usr/bin/hiby_player ] && echo YES'))

    def boot_id(self):
        return self.shell('cat /proc/sys/kernel/random/boot_id').strip()

    def stock_player(self):
        """HiBy's own player, running and the build this was read against: its pid, state and start."""
        player = self.player()
        pid = self.shell('pidof hiby_player').strip()
        assert re.fullmatch(r'\d+', pid), 'HiBy is not running; adb reboot starts it afresh'
        assert self.shell('sha256sum /usr/bin/hiby_player').split()[0] == PLAYERS[player]['stock_sha256'], \
            'HiBy differs from the 1.2 this was read against; read it first'
        stat = self.shell(f'cat /proc/{pid}/stat').strip().rsplit(')', 1)[1].split()
        return pid, stat[0], stat[19]

    def hiby_draws(self):
        """HiBy's player holds its drawing device (/dev/sa_hgl_dma), so it has a picture (D185); on the F28, which has
        no such device, the framebuffer it draws on itself (D275)."""
        held = PLAYERS[self.player()].get('draws', 'sa_hgl_dma')
        return 'YES' in self.shell(f'P=$(pidof hiby_player); [ -n "$P" ] && ls -l /proc/$P/fd | grep -q {held} '
                                   '&& echo YES; true')

    def memory_available(self):
        """MemAvailable in kB, or on a kernel before 3.14, which has none (the F28's 3.10, D275), what `free` counts as
        free with the buffers and the page cache."""
        info = self.shell('cat /proc/meminfo')
        found = re.search(r'^MemAvailable:\s+(\d+)', info, re.M)
        if found:
            return int(found[1])
        return sum(int(m[1]) for m in re.finditer(r'^(?:MemFree|Buffers|Cached):\s+(\d+)', info, re.M))

    def stock_stop(self):
        """HiBy's player stopped without the reboot its script makes of its exit: the script first, then the
        player, which saves on TERM; KILL after five seconds."""
        out = self.shell('S="$(pidof hiby_player.sh) $(pidof oasis-hiby.sh)"; [ -n "${S# }" ] && kill $S; sleep 1; P=$(pidof hiby_player); '
                         '[ -n "$P" ] && kill $P; for i in 1 2 3 4 5 6 7 8 9 10; do pidof hiby_player >/dev/null || break; '
                         'sleep 0.5; done; P=$(pidof hiby_player); [ -n "$P" ] && kill -9 $P && sleep 1; '
                         'pidof hiby_player hiby_player.sh oasis-hiby.sh || echo STOPPED', timeout=40)
        assert 'STOPPED' in out, 'HiBy did not stop: ' + out
        time.sleep(3)  # and stays stopped: nothing else restarts it
        assert not self.shell('pidof hiby_player').strip(), 'Something started HiBy again'

    def stock_back(self):
        """HiBy again as its own script brings it back, by restarting the player (D185). It cannot be started again in
        place after Oasis: its drawing driver takes one unbroken 6 MB block as it opens (sahd_hgl_mem_size), which a
        fresh boot has and memory after Oasis does not, this kernel having no compaction; HiBy runs, with no picture.
        True once HiBy draws after the restart; None if ADB does not come back to say, as when the USB mode is back on
        Storage; False if it came back without HiBy drawing."""
        boot = self.boot_id()
        try:  # on its own, and this shell kept up past its start: ended at once, it takes the restart along
            self.shell('sync; (setsid -- sh -c "sleep 1; reboot" > /dev/null 2>&1 < /dev/null &); sleep 2; echo RESTARTING',
                       timeout=10)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            pass
        time.sleep(25)
        restarted = False
        for _ in range(50):
            try:
                if self.boot_id() != boot:
                    restarted = True
                    if self.shell('pidof hiby_player', timeout=8).strip() and self.hiby_draws():
                        return True
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                pass
            time.sleep(2)
        assert restarted or not self.answers(), 'The player did not restart: adb reboot'
        return False if restarted else None

    def oasis_from_image(self):
        """Oasis started at power-on by the AP80's image (D186): ap80-boot.sh running, and its Oasis with it."""
        return 'YES' in self.shell('ps | grep -q "[a]p80-boot.sh" && pidof oasis-ui > /dev/null && echo YES; true')

    def hold_oasis(self):
        """Oasis from the image ended with the player kept up for the PC: ap80-boot.sh's hold (D187), ADB from boot
        and the card staying as they are."""
        pids = self.session_pid()
        assert pids, 'No Oasis to hold'
        self.shell('touch /tmp/oasis-hold; sync; ' + '; '.join(f'kill -TERM {p}' for p in pids))
        for _ in range(30):
            time.sleep(1)
            if not self.shell('pidof oasis-ui; true').strip():
                break
        else:
            raise AssertionError('Oasis did not end')
        time.sleep(2)
        assert 'held for the PC' in self.shell('tail -n 3 /tmp/oasis.log'), \
            "ap80-boot.sh did not hold: it is an older one, or it restarted the player"

    def oasis_back(self):
        """The player restarted into Oasis again from a hold (D187): True once Oasis runs from the image after the
        restart, ADB being up from boot there."""
        boot = self.boot_id()
        try:
            self.shell('rm -f /tmp/oasis-hold; sync; (setsid -- sh -c "sleep 1; reboot" > /dev/null 2>&1 < /dev/null &); '
                       'sleep 2; echo RESTARTING', timeout=10)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            pass
        time.sleep(25)
        for _ in range(50):
            try:
                if self.boot_id() != boot and self.oasis_from_image():
                    return True
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                pass
            time.sleep(2)
        return False

    def answers(self):
        try:
            return 'YES' in self.shell('echo YES', timeout=8)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            return False

    def card_bind(self):
        """Oasis reads the card at /mnt/sd_0; the AP80's HiBy mounts it at /usr/data/mnt/sd_0. Bound there, in
        memory, for as long as Oasis needs it, and only where nothing is there already. Unbind before HiBy runs,
        whose card reader mode would otherwise lend the PC a card still mounted."""
        self.bound = False
        source = PLAYERS[self.player()].get('card')
        if not source or source == CARD:
            return
        out = self.shell(f'grep -q " {CARD} " /proc/mounts && echo ALREADY || '
                         f'{{ grep -q " {source} " /proc/mounts && mount --bind {source} {CARD} && echo BOUND; }}')
        assert 'BOUND' in out or 'ALREADY' in out, f'The card is not mounted at {source}: ' + out
        self.bound = 'BOUND' in out

    def card_unbind(self):
        if getattr(self, 'bound', False):
            out = self.shell(f'sync; umount {CARD} && echo UNBOUND')
            assert 'UNBOUND' in out, f'Could not unbind {CARD}: ' + out
            self.bound = False

    def behind(self):
        """What a check runs beside, and how to tell it was left alone: SonixOS where the image has
        one; HiBy's own player on a player that runs it (the AP80); where there is neither, nothing at
        all, the player at rest with the card up."""
        if self.has_sonix():
            return self.sonix()
        if self.is_stock():
            return self.stock_player()
        self.player()
        assert not self.session_pid(), 'Oasis is running: session.py stop brings the player to rest'
        assert 'YES' in self.shell(f'grep -q " {CARD} " /proc/mounts && echo YES'), 'The card is not mounted'
        return 'none', 'S', self.shell('cat /proc/sys/kernel/random/boot_id').strip()

    def sonix(self):
        """The paused-or-running Sonix this was checked against, and its state."""
        player = self.player()
        assert self.has_sonix(), 'This image has no SonixOS, which this needs'
        pid = self.shell('pidof sonix_player').strip()
        assert re.fullmatch(r'\d+', pid), 'Sonix is not running; if Oasis is what booted, session.py stop brings it back once'
        assert self.shell('sha256sum /usr/bin/sonix_player').split()[0] == PLAYERS[player]['sonix_sha256'], \
            'Sonix differs from the verified build; check this build against it first'
        stat = self.shell(f'cat /proc/{pid}/stat').strip().rsplit(')', 1)[1].split()
        return pid, stat[0], stat[19]

    def session_pid(self):
        found = self.shell("for p in $(pidof oasis-ui); do readlink /proc/$p/exe; echo \" $p\"; done").split()
        return [found[i + 1] for i in range(0, len(found) - 1, 2)
                if found[i] in (SESSION_DIR + '/oasis-ui', ALONE_HOME + '/oasis-ui', IMAGE_HOME + '/oasis-ui',
                                *(p['session'] + '/oasis-ui' for p in PLAYERS.values() if 'session' in p))]

    def image_has_oasis(self):
        return 'YES' in self.shell(f'[ -x {IMAGE_HOME}/oasis-ui ] && echo YES')


def stage(dev, remote, changed_only=False):
    """The binary and the fonts (and the fixture art the demo checks draw). changed_only: what the player already has
    stays, for a folder in its own flash, which each rewrite wears (D273)."""
    assert 'CREATED' in dev.shell(f'mkdir -p {remote}/fonts {remote}/art && echo CREATED')
    have = {}
    if changed_only:
        for line in dev.shell(f'cd {remote} && find . -type f | xargs sha256sum 2>/dev/null; true', timeout=120).splitlines():
            if len(line.split()) == 2:
                have[line.split()[1][2:]] = line.split()[0]
    files = [(BINARY, 'oasis-ui')] + [(f, f.relative_to(ROOT / 'package').as_posix())
                                      for f in (ROOT / 'package').rglob('*') if f.is_file() and f.name != 'oasis-ui']
    for file, name in files:
        if have.get(name) != sha(file):
            dev.push(file, remote + '/' + name)


def install_alone(dev):
    """Oasis in its own folder on the player: what differs goes across, the fonts rarely."""
    dev.shell(f'rm -f {ALONE_HOME}/boot-skip')  # started by hand, whatever a menu asked before
    # And what is known of updates goes with the program it was about (D107).
    dev.shell(f'cd {ALONE_HOME} && rm -f update-trial update-failed update-offered installed.txt previous.txt oasis-ui.previous oasis-ui.new')
    files = [(BINARY, 'oasis-ui')]
    if not dev.image_has_oasis():  # with it, the image has the script and the fonts, and this is an update
        files += [(ROOT / 'alone.sh', 'alone.sh')]
        files += [(f, 'fonts/' + f.name) for f in (ROOT / 'package/fonts').iterdir() if f.is_file()]
    free = dev.shell('df -k /usr/data | tail -n 1').split()
    assert int(free[3]) * 1024 > sum(f.stat().st_size for f, _ in files) or dev.shell(f'ls {ALONE_HOME}/oasis-ui 2>/dev/null').strip(), \
        'Not enough room on /usr/data: ' + ' '.join(free)
    assert 'CREATED' in dev.shell(f'mkdir -p {ALONE_HOME}/fonts && echo CREATED')
    for local, name in files:
        remote = f'{ALONE_HOME}/{name}'
        if dev.shell(f'sha256sum {remote} 2>/dev/null').split()[:1] != [sha(local)]:
            dev.push(local, remote)
    # Its settings begin as the card's, once; the pins stay on the card they name. With its
    # own copy on the card (D108) it brings those back itself, at its first start. A card with any
    # player's copy has been with Oasis alone before, and its guest settings may be that player's:
    # none of those, then, as each player keeps its own (D172).
    dev.shell(f'P={HOME}/prefs.txt; if [ -f $P ]; then '
              f'[ -f {ALONE_HOME}/prefs.txt ] || ls {HOME}/settings*/prefs.txt >/dev/null 2>&1 || grep -v "^pin=" $P > {ALONE_HOME}/prefs.txt; '
              f'[ -f {HOME}/pins.txt ] || grep "^pin=" $P > {HOME}/pins.txt; fi; '
              f'chmod 700 {ALONE_HOME}/oasis-ui; [ -f {ALONE_HOME}/alone.sh ] && chmod 700 {ALONE_HOME}/alone.sh; sync')


def check(dev, evidence, stamp):
    stock = dev.is_stock()
    held = stock and dev.oasis_from_image()  # the AP80's image running Oasis: held, not HiBy stopped (D187)
    if held:
        dev.hold_oasis()
        pid, state, started = 'none', 'S', dev.boot_id()
    else:
        pid, state, started = dev.behind()
    assert state not in 'TZX', 'Sonix is paused or stopping; is a session running?'
    assert not dev.session_pid(), 'Oasis is running; end it first'
    remote = CARD + '/.oasis-check-' + uuid.uuid4().hex
    player = dev.player()
    report = {'action': 'check', 'sha256': sha(BINARY), 'serial': dev.serial, 'unit': dev.unit, 'player': player,
              'sonix_sha256': PLAYERS[player]['sonix_sha256'] if pid != 'none' and not stock else None, 'sonix_pid': pid,
              'passed': False, 'cleanup_confirmed': False, 'checks': {}}
    if stock:  # beside HiBy there is no room: it stops, and the player restarts into it at the end (D185)
        report['stock_sha256'] = PLAYERS[player]['stock_sha256']
        report['boot_id'] = dev.boot_id()
        report['oasis_held'] = held
        if not held:
            dev.stock_stop()
            report['stock_stopped'] = True
    try:
        _check_body(dev, evidence, stamp, stock, remote, report, started)
    finally:
        if stock:
            try:
                dev.card_unbind()
            finally:
                back = dev.oasis_back() if held else dev.stock_back()
                report['oasis_back' if held else 'stock_back'] = back
                report['passed'] = report['passed'] and back is not False
                (evidence / f'sonix-check-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
                print(('The player restarted into Oasis' if back else 'The player did not come back into Oasis') if held else
                      'The player restarted and HiBy is back with its picture' if back else
                      'The player restarted and HiBy runs without its picture: adb reboot' if back is False else
                      ('The player restarted into HiBy; ADB is off after any restart: the About title tapped 10 times '
                       'turns it on (docs/V1-PORT.md, section 1)' if player == 'V1' else
                       'The player restarted into HiBy; ADB did not come back (USB mode on Storage?): choose Dock to check it'))
    assert report['passed'], 'Check failed'
    return report


def _check_body(dev, evidence, stamp, stock, remote, report, started):
    assert dev.memory_available() >= 16 * 1024, 'Need 16 MiB of free RAM'
    if stock:
        dev.card_bind()
    markers = {'abi-check': 'OASIS_ABI_OK', 'self-test': 'DISPLAY_LEASE_SELFTEST_OK no_hardware_access',
               'touch-info': 'TOUCH_INFO_OK read_only', 'offscreen-test': 'OASIS_UI_TEST_OK',
               'splash-test': 'OASIS_SPLASH_OK',
               # A card Oasis never scanned has no library for the backend check: scanned first, with nothing on screen,
               # up to its 30 minutes; a card with a library is left as it is, in a moment (D275).
               'library-scan': 'OASIS_LIBRARY_SCAN_OK 1',
               'backend-check': 'OASIS_PLAYLIST_OK 1'}
    try:
        stage(dev, remote)
        for mode, marker in markers.items():
            began = time.monotonic()
            out = dev.shell(f'cd {remote} || exit 78\nchmod 700 oasis-ui\nLD_BIND_NOW=1 ./oasis-ui --{mode}\n'
                            'rc=$?\nprintf "\\nOASIS_EXIT %d\\n" "$rc"', timeout=1900 if mode == 'library-scan' else 180)
            print(f'{mode}: {time.monotonic() - began:.0f} s')
            report['checks'][mode] = out
            print(f'--- {mode}\n' + '\n'.join(l for l in out.splitlines() if l.startswith(('OASIS_', 'DISPLAY_', 'TOUCH_'))), flush=True)
            assert marker in out and out.rstrip().endswith('OASIS_EXIT 0'), 'Check failed: ' + mode
            assert mode != 'backend-check' or 'OASIS_CARD slot=1 readable=1' in out, 'The card was not found in its slot'
        shots = evidence / ('sonix-screens-' + stamp)
        shots.mkdir()
        for name in CAPTURES:
            src = f'{remote}/{name}.ppm'
            if 'OK' not in dev.shell(f'test -f {src} && echo OK'):
                continue
            dev.pull(src, shots / (name + '.ppm'))
            ppm_to_png(shots / (name + '.ppm'), shots / (name + '.png'))
            (shots / (name + '.ppm')).unlink()
        report['captures'] = sorted(p.name for p in shots.iterdir())
        if not stock:  # HiBy was stopped on purpose: its return is checked once it is started again
            _, state_after, started_after = dev.behind()
            report['sonix_unchanged'] = started_after == started and state_after not in 'TZX'
            assert report['sonix_unchanged'], 'Sonix identity or state changed'
        report['passed'] = True
    finally:
        assert re.fullmatch(re.escape(CARD) + r'/\.oasis-check-[0-9a-f]{32}', remote)
        report['cleanup_confirmed'] = 'REMOVED' in dev.shell(f'rm -rf {remote}; test ! -e {remote} && echo REMOVED')
        path = evidence / f'sonix-check-{stamp}.json'
        path.write_text(json.dumps(report, indent=2) + '\n')
        print(path)
    return report


def update_file(evidence, key=None):
    """The file to put at the top of a card, for Oasis to update itself from (D107): the build
    that passed its check, and no other, signed (D315) by tools/update_file.py with the
    development key, or the key given. A release's file is made the same way from the tagged
    build, with the production key, where the user keeps it."""
    from update_file import make, chosen_key
    digest = checked(evidence)
    out = ROOT / 'build/oasis-update.bin'
    version, which = make(BINARY, out, chosen_key(key))
    print(f'{out}: Oasis Core {version}, program {which}, build {digest[:8]}, signed, {out.stat().st_size} bytes. '
          'Copy it to the top of the card, keeping its name.')


def checked(evidence, player=None):
    """This exact binary has passed `session.py check`, on this player when one is named (a report
    from before the R1 names none, and was an RS2 II's); its digest."""
    digest = sha(BINARY)
    assert any((r := json.loads(p.read_text())).get('passed') and r.get('sha256') == digest
               and r.get('cleanup_confirmed') and (player is None or r.get('player', 'RS2II') == player)
               for p in evidence.glob('sonix-check-*.json')), \
        'This exact binary must first pass: session.py check' + (f' on the {PLAYERS[player]["name"]}' if player else '')
    return digest


def await_ready(dev, evidence, stamp, digest, pid, how, where=LOG):
    log = ''
    for _ in range(90):
        time.sleep(1)
        log = dev.shell(f'cat {where}')
        if re.search(r'OASIS_SESSION_(READY|BACKEND_FAILED|UI_FAILED|DONE)|DISPLAY_LEASE_RESTORED', log):
            break
    ready = re.search(r'OASIS_SESSION_READY.*', log)
    report = {'action': how, 'sha256': digest, 'serial': dev.serial, 'unit': dev.unit, 'sonix_pid': pid,
              'ready': ready[0] if ready else None, 'log': log}
    (evidence / f'session-{how}-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print('\n'.join(l for l in log.splitlines() if l.startswith(('OASIS_', 'DISPLAY_'))))
    assert ready, 'The session did not come up; Sonix is restored by the guardian (see the log above)'
    print('Session running. End it with Exit, by holding power for 3 seconds, or: session.py stop')


def install(dev, evidence, stamp):
    """The checked build, its fonts and art, and launch.sh on the card (D58)."""
    digest = checked(evidence, dev.player())
    assert not dev.session_pid(), 'A session is running; end it before installing over it'
    stage(dev, SESSION_DIR)
    dev.push(ROOT / 'launch.sh', HOME + '/launch.sh')
    assert 'WRITTEN' in dev.shell(f'echo {digest} {stamp} > {HOME}/installed.txt && echo WRITTEN')
    report = {'action': 'install', 'sha256': digest, 'serial': dev.serial, 'unit': dev.unit, 'at': SESSION_DIR,
              'launch': HOME + '/launch.sh'}
    (evidence / f'install-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'Installed {digest[:8]} in {SESSION_DIR}; SonixOS starts it with: sh {HOME}/launch.sh <its pid>')


def launch(dev, evidence, stamp):
    """The installed copy, started through launch.sh as SonixOS starts it."""
    installed = dev.shell(f'cat {HOME}/installed.txt 2>/dev/null').split()
    assert installed, 'Nothing installed: session.py install'
    assert not dev.session_pid(), 'A session is already running'
    pid, state, _ = dev.sonix()
    assert state not in 'TZX', 'Sonix is already paused'
    out = dev.shell(f'sh {HOME}/launch.sh {pid} session.py; echo "LAUNCH_EXIT $?"')
    assert 'LAUNCH_EXIT 0' in out, 'launch.sh refused: ' + out
    await_ready(dev, evidence, stamp, installed[0], pid, 'launch')


def start(dev, evidence, stamp):
    digest = checked(evidence, dev.player())
    assert not dev.session_pid(), 'A session is already running'
    pid, state, _ = dev.sonix()
    assert state not in 'TZX', 'Sonix is already paused'
    memory = re.search(r'^MemAvailable:\s+(\d+)', dev.shell('cat /proc/meminfo'), re.M)
    assert memory and int(memory[1]) >= 16 * 1024, 'Need 16 MiB of free RAM'
    stage(dev, SESSION_DIR)
    # The folder install uses: once installed, Open Oasis starts this build from now on (D58).
    dev.shell(f'[ -f {HOME}/installed.txt ] && echo {digest} {stamp} > {HOME}/installed.txt')
    # setsid: the session outlives the adb connection; its guardian still ends it safely.
    # Only Oasis goes to the background, inside a subshell: a trailing & on the
    # whole line lets adb's shell exit before anything has started.
    launched = dev.shell(f'cd {SESSION_DIR} && chmod 700 oasis-ui && : > {LOG} && '
                         f'(LD_BIND_NOW=1 setsid nohup ./oasis-ui --session {pid} >> {LOG} 2>&1 < /dev/null &) '
                         f'&& sleep 1 && echo LAUNCHED')
    assert 'LAUNCHED' in launched, 'Could not launch: ' + launched
    await_ready(dev, evidence, stamp, digest, pid, 'start')


def stock_alone(dev, evidence, stamp):
    """Oasis on its own on the AP80 Pro Max (D178): HiBy stopped (its script first), Oasis and its fonts on the card
    in .oasis/session, started by stock-alone.sh, which moves the card's mount to /mnt/sd_0 and, whatever ends
    Oasis, moves it back and starts HiBy again. Nothing of HiBy's is changed; Oasis's settings go in /usr/data/oasis."""
    player = dev.player()
    digest = checked(evidence, player)
    assert not dev.session_pid(), 'A session is already running'
    pid, state, _ = dev.stock_player()
    assert state not in 'TZX', 'HiBy is paused or stopping'
    card = PLAYERS[player]['card']
    assert 'YES' in dev.shell(f'grep -q " {card} " /proc/mounts && echo YES'), 'The card is not mounted at ' + card
    session = PLAYERS[player].get('session')  # in the player's own storage, for a card that can be lent (D273)
    if session:
        stage(dev, session, changed_only=True)
        dev.shell(f'chmod 700 {session}/oasis-ui; sync')
    else:
        stage(dev, card + '/.oasis/session')  # the same folder as /mnt/sd_0/.oasis/session once the mount is moved
    home = PLAYERS[player].get('home', ALONE_HOME)  # /data/oasis on the F28, which has no /usr/data (D276)
    assert 'CREATED' in dev.shell(f'mkdir -p {home} && echo CREATED')
    dev.push(ROOT / 'stock-alone.sh', home + '/stock-alone.sh')
    boot = dev.boot_id()
    dev.stock_stop()
    launched = dev.shell(f': > {ALONE_LOG} && (setsid nohup sh {home}/stock-alone.sh {home} > /dev/null 2>&1 < /dev/null &) '
                         f'&& sleep 1 && echo LAUNCHED')
    assert 'LAUNCHED' in launched, 'Could not launch: ' + launched
    try:
        await_ready(dev, evidence, stamp, digest, pid, 'alone', ALONE_LOG)
    except AssertionError:  # Oasis ended first if it is still there, so that its script starts HiBy, and only once
        for p in dev.session_pid():
            dev.shell(f'kill -TERM {p}; sleep 5; [ -d /proc/{p} ] && kill -KILL {p}')
        print('Oasis ended: its script restarts the player into HiBy (D185)')
        raise
    assert dev.boot_id() == boot, 'The player restarted'
    print(dev.shell('grep MemAvailable /proc/meminfo; echo hiby: $(pidof hiby_player hiby_player.sh); echo oasis: $(pidof oasis-ui); '
                    f'grep " {CARD} \\| {card} " /proc/mounts | cut -d" " -f1-3'))


def stock_stop(dev, evidence, stamp):
    """The AP80's session ended: Oasis told to end, and stock-alone.sh moves the card back and restarts the player."""
    pids = dev.session_pid()
    if not pids:
        print('No session running; HiBy: ' + (dev.shell('pidof hiby_player').strip() or 'not running'))
        return
    dev.shell('; '.join(f'kill -TERM {p}' for p in pids))
    # stock-alone.sh moves the card back, keeps the log in ALONE_HOME and restarts the player into HiBy (D185): ADB
    # goes with it, and comes back only if HiBy's USB mode is Dock as it starts.
    for _ in range(30):
        time.sleep(2)
        try:
            dev.shell('true', timeout=5)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            break
    time.sleep(20)
    back = None
    for _ in range(50):
        try:
            if dev.shell('pidof hiby_player', timeout=8).strip():
                back = dev.hiby_draws()
                if back:
                    break
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            pass
        time.sleep(2)
    if back is None:
        report = {'action': 'stop', 'alone': True, 'stock': True, 'serial': dev.serial, 'unit': dev.unit, 'stopped': pids, 'adb_gone': True}
        (evidence / f'session-end-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
        print('Oasis ended and the player restarted into HiBy; ADB did not come back (USB mode on Storage?): choose '
              'Dock, then session.py status')
        return
    log = dev.shell(f'cat {ALONE_HOME}/last-session.log 2>/dev/null')
    report = {'action': 'stop', 'alone': True, 'stock': True, 'serial': dev.serial, 'unit': dev.unit, 'stopped': pids, 'hiby_draws': back,
              'boot_id': dev.boot_id(),
              'card': dev.shell(f'grep " {CARD} \\| {PLAYERS[dev.player()]["card"]} " /proc/mounts | cut -d" " -f1-2'),
              'log': log}
    (evidence / f'session-end-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print('\n'.join(l for l in log.splitlines() if l.startswith(('OASIS_CARD', 'OASIS_SESSION', 'OASIS_STOCK', 'DISPLAY_'))))
    print('The player restarted and HiBy is back with its picture' if back else
          'The player restarted and HiBy runs without its picture: adb reboot')
    assert back


def alone(dev, evidence, stamp):
    """Oasis with no SonixOS process (D70), started as the firmware starts a player."""
    if dev.is_stock():
        return stock_alone(dev, evidence, stamp)
    digest = checked(evidence, dev.player())
    assert not dev.session_pid(), 'A session is already running'
    pid, state, _ = dev.sonix()
    assert state not in 'TZX', 'Sonix is already paused'
    launcher = dev.shell('pidof sonix_launch').strip()
    assert re.fullmatch(r'\d+', launcher), 'Expected one sonix_launch: ' + launcher
    install_alone(dev)
    # The launcher first, or Sonix's end reboots the player. TERM: Sonix stops a scan and syncs.
    # Then the same launcher, so Oasis's end reboots into SonixOS.
    launched = dev.shell(f': > {ALONE_LOG} && kill -KILL {launcher} && kill -TERM {pid} && '
                         f'for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -d /proc/{pid} ] || break; sleep 0.2; done; '
                         f'[ -d /proc/{pid} ] && kill -KILL {pid}; sleep 0.2; '
                         f'(setsid nohup /usr/bin/sonix_launch {ALONE_HOME}/alone.sh > /dev/null 2>&1 < /dev/null &) '
                         f'&& sleep 1 && echo LAUNCHED')
    assert 'LAUNCHED' in launched, 'Could not launch: ' + launched
    try:
        await_ready(dev, evidence, stamp, digest, pid, 'alone', ALONE_LOG)
    except subprocess.CalledProcessError:
        raise AssertionError('Oasis ended and the player is restarting into SonixOS; see ' + ALONE_KEPT)
    print(dev.shell('grep MemAvailable /proc/meminfo; echo sonix: $(pidof sonix_player sonix_launch); echo oasis: $(pidof oasis-ui)'))


def charge_test(dev, evidence, stamp):
    """The charging screen as the boot script will start it, asked for rather than switched
    off into; then Oasis under the launcher, as the script goes on to do (D83)."""
    digest = checked(evidence, dev.player())
    assert not dev.session_pid(), 'A session is already running'
    pid, state, _ = dev.sonix()
    assert state not in 'TZX', 'Sonix is already paused'
    launcher = dev.shell('pidof sonix_launch').strip()
    assert re.fullmatch(r'\d+', launcher), 'Expected one sonix_launch: ' + launcher
    install_alone(dev)
    script = f'''cd {ALONE_HOME}; ulimit -s 1024; ./oasis-ui --charge-screen ask >> {ALONE_LOG} 2>&1; ''' \
             f'''exec /usr/bin/sonix_launch {ALONE_HOME}/alone.sh'''
    launched = dev.shell(f': > {ALONE_LOG} && kill -KILL {launcher} && kill -TERM {pid} && '
                         f'for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -d /proc/{pid} ] || break; sleep 0.2; done; '
                         f'[ -d /proc/{pid} ] && kill -KILL {pid}; sleep 0.2; '
                         f'(setsid -- nohup sh -c {shlex.quote(script)} > /dev/null 2>&1 < /dev/null &) '
                         f'&& sleep 1 && echo LAUNCHED')
    assert 'LAUNCHED' in launched, 'Could not launch: ' + launched
    print(f'Build {digest[:8]}: the charging screen should be up. Hold power to go on, or pull the cable to power off.')
    (evidence / f'session-charge-test-{stamp}.json').write_text(json.dumps({'action': 'charge-test', 'sha256': digest, 'serial': dev.serial, 'unit': dev.unit}) + '\n')


def boot_with_image(dev, what, evidence):
    """With Oasis in the image it is what starts unless told otherwise. On and once: the checked
    build as an update in its folder. Off: SonixOS until on again. Image: no update, the image's own."""
    h = ALONE_HOME
    sonix = dev.has_sonix()
    assert sonix or what != 'off', 'This image has no SonixOS to start instead'
    if what in ('on', 'once'):
        checked(evidence, dev.player())
        assert not dev.session_pid(), 'A session is running; end it first: session.py stop'
        install_alone(dev)
        assert 'OK' in dev.shell(f'[ -x {h}/oasis-ui ] && echo OK'), 'Oasis did not go across'
        dev.shell(f'rm -f {h}/boot-off {h}/boot-skip {h}/boot-tries; sync')
    elif what == 'off':
        dev.shell(f'touch {h}/boot-off; rm -f {h}/boot-skip {h}/boot-tries; sync')
    elif what == 'image':
        assert not dev.session_pid(), 'A session is running; end it first: session.py stop'
        dev.shell(f'cd {h} && rm -f oasis-ui oasis-ui.previous update-trial update-failed installed.txt previous.txt boot-off boot-skip boot-tries; sync')
    state = {f: 'YES' in dev.shell(f'[ -e {h}/{f} ] && echo YES') for f in ('boot-off', 'boot-skip', 'oasis-ui')}
    tries = dev.shell(f'cat {h}/boot-tries 2>/dev/null').strip() or '0'
    print(f'boot-off: {state["boot-off"]}, boot-skip: {state["boot-skip"]}, update: {state["oasis-ui"]}, tries: {tries}')
    if not sonix and int(tries) >= 6:
        print('The next power-on stops at the logo, as six starts have failed; the one after it starts afresh.')
    elif sonix and (state['boot-off'] or state['boot-skip'] or int(tries) >= 6):
        print('The next power-on is SonixOS.')
    else:
        print('The next power-on is Oasis, ' + ('the update.' if state['oasis-ui'] and int(tries) < 3 else "the image's."))


def boot(dev, what, evidence):
    """What the next power-on starts: the files the boot script reads (docs/FLASH-PLAN.md).
    On and once put the checked build in place first, so a start never runs an older one."""
    h = ALONE_HOME
    if dev.image_has_oasis():
        boot_with_image(dev, what, evidence)
        return
    knows = 'YES' in dev.shell('grep -q oasis_boot_key /usr/bin/sonix_player.sh && echo YES')
    if what in ('on', 'once'):
        assert knows, 'This image has no boot choice, so the next power-on is SonixOS whatever is set: flash the plan\'s image first'
        checked(evidence, dev.player())
        assert not dev.session_pid(), 'A session is running; end it first: session.py stop'
        install_alone(dev)
        assert 'OK' in dev.shell(f'[ -x {h}/oasis-ui ] && [ -f {h}/alone.sh ] && echo OK'), 'Oasis did not go across'
    command = {'on': f'rm -f {h}/boot-once {h}/boot-skip {h}/boot-tries; touch {h}/boot; sync',
               'once': f'rm -f {h}/boot-skip {h}/boot-tries; touch {h}/boot-once; sync',
               'off': f'rm -f {h}/boot {h}/boot-once {h}/boot-skip {h}/boot-tries; sync'}.get(what)
    if command:
        dev.shell(command)
    state = {f: 'YES' in dev.shell(f'[ -e {h}/{f} ] && echo YES') for f in ('boot', 'boot-once', 'boot-skip')}
    tries = dev.shell(f'cat {h}/boot-tries 2>/dev/null').strip() or '0'
    print(f'boot: {state["boot"]}, boot-once: {state["boot-once"]}, boot-skip: {state["boot-skip"]}, tries: {tries}')
    if not knows:
        print('This image has no boot choice: the next power-on is SonixOS, whatever these say.')
    elif state['boot-skip'] or int(tries) >= 3 or not (state['boot'] or state['boot-once']):
        print('The next power-on is SonixOS.')
    else:
        print('The next power-on is Oasis' + ('.' if state['boot'] else ', once.'))


def stock_image(dev):
    """The AP80 Pro Max's image with the choice of Oasis (D186): its hiby_player.sh reads oasis_boot_key."""
    return 'YES' in dev.shell('[ -x /usr/bin/oasis_boot_key ] && grep -q oasis_boot_key /usr/bin/hiby_player.sh && echo YES')


def stock_install(dev, evidence, boot_on):
    """Oasis in the AP80's own storage, where the image's boot script looks (D186): the checked build, its fonts and
    ap80-boot.sh. HiBy OS stays what starts (boot-off) unless boot_on."""
    assert stock_image(dev), "This is Hidizs' own image, with no boot choice: flash the image with it first (image-ap80)"
    checked(evidence, dev.player())
    running = dev.oasis_from_image()  # Oasis from the image: replaced under it, and the player restarted (D187)
    assert running or not dev.session_pid(), 'A session is running; end it first: session.py stop'
    h = ALONE_HOME
    files = [(BINARY, 'oasis-ui'), (ROOT / 'image-ap80/ap80-boot.sh', 'ap80-boot.sh')]
    files += [(f, 'fonts/' + f.name) for f in (ROOT / 'package/fonts').iterdir() if f.is_file()]
    # Sonix's own words (Wi-Fi transfer's page, the engine's notices): Hidizs' image has none of its language files,
    # so they go beside Oasis, where it looks when the image has none (D227, D251). From the Sonix checkout the build
    # was made against, its sonix-packer/assets/<player>/usr/resource/sonix/language, named by OASIS_SONIX_LANGUAGE.
    language = os.environ.get('OASIS_SONIX_LANGUAGE')
    # A Windows adb.exe run from WSL reads only what is under /mnt/<drive>: a copy of the folder there, not the
    # checkout's own under /root.
    assert not language or not language.startswith('/root/') or 'adbw' not in str(dev.base[0]), \
        'OASIS_SONIX_LANGUAGE must be a folder adb.exe can read: copy it under /mnt/<drive> first'
    if language:
        words = sorted(f for f in Path(language).iterdir() if f.suffix == '.ini')
        assert any(f.name == 'English.ini' for f in words), f'No English.ini in {language}'
        files += [(f, 'language/' + f.name) for f in words]
    elif 'YES' not in dev.shell(f'[ -f {h}/language/English.ini ] && echo YES'):
        print("Sonix's language files are not on the player, and OASIS_SONIX_LANGUAGE names none: its words will show as tags.")
    free = dev.shell('df -k /usr/data | tail -n 1').split()
    need = sum(f.stat().st_size for f, _ in files)
    assert int(free[3]) * 1024 > need or dev.shell(f'ls {h}/oasis-ui 2>/dev/null').strip(), \
        f'Not enough room on /usr/data for {need} bytes: ' + ' '.join(free)
    # boot-off first, so a power-on in the middle of this starts HiBy OS, not half an Oasis
    assert 'CREATED' in dev.shell(f'mkdir -p {h}/fonts {h}/language && touch {h}/boot-off && sync && echo CREATED')
    changed = False
    for local, name in files:
        new = f'{h}/{name}.new'
        remote, moved = shlex.quote(f'{h}/{name}'), shlex.quote(new)  # a language file's name can have a space in it
        if dev.shell(f'sha256sum {remote} 2>/dev/null').split()[:1] != [sha(local)]:
            if name == 'oasis-ui':
                # What is known of updates goes with the program it was about (D107), as install_alone does: the
                # note of which build runs, or Software update and About go on naming the one before (D251).
                dev.shell(f'cd {h} && rm -f update-trial update-failed update-offered installed.txt previous.txt oasis-ui.previous')
            # beside it, then moved: a program or script running from the file keeps the one it opened
            dev.push(local, new)
            assert 'MOVED' in dev.shell(f'chmod {"700" if name == "oasis-ui" else "644"} {moved} && '
                                        f'mv -f {moved} {remote} && sync && echo MOVED')
            changed = True
    dev.shell(f'chmod 700 {h}/oasis-ui; chmod 644 {h}/ap80-boot.sh; rm -f {h}/boot-skip {h}/boot-tries; sync')
    if boot_on:
        dev.shell(f'rm -f {h}/boot-off; sync')
    stock_boot_status(dev)
    if running and changed and boot_on:
        print('Restarting into the new one: ' + ('Oasis is back' if dev.oasis_back() else 'Oasis did not come back'))


def stock_boot_status(dev):
    h = ALONE_HOME
    image = stock_image(dev)
    state = {f: 'YES' in dev.shell(f'[ -e {h}/{f} ] && echo YES') for f in ('oasis-ui', 'ap80-boot.sh', 'boot-off', 'boot-skip')}
    tries = dev.shell(f'cat {h}/boot-tries 2>/dev/null').strip() or '0'
    print(f'image with the choice: {image}, Oasis installed: {state["oasis-ui"] and state["ap80-boot.sh"]}, '
          f'boot-off: {state["boot-off"]}, boot-skip: {state["boot-skip"]}, tries: {tries}')
    if not image or not (state['oasis-ui'] and state['ap80-boot.sh']):
        print('The next power-on is HiBy OS.')
    elif state['boot-off'] or state['boot-skip'] or int(tries) >= 6:
        print('The next power-on is HiBy OS (Play held at power-on is HiBy OS too).')
    else:
        print('The next power-on is Oasis (Play held at power-on for HiBy OS).')


def rest(dev, evidence, stamp, pids):
    """With no SonixOS to come back to, the boot script's rest, asked for once: nothing started,
    the card up, for a check and an install. A reboot, or the power key held, starts Oasis again."""
    dev.shell(f'touch {ALONE_HOME}/boot-rest; sync')
    dev.shell('; '.join(f'kill -TERM {p}' for p in pids) if pids else 'reboot')
    time.sleep(5)
    at_rest = False
    for _ in range(60):
        time.sleep(2)
        try:  # the player is away while it restarts
            at_rest = 'YES' in dev.shell('[ -f /tmp/oasis-at-rest ] && echo YES')
            if at_rest:
                break
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            continue
    assert at_rest, 'The player did not come to rest. ADB still answers: adb shell reboot starts it afresh'
    log = dev.shell(f'grep -q OASIS_ {ALONE_KEPT} && cat {ALONE_KEPT}')
    report = {'action': 'stop', 'alone': True, 'at_rest': True, 'serial': dev.serial, 'unit': dev.unit, 'stopped': pids,
              'uptime': dev.shell('cat /proc/uptime').split()[0], 'log': log}
    (evidence / f'session-end-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print('\n'.join(l for l in log.splitlines() if l.startswith(('OASIS_CARD', 'OASIS_SESSION', 'OASIS_STANDBY', 'DISPLAY_'))))
    print(f'At rest, up {report["uptime"]} s; card mounted: ' + ('yes' if 'YES' in dev.shell(f'grep -q " {CARD} " /proc/mounts && echo YES') else 'no'))


def stop_alone(dev, evidence, stamp, pids):
    """Oasis on its own ends into its launcher's reboot; SonixOS is what comes back,
    once if Oasis is what the player boots now (D83)."""
    if not dev.has_sonix():
        return rest(dev, evidence, stamp, pids)
    dev.shell(f'{{ [ -f {ALONE_HOME}/boot ] || [ -x {IMAGE_HOME}/oasis-ui ]; }} && touch {ALONE_HOME}/boot-skip; sync')
    dev.shell('; '.join(f'kill -TERM {p}' for p in pids) if pids else 'reboot')
    time.sleep(5)
    log = ''
    for _ in range(60):
        time.sleep(2)
        try:  # the player is away while it restarts, and the card comes up with SonixOS
            if dev.shell('pidof sonix_player').strip():
                log = dev.shell(f'grep -q OASIS_ {ALONE_KEPT} && cat {ALONE_KEPT}')
                if log:
                    break
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            continue
    _, state, _ = dev.sonix()
    report = {'action': 'stop', 'alone': True, 'serial': dev.serial, 'unit': dev.unit, 'stopped': pids, 'sonix_state': state,
              'uptime': dev.shell('cat /proc/uptime').split()[0], 'log': log}
    (evidence / f'session-end-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print('\n'.join(l for l in log.splitlines() if l.startswith(('OASIS_CARD', 'OASIS_SESSION', 'OASIS_STANDBY', 'DISPLAY_'))))
    print(f'SonixOS is back, state {state}, up {report["uptime"]} s')
    assert state not in 'TZX', 'Sonix did not come back running'


def stop(dev, evidence, stamp):
    pids = dev.session_pid()
    if not dev.shell('pidof sonix_player').strip():
        return stop_alone(dev, evidence, stamp, pids)
    for p in pids:
        dev.shell(f'kill -TERM {p}')
    log = ''
    for _ in range(30):
        time.sleep(1)
        if not dev.session_pid():
            break
    log = dev.shell(f'cat {LOG}')
    _, state, _ = dev.sonix()
    restored = 'DISPLAY_LEASE_RESTORED backup=1 resume=1 error=0' in log
    report = {'action': 'stop', 'serial': dev.serial, 'unit': dev.unit, 'stopped': pids, 'sonix_state': state,
              'restored': restored, 'log': log}
    (evidence / f'session-end-{stamp}.json').write_text(json.dumps(report, indent=2) + '\n')
    print('\n'.join(l for l in log.splitlines() if l.startswith(('OASIS_', 'DISPLAY_'))))
    print(f'Sonix state: {state}; restored: {restored}')
    assert state not in 'TZX', 'Sonix did not resume'


def remove_alone(dev):
    assert not dev.session_pid(), 'A session is running; end it first'
    dev.shell(f'rm -rf {ALONE_HOME}; sync')
    assert 'GONE' in dev.shell(f'[ -e {ALONE_HOME} ] || echo GONE'), 'Could not remove ' + ALONE_HOME
    print('Removed ' + ALONE_HOME)


def update_address(dev, address):
    """Where a development build looks for its update over Wi-Fi (D338): a stand-in's address in
    /usr/data/oasis/update-address.txt, or with none given the plain address again. Read as a session starts; a release
    never reads it. No access code: one is refused, as no code goes on a player."""
    path = f'{ALONE_HOME}/update-address.txt'
    if not address:
        dev.shell(f'rm -f {path}; sync')
        print('The update over Wi-Fi reads https://updates.hifioasis.com/firmware/stable.json again, from the next start')
        return
    assert re.fullmatch(r'https?://[A-Za-z0-9.:\[\]-]+(/[A-Za-z0-9._~%-]*)*', address), \
        'An http:// or https:// address of letters, digits and . _ ~ - only'
    assert '/a/' not in address and '@' not in address, 'No access code or sign-in goes on a player (D338)'
    dev.shell(f"printf '%s\\n' {shlex.quote(address)} > {path}; sync")
    print(f'The update over Wi-Fi reads {address} from the next start (a development build only)')


def main():
    global BINARY  # per player: the F28 has its own (D275)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('action', choices=['update-file', 'check', 'start', 'status', 'stop', 'install', 'launch', 'alone', 'remove-alone', 'charge-test', 'boot',
                                           'update-address'])
    parser.add_argument('what', nargs='?', choices=['on', 'off', 'once', 'image', 'status'], help='for boot')
    parser.add_argument('--ready', action='store_true',
                        help='Device awake, Sonix playback stopped, user ready for a session')
    parser.add_argument('--adb', default=os.environ.get('OASIS_ADB') or shutil.which('adb') or 'adb')
    parser.add_argument('--serial')
    parser.add_argument('--binary', type=Path, help='for update-file: another checked build, such as the F28\'s')
    parser.add_argument('--key', help='for update-file: the key to sign with (else OASIS_FIRMWARE_KEY, else the development key)')
    parser.add_argument('--address', help='for update-address: a stand-in for the update service; none puts the plain one back')
    args = parser.parse_args()
    if args.action == 'boot' and not args.what:
        parser.error('boot needs on, off, once, image or status')
    if args.action in ('start', 'launch', 'alone', 'charge-test') and not args.ready:
        parser.error(args.action + ' needs --ready once Sonix is stopped and you are ready')
    evidence = ROOT / 'evidence'
    evidence.mkdir(exist_ok=True)
    if args.action == 'update-file': # no player needed
        BINARY = args.binary or BINARY
        assert BINARY.is_file(), 'Build first: make -f Makefile.sonix (see docs/BUILD-AND-TEST.md)'
        update_file(evidence, args.key)
        return
    dev = Device(args.adb, args.serial)
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S.%fZ')
    entry = PLAYERS[dev.player()]
    BINARY = entry.get('binary', BINARY)  # the F28's own, for its glibc 2.16 (D275)
    assert BINARY.is_file(), f'Build first: make -f Makefile.sonix, into {BINARY.parent} (see docs/BUILD-AND-TEST.md)'
    if 'actions' in entry and args.action not in entry['actions']:
        sys.exit(f'On the {entry["name"]} so far: ' + ', '.join(entry['actions']) + ' (docs/F28-PORT.md)')
    if dev.is_stock():  # the AP80 Pro Max on HiBy OS: a check, Oasis alone and its end, and its image's boot choice
        if args.action not in ('check', 'status', 'alone', 'stop', 'remove-alone', 'install', 'boot'):
            sys.exit(NOT_ON_STOCK)
        if args.action == 'install':
            return stock_install(dev, evidence, False)
        if args.action == 'boot':
            assert args.what in ('on', 'off', 'status'), 'On the AP80: boot on, off or status'
            if args.what == 'on':
                return stock_install(dev, evidence, True)
            if args.what == 'off':
                assert stock_image(dev), "This is Hidizs' own image: HiBy OS is all it starts"
                dev.shell(f'touch {ALONE_HOME}/boot-off; rm -f {ALONE_HOME}/boot-tries; sync')
            return stock_boot_status(dev)
        if args.action == 'stop':
            return stock_stop(dev, evidence, stamp)
        if args.action == 'status':
            pids = dev.session_pid()
            hiby = dev.shell('pidof hiby_player').strip()
            print('Session running: ' + (', '.join(pids) if pids else 'no'))
            print('HiBy: ' + ('running, pid ' + hiby if hiby else 'not running') + '; card at /mnt/sd_0: '
                  + ('yes' if 'YES' in dev.shell(f'grep -q " {CARD} " /proc/mounts && echo YES') else 'no'))
            print(dev.shell(f'tail -n 15 {ALONE_LOG} 2>/dev/null'))
            return
    if args.action == 'check':
        check(dev, evidence, stamp)
    elif args.action == 'start':
        start(dev, evidence, stamp)
    elif args.action == 'stop':
        stop(dev, evidence, stamp)
    elif args.action == 'install':
        install(dev, evidence, stamp)
    elif args.action == 'launch':
        launch(dev, evidence, stamp)
    elif args.action == 'alone':
        alone(dev, evidence, stamp)
    elif args.action == 'remove-alone':
        remove_alone(dev)
    elif args.action == 'charge-test':
        charge_test(dev, evidence, stamp)
    elif args.action == 'boot':
        boot(dev, args.what, evidence)
    elif args.action == 'update-address':
        update_address(dev, args.address)
    else:
        pids = dev.session_pid()
        print('Session running: ' + (', '.join(pids) if pids else 'no'))
        print(dev.shell(f'tail -n 15 {ALONE_LOG if dev.shell("pidof sonix_player").strip() == "" else LOG} 2>/dev/null'))


if __name__ == '__main__':
    main()
