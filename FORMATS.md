# DBH data formats (verified against Steam build exe sha256 ecf52321…)

## BigFile_PC.idx (big-endian) — verified 2026-11-24, all entries parse to exact file size

- 0x00 `QUANTICDREAMTABINDEX`, 0x14 u32 0x12, then padding (`ZEP…`), u32 count at **0x65** (373,748), entries at 0x69.
- Entry, 28 bytes: `classId, 1, objId, offset, size, size2, fileIdx`.
  - fileIdx 0 → `BigFile_PC.dat`, n → `BigFile_PC.dNN` (1–29). Offsets are 0x800-aligned within that file.
  - size2 ≠ 0 on ~2,500 entries (meaning unknown; HYPOTHESIS: uncompressed/payload size of segs objects).
- `BigFile_PC.dep`: same magic; dependency table (not parsed yet).

## Object payloads

Most objects start with `QZIP\0` + 8-char tag, or `COM_CONT` (container: u32 ver, u32 size, u32 nrefs, refs of
(u32 cls, u32 oid, u8) …, then `LOADCONT` + inner tag). Some (class 0x1d) are wrapped in `segs`.

### segs (little-endian)
`segs` u16 ver(1) u16 nchunks u32 fullsize u32 zsize; nchunks × (u16 zsz, u16 sz, u32 off1) (0 means 65536).
Data base = (16 + 8n) rounded up to 16; chunk i is at base + off1 − 1; each is a zlib stream, or stored when zsz == sz.

### Class → tag map (sampled)

| class | count | tag | meaning |
|---|---|---|---|
| 0x0003 | 2649 | COM_CONT | ? |
| 0x001d | 3265 | segs / DC_INFO DC_DATA | generic data containers (26 GB) |
| 0x003f | 855 | SBCHK___ | **Lua 5.1 bytecode** scripts |
| 0x03f8 | 1327 | LOCALIZ_ | **localization tables** (UI, subtitles, objectives) |
| 0x03ff/0x0407 | | CSNDEVNT | sound events |
| 0x0409 | 80976 | CSNDDATA | voice/sfx WAV per language (key + `_FRE` etc.) |
| 0x07f1 | 24562 | ANIMDATA | animations |
| 0x082e | 1 | FONT____ | |
| 0x0859 | 1 | FILETEXT | |
| 0x08a4 | 24555 | EVENTS__ | |
| 0x08b5/0x08b6 | | ETF_RAW_/ETF_RAWL | facial/lipsync data (HYPOTHESIS) |
| 0x0ffb | 80976 | HEADER__ | sound header containers |
| 0x10c0 | 5479 | SCRIPT / SEQ_CHK_ | scene scripts / sequences |
| 0x10ed | 6 | SCPTBANK | |
| 0x36b0 | 79 | NAVM____ | navmesh |
| 0x4a38 | 1156 | NOCHK___ | ? (contains dialogue keys) |

### LOCALIZ_ (little-endian) — `tools/loc.py`
`LOCALIZ_` u32 ver(6) u32 size u32 nlang; per language: u8 flag, u32 len + code (`ENG`…), u32 count,
count × (u32 klen, key, u32 tbytes, UTF-16LE text, u32 flags), then u32 nlinks,
nlinks × (u32 klen, key, u8 has; if has: u8, u32 cls(0xffb), u32 oid) — voice links.
All 1327 objects parse (v5 tables have one extra byte after size).

Text markup seen: `{S}` (spoken line marker), `{*N}` (timing cue split points), `{*TC:a|b}`, `{B…}`,
`<QD_NORMAL>`, `<QD_THIN>` (font weights), `<QD_BR>` (line break), `<img src='BH_Triangle' …/>` (button glyphs).
Key families: `X<chapter><scene>_*` dialogue subtitles, `THOUGHTS_*` objectives / mind-palace text,
`MENU_FLOWCHART_*` flowchart nodes, `MENU_OBSERVATION_*` scan labels, `GUI_*` UI and gallery text.
