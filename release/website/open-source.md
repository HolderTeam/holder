---
layout: default
title: The open source behind Holder
permalink: /open-source/
groups:
  - title: Storage, search and privacy
    projects:
      - name: SQLite
        url: https://www.sqlite.org/
        licence: Public domain
        licence_url: https://www.sqlite.org/copyright.html
        contribution: >
          SQLite gives Holder an embedded database and an FTS5 full-text index. You can search your
          cards and indexed documents locally without running a separate database server.
      - name: libgit2
        url: https://libgit2.org/
        licence: GPL with linking exception
        licence_url: https://github.com/libgit2/libgit2/blob/main/COPYING
        contribution: >
          libgit2 gives Holder direct access to Git repositories. Holder can show card history,
          restore earlier revisions and sync projects through Git from inside the app.
      - name: libsodium
        url: https://doc.libsodium.org/
        licence: ISC
        licence_url: https://github.com/jedisct1/libsodium/blob/master/LICENSE
        contribution: >
          libsodium supplies the authenticated encryption used for private project data. It gives
          Holder established library routines for protecting project contents and checking their integrity.
      - name: OpenSSL
        url: https://openssl-library.org/
        licence: OpenSSL licensing
        licence_url: https://openssl-library.org/source/license/
        contribution: >
          Holder uses OpenSSL for operations including password-based key derivation and signing
          requests to S3-compatible storage. That lets Holder build on maintained cryptographic implementations.
      - name: Snowball (libstemmer)
        url: https://snowballstem.org/
        licence: BSD 3-Clause
        licence_url: https://snowballstem.org/license.html
        contribution: >
          Snowball reduces related word forms to a shared stem in Holder's text-processing API.
          That lets scripts group word variants when analysing text in supported languages.
      - name: utf8proc
        url: https://github.com/JuliaStrings/utf8proc
        licence: utf8proc licence and Unicode data terms
        licence_url: https://github.com/JuliaStrings/utf8proc/blob/master/LICENSE.md
        contribution: >
          utf8proc handles Unicode normalisation and case folding in Holder's text processing.
          This lets search treat equivalent text consistently across different ways of entering it.

  - title: Documents and languages
    projects:
      - name: Poppler
        url: https://poppler.freedesktop.org/
        licence: Poppler licence
        licence_url: https://gitlab.freedesktop.org/poppler/poppler/-/blob/master/COPYING
        contribution: >
          Poppler renders PDFs for the desktop viewer and extracts embedded text for the daemon.
          You can read an attachment and search its contents in Holder.
      - name: Tesseract
        url: https://tesseract-ocr.github.io/
        licence: Apache 2.0
        licence_url: https://github.com/tesseract-ocr/tesseract/blob/main/LICENSE
        contribution: >
          Tesseract recognises text in image attachments and scanned PDF pages on your computer.
          That makes scans available to search alongside documents that already contain text.
      - name: Leptonica
        url: https://www.leptonica.org/
        licence: Leptonica licence
        licence_url: https://github.com/DanBloomberg/leptonica/blob/master/leptonica-license.txt
        contribution: >
          Leptonica decodes PNG and JPEG attachments into images Tesseract can recognise.
          This makes ordinary photos and screenshots available to Holder's text extraction.
      - name: ICU
        url: https://icu.unicode.org/
        licence: ICU licensing
        licence_url: https://github.com/unicode-org/icu/blob/main/LICENSE
        contribution: >
          ICU finds sentence boundaries when Holder prepares documents for translation.
          Its locale-aware rules help Holder send complete sentences to the translation engine.
      - name: CTranslate2
        url: https://opennmt.net/CTranslate2/
        licence: MIT
        licence_url: https://github.com/OpenNMT/CTranslate2/blob/master/LICENSE
        contribution: >
          CTranslate2 runs Holder's installed translation models on the CPU. After installing a
          language pack, you can translate extracted document text on your own computer.
      - name: SentencePiece
        url: https://github.com/google/sentencepiece
        licence: Apache 2.0
        licence_url: https://github.com/google/sentencepiece/blob/master/LICENSE
        contribution: >
          SentencePiece turns text into the subword tokens many of Holder's translation models expect
          and turns their output back into readable text. It gives those packs a common tokenizer.
      - name: libarchive
        url: https://www.libarchive.org/
        licence: libarchive licensing
        licence_url: https://github.com/libarchive/libarchive/blob/master/COPYING
        contribution: >
          libarchive reads the ZIP files that distribute translation packs. Holder can unpack the
          model files itself, so installing a language pack needs no separate archive tool.
      - name: MD4C
        url: https://github.com/mity/md4c
        licence: MIT
        licence_url: https://github.com/mity/md4c/blob/master/LICENSE.md
        contribution: >
          MD4C parses Markdown so Holder can pick out tags in card text and distinguish them from
          lookalikes in code. That makes tags better reflect how you wrote the card.

  - title: Desktop and Android
    projects:
      - name: GTK
        url: https://www.gtk.org/
        licence: GTK licence
        licence_url: https://github.com/GNOME/gtk/blob/main/COPYING
        contribution: >
          GTK provides Holder's desktop windows, controls and input handling. The same toolkit lets
          Holder share its desktop interface across Linux, macOS and Windows.
      - name: Libadwaita
        url: https://gnome.pages.gitlab.gnome.org/libadwaita/
        licence: Libadwaita licence
        licence_url: https://github.com/GNOME/libadwaita/blob/main/COPYING
        contribution: >
          Libadwaita supplies the desktop app's higher-level widgets, including preferences and
          navigation, so those parts of Holder use familiar, consistent controls.
      - name: GtkSourceView
        url: https://gnome.pages.gitlab.gnome.org/gtksourceview/gtksourceview5/
        licence: LGPL 2.1 or later
        licence_url: https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html
        contribution: >
          GtkSourceView is the text editor behind Holder's desktop card editor. Its Markdown
          highlighting makes the structure of a card easier to see while you write.
      - name: libspelling
        url: https://github.com/GNOME/libspelling
        licence: LGPL 2.1 or later
        licence_url: https://github.com/GNOME/libspelling#readme
        contribution: >
          libspelling adds spell checking to the desktop card editor. It uses installed dictionaries
          to flag likely typos as you write.
      - name: Jetpack Compose
        url: https://developer.android.com/compose
        licence: Apache 2.0
        licence_url: https://github.com/androidx/androidx/blob/androidx-main/LICENSE.txt
        contribution: >
          Jetpack Compose builds Holder's Android interface from reusable UI components. Card lists,
          editors and settings can update as their underlying data changes.
      - name: commonmark-java
        url: https://github.com/commonmark/commonmark-java
        licence: BSD 2-Clause
        licence_url: https://github.com/commonmark/commonmark-java/blob/main/LICENSE.txt
        contribution: >
          commonmark-java parses card Markdown on Android. Its extensions let Holder interpret
          features such as tables and task lists on mobile.

  - title: APIs, automation and analysis
    projects:
      - name: Boost
        url: https://www.boost.org/
        licence: Boost Software License 1.0
        licence_url: https://www.boost.org/doc/user-guide/bsl.html
        contribution: >
          Boost.Asio and Boost.Beast handle networking and HTTP in the daemon, which serves the
          desktop app and API clients. Holder builds on libraries admitted through Boost's formal review process.
      - name: libcurl
        url: https://curl.se/libcurl/
        licence: curl licence
        licence_url: https://curl.se/docs/copyright.html
        contribution: >
          libcurl handles the daemon's outgoing HTTP requests, including model downloads and cloud
          storage transfers. Holder reuses the same mature transfer library across platforms.
      - name: JSON for Modern C++ (nlohmann/json)
        url: https://json.nlohmann.me/
        licence: MIT
        licence_url: https://github.com/nlohmann/json/blob/develop/LICENSE.MIT
        contribution: >
          This library reads and writes JSON in Holder's C++ code. It gives the daemon and command-line
          tools a common way to work with structured data for clients and scripts.
      - name: yaml-cpp
        url: https://github.com/jbeder/yaml-cpp
        licence: MIT
        licence_url: https://github.com/jbeder/yaml-cpp/blob/master/LICENSE
        contribution: >
          yaml-cpp reads and writes the YAML front matter in cards and saved AI messages.
          Their metadata can travel with the text in human-readable files.
      - name: HTTPX
        url: https://www.python-httpx.org/
        licence: BSD 3-Clause
        licence_url: https://github.com/encode/httpx/blob/master/LICENSE.md
        contribution: >
          HTTPX handles requests from Holder's Python kit. Python users can automate work against
          Holder's API through the kit without having to manage HTTP requests themselves.
      - name: pandas
        url: https://pandas.pydata.org/
        licence: BSD 3-Clause
        licence_url: https://github.com/pandas-dev/pandas/blob/main/LICENSE
        contribution: >
          The optional pandas adapter turns Holder project records into tables. You can filter,
          group and summarise cards, links and other records in a Python notebook or script.
      - name: NetworkX
        url: https://networkx.org/
        licence: BSD 3-Clause
        licence_url: https://github.com/networkx/networkx/blob/main/LICENSE.txt
        contribution: >
          The optional NetworkX adapter turns cards and their links into a graph. You can explore
          how ideas are connected with the same tools used for other kinds of network analysis.

  - title: Optional companion tools
    projects:
      - name: GitHub CLI
        url: https://cli.github.com/
        licence: MIT
        licence_url: https://github.com/cli/cli/blob/trunk/LICENSE
        contribution: >
          GitHub CLI helps Holder set up a remote project repository on GitHub. It makes it easier
          to get Git-based sync working across your computers.
      - name: Ollama
        url: https://ollama.com/
        licence: Ollama software licence (MIT)
        licence_url: https://github.com/ollama/ollama/blob/main/LICENSE
        contribution: >
          Ollama runs supported AI models on your computer. Holder can send requests to those models
          locally, which gives you an option that keeps prompts on your machine.

  - title: Testing and publishing
    projects:
      - name: Catch2
        url: https://github.com/catchorg/Catch2
        licence: Boost Software License 1.0
        licence_url: https://github.com/catchorg/Catch2/blob/devel/LICENSE.txt
        contribution: >
          Catch2 runs C++ tests for Holder's core and daemon. It helps catch regressions in behaviour
          such as card history, search and document extraction before those changes ship.
      - name: Jekyll
        url: https://jekyllrb.com/
        licence: MIT
        licence_url: https://github.com/jekyll/jekyll/blob/master/LICENSE
        contribution: >
          Jekyll builds this website from files in the Holder repository. Contributors can review and
          update the site and release guides through the same workflow as Holder's source code.
---

<section class="page-panel">
  <h1>The open source behind Holder</h1>
  <p class="lead">
    Holder brings together open-source projects that people have used, tested and improved for years.
  </p>
  <p>
    SQLite powers local search, libgit2 gives cards a version history, and Tesseract reads text from scans.
  </p>
  <p>
    Thank you to the people who build, review, test and maintain the projects Holder depends on.
  </p>
</section>

{% for group in page.groups %}
<section class="section">
  <div class="section-head">
    <h2>{{ group.title | escape }}</h2>
  </div>
  <div class="grid two">
    {% for project in group.projects %}
    <article class="card">
      <h3><a href="{{ project.url | escape }}">{{ project.name | escape }}</a></h3>
      <p>{{ project.contribution | escape }}</p>
      <p>
        <a href="{{ project.licence_url | escape }}"
           aria-label="{{ project.licence | escape }} — {{ project.name | escape }}">{{ project.licence | escape }}</a>
      </p>
    </article>
    {% endfor %}
  </div>
</section>
{% endfor %}
