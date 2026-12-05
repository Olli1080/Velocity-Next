# Text encodings

Read-only decoding of Xbox 360 era text files into `QString` for the text
viewer (`textdialog.cpp`). It needs no Windows API and no ICU, so it behaves
the same on every platform. Nothing here encodes text back.

## Supported encodings

| Encoding     | Code page | Usage on Xbox 360                        | Decoded by       |
|--------------|-----------|------------------------------------------|------------------|
| UTF-8        | –         | Modern configs, XML, JSON                | Qt               |
| UTF-16 LE/BE | –         | Profiles, gamertags, STFS metadata       | Qt               |
| Latin-1      | –         | Western/ASCII fallback                   | Qt               |
| Shift-JIS    | CP932     | Japanese scripts and menus               | `CodePageDecoder` |
| GBK          | CP936     | Simplified Chinese localizations         | `CodePageDecoder` |
| UHC / EUC-KR | CP949     | Korean localizations                     | `CodePageDecoder` |
| Big5         | CP950     | Traditional Chinese (Taiwan/HK releases) | `CodePageDecoder` |

## Files

```
core/text/
 ├── EncodingDetector.h / .cpp   BOM + heuristic detection, creates the decoders
 ├── CodePageDecoder.h / .cpp    one decoder for the four double-byte code pages
 └── codepages/cp9xx.bin         the code pages' double-byte grids (Qt resource)
tools/codepage_grid.py           builds a grid from a Unicode.org mapping file
```

The grids are compiled into `velocity_core` with `qt_add_resources` under
`:/codepages/`, and each is loaded the first time its code page is decoded.

## Decoding

- Bytes below 0x80 are ASCII.
- CP932 only: 0xA1–0xDF are half-width katakana (U+FF61–U+FF9F).
- A lead byte takes the next byte as its trail byte; the pair is looked up in
  the grid, and an unmapped pair becomes one U+FFFD. Lead bytes:
  CP932 0x81–0x9F, 0xE0–0xEF, 0xFA–0xFC; CP936 0x81–0xFE;
  CP949 0xA1–0xFE; CP950 0xA1–0xF9.
- A lead byte at the end and any other byte become U+FFFD.

## Grid format

`"VCPG"`, then four bytes (lowest and highest lead byte, lowest and highest
trail byte), then one little-endian u16 per pair in that rectangle, lead-major;
0 means unmapped. To rebuild one, run the generator on the Microsoft mapping
file from <https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/WINDOWS/>:

```
python tools/codepage_grid.py CP932.TXT Velocity/core/text/codepages/cp932.bin
```

## Detection

1. BOM: UTF-8, UTF-16 LE/BE.
2. UTF-16 LE without BOM: many zero bytes at odd offsets in the first 100 bytes.
3. Pure ASCII or valid UTF-8 → UTF-8.
4. Otherwise score lead/trail pairs in the first 8 KB: CP949 4 points,
   CP932 and CP950 3, CP936 2; the best score of at least 10 wins.
5. Else Latin-1.

The viewer shows the detected encoding and lets the user override it.
