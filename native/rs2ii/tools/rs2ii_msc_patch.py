#!/usr/bin/env python3
"""The RS2 II's card driver with its shared power count corrected (TEST-HISTORY, November 27, 2026).

HiBy's /module_driver/soc_msc.ko (sha256 bff89201...) switches the card's power through one GPIO shared by both
slots (PC27, `shared_pwr_gpio`), counted in `shared_pwr_users`. `ingenic_mmc_set_ios()` adds one at every call
whose power mode is up or on, which the MMC core makes at each clock, bus width and timing change too, and takes
one away only at power off: the count never gets back to 0, so the card stays powered through every sleep.

This makes a copy in which only the power-up call counts, as the core makes one power-up for each power-off. The
call with the power mode on returns before the count. It uses the per-slot regulator branch, which the RS2 II never
takes (`msc0_pwr_regulator=-1`, `msc1_pwr_regulator=-1` in HiBy's soc_msc.sh): six words in .text, nothing moved, no
relocation touched. The stock file is read, never changed.

    python3 rs2ii_msc_patch.py STOCK_soc_msc.ko OUT_soc_msc.ko
"""
import hashlib
import struct
import sys

STOCK_SHA256 = 'bff89201f3d325fe9463db6d5ec80996c7d73f2a6300fd8c1e331a62e558cc36'
PATCHED_SHA256 = '53abbef6bbe6c0189f83a84021b7ae3bc8af7aa81d188c1176d9b0efd8fc811d'
TEXT_OFFSET = 0x60  # .text in the file (readelf -S)

# .text address: (stock word, new word). ingenic_mmc_set_ios is at 0x174c; s4 holds the ios, s0 the host.
WORDS = {
    0x1a78: (0x8e0402d0, 0x92880008),  # lw a0,720(s0) (the regulator)  ->  lbu t0,8(s4) (ios->power_mode)
    0x1a7c: (0x1080000f, 0x31080002),  # beqz a0,1abc                   ->  andi t0,t0,2 (MMC_POWER_ON is 2, UP 1)
    0x1a80: (0x2c82f001, 0x1500007d),  # sltiu v0,a0,-4095              ->  bnez t0,1c78 (return: nothing to count)
    0x1a84: (0x1040000e, 0x00000000),  # beqz v0,1ac0                   ->  nop
    # 0x1a88 lui s3,%hi(.data) is kept: the shared path reads the GPIO's number through s3
    0x1a8c: (0x92020960, 0x1000000c),  # lbu v0,2400(s0)                ->  b 1ac0 (the shared power, as before)
    0x1a90: (0x1440007a, 0x00000000),  # bnez v0,1c7c                   ->  nop
}


def main(stock_path, out_path):
    data = bytearray(open(stock_path, 'rb').read())
    if hashlib.sha256(data).hexdigest() != STOCK_SHA256:
        sys.exit('not HiBy\'s RS2 II soc_msc.ko (sha256 %s...)' % STOCK_SHA256[:8])
    for address, (old, new) in WORDS.items():
        at = TEXT_OFFSET + address
        if struct.unpack('<I', data[at:at + 4])[0] != old:
            sys.exit('unexpected word at .text+0x%x' % address)
        data[at:at + 4] = struct.pack('<I', new)
    if hashlib.sha256(data).hexdigest() != PATCHED_SHA256:
        sys.exit('the result is not the checked one')
    open(out_path, 'wb').write(data)
    print('%s: sha256 %s' % (out_path, PATCHED_SHA256))


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
