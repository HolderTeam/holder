# Stopwords

Each `<code>.txt` is Snowball's stopword list for that language, copied unchanged from
[snowball-website](https://github.com/snowballstem/snowball-website) (`algorithms/<language>/stop.txt`,
commit `70b7b4840ac335a42127da4022b555268f8c20ae`), under the 3-clause BSD licence in [LICENSE](LICENSE).

- **Format:** `|` starts a comment; the words before it on a line are stopwords.
- **[languages.json](languages.json):** each list's Snowball name, and the other ISO 639 codes that select it.
- **Generated from these files:** core's table (`core/src/text/StopwordData.cpp`), which holds each word
  folded as the tokeniser folds words, and with ’ as well as ' where a word has an apostrophe.

To update, copy the new `stop.txt` files over these, change the commit above, and run `make -C contract update`.
