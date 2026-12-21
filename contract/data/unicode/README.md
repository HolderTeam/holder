Unicode 16.0.0 character data, copied unchanged from unicode.org under the Unicode License v3
(`LICENSE`), for the Python text reference (`test_support/text_reference.py`): Python's
`unicodedata` lacks grapheme-break and emoji properties. 16.0.0 is the version Python 3.14's
`unicodedata` and recent utf8proc follow. Older Pythons and utf8proc builds agree on the characters
the example texts use, which a test keeps to the oldest supported Python's version. Update both
files together.

- `GraphemeBreakProperty.txt`: https://www.unicode.org/Public/16.0.0/ucd/auxiliary/GraphemeBreakProperty.txt
- `emoji-data.txt`: https://www.unicode.org/Public/16.0.0/ucd/emoji/emoji-data.txt
