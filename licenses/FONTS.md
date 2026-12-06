# Fonts

What each font file says of itself in its name table, and the licence it comes under. Oasis Core's own package
(`native/rs2ii/package/fonts`) carries two of them, `default.otf` and `bold.otf`. The rest are upstream Sonix's, in
`sonix-player/assets/fonts` and `sonix-packer/assets/<player>/usr/resource/sonix/fonts`, and are in the public copy
because Sonix's source is.

| File | Face | Copyright, as the file says | Licence |
| --- | --- | --- | --- |
| `default.otf`, `bold.otf` | MiSans, MiSans Bold 4.003 (made by Hanyi Fonts) | Copyright © 2020-2023 Beijing Xiaomi Mobile Software Co.,Ltd. All Rights Reserved. | Xiaomi's MiSans font licence agreement, published with the font at `https://hyperos.mi.com/font`. The file names no licence and none came with it; its text is not copied here. Not an open-source licence. |
| `arabic.otf`, `arabic-bold.otf` | MiSans Arabic (made by Hanyi Fonts) | Copyright © 2020-2024 Beijing Xiaomi Mobile Software Co.,Ltd. All Rights Reserved. | As MiSans. |
| `thai.otf`, `thai-bold.otf` | MiSans Thai (made by Monotype Imaging Inc.) | Copyright © Beijing Xiaomi Mobile Software Co.,Ltd. All Rights Reserved. | As MiSans. |
| `korean.otf`, `korean-bold.otf` | Sonix Hangul, cut from Pretendard | Copyright © 2023 Kil Hyung-jin. Modified for Sonix Player: Hangul subset, static weight, rescaled. | SIL Open Font License 1.1: [its text](OFL-1.1.txt). |

Left out of the public copy, as neither comes under a licence that lets it be passed on:

- Bookerly (`fonts/ebook` in Sonix's packer), Amazon's reading face, made by Dalton Maag.
- FOT-Rodin NTLG Pro M and DB (`japanese.otf` and `japanese-bold.otf` in Sonix's packer), a commercial face: "Copyright ©
  2003 Fontworks Japan, Inc. All Rights Reserved." Sonix draws kana and kanji with it where its interface is in
  Japanese, and from the interface face without it.

The Oasis interface uses `default.otf` and `bold.otf` alone. HiFi Oasis decided on 2026-11-05 to keep MiSans in what
it distributes, knowing its licence is Xiaomi's own (D135, [Project decisions](../docs/PROJECT-DECISIONS.md)).
