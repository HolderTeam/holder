---
layout: default
title: Built on solid foundations
description: Decades of open-source engineering power Holder's local search, card history and on-device document recognition.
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
          libsodium supplies the authenticated encryption used for private project data. It is a widely
          trusted cryptography library, independently audited by Dr Matthew Green of Cryptography Engineering.
      - name: OpenSSL
        url: https://openssl-library.org/
        licence: Apache 2.0
        licence_url: https://openssl-library.org/source/license/
        contribution: >
          Holder uses OpenSSL for operations including password-based key derivation and signing
          requests to S3-compatible storage. Trail of Bits audited its core cryptography library in 2024.
      - name: Snowball (libstemmer)
        url: https://snowballstem.org/
        licence: BSD 3-Clause
        licence_url: https://snowballstem.org/license.html
        contribution: >
          Snowball reduces related word forms to a shared stem in Holder's text-processing API, using
          algorithms designed by Martin Porter, a pioneer of search. Scripts can group word variants in many languages.
      - name: utf8proc
        url: https://github.com/JuliaStrings/utf8proc
        licence: utf8proc licence and Unicode data terms
        licence_url: https://github.com/JuliaStrings/utf8proc/blob/master/LICENSE.md
        contribution: >
          utf8proc handles Unicode normalisation and case folding in Holder's text processing.
          This lets search treat equivalent text consistently across different ways of entering it.
      - name: HTML Standard character references
        url: https://html.spec.whatwg.org/multipage/named-characters.html
        licence: CC BY 4.0, © WHATWG (Apple, Google, Mozilla, Microsoft)
        licence_url: https://creativecommons.org/licenses/by/4.0/
        contribution: >
          The WHATWG's list of named character references lets Holder read a word written with
          one in Markdown, such as café, as the word it shows when it finds what a card is about.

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
        licence: BSD 2-Clause style
        licence_url: https://github.com/DanBloomberg/leptonica/blob/master/leptonica-license.txt
        contribution: >
          Leptonica decodes PNG and JPEG attachments into images Tesseract can recognise.
          This makes ordinary photos and screenshots available to Holder's text extraction.
      - name: ICU
        url: https://icu.unicode.org/
        licence: Unicode License v3
        licence_url: https://github.com/unicode-org/icu/blob/main/LICENSE
        contribution: >
          ICU finds sentence boundaries when Holder prepares documents for translation.
          It is the Unicode Consortium's own library, also used by Apple, Google and Microsoft.
      - name: CTranslate2
        url: https://opennmt.net/CTranslate2/
        licence: MIT
        licence_url: https://github.com/OpenNMT/CTranslate2/blob/master/LICENSE
        contribution: >
          CTranslate2, from the OpenNMT project started by Harvard NLP and SYSTRAN, runs Holder's
          translation models on the CPU. After installing a language pack, you can translate document text on your own computer.
      - name: SentencePiece
        url: https://github.com/google/sentencepiece
        licence: Apache 2.0
        licence_url: https://github.com/google/sentencepiece/blob/master/LICENSE
        contribution: >
          SentencePiece turns text into the subword tokens many of Holder's translation models expect
          and turns their output back into readable text. It comes from Google.
      - name: libarchive
        url: https://www.libarchive.org/
        licence: BSD 2-Clause (mostly)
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

  - title: Desktop
    projects:
      - name: GTK
        url: https://www.gtk.org/
        licence: LGPL 2.1 or later
        licence_url: https://github.com/GNOME/gtk/blob/main/COPYING
        contribution: >
          GTK provides Holder's desktop windows, controls and input handling. The same toolkit lets
          Holder share its desktop interface across Linux, macOS and Windows.
      - name: Libadwaita
        url: https://gnome.pages.gitlab.gnome.org/libadwaita/
        licence: LGPL 2.1 or later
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

  - title: Android
    projects:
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
          desktop app and API clients. Over 40 Boost libraries have gone on to become part of the C++ standard.
      - name: libcurl
        url: https://curl.se/libcurl/
        licence: curl licence
        licence_url: https://curl.se/docs/copyright.html
        contribution: >
          libcurl handles the daemon's outgoing HTTP requests, including model downloads and cloud
          storage transfers. NASA, carmakers and TV makers rely on the same library.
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
          HTTPX handles requests from Holder's Python API to the daemon, so you can automate Holder
          from Python scripts.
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

  - title: Testing
    projects:
      - name: Catch2
        url: https://github.com/catchorg/Catch2
        licence: Boost Software License 1.0
        licence_url: https://github.com/catchorg/Catch2/blob/devel/LICENSE.txt
        contribution: >
          Catch2 runs C++ tests for Holder's core and daemon. It helps catch regressions in behaviour
          such as card history, search and document extraction before those changes ship.
      - name: Behave
        url: https://behave.readthedocs.io/en/stable/
        licence: BSD 2-Clause
        licence_url: https://github.com/behave/behave/blob/main/LICENSE
        contribution: >
          Behave runs Holder's desktop integration tests from scenarios written in plain language.
          It helps catch regressions in everyday workflows, such as editing a card and finding it again through search.

  - title: Publishing
    projects:
      - name: Jekyll
        url: https://jekyllrb.com/
        licence: MIT
        licence_url: https://github.com/jekyll/jekyll/blob/master/LICENSE
        contribution: >
          Jekyll builds this website from files in the Holder repository. Contributors can review and
          update the site and release guides through the same workflow as Holder's source code.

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
        licence: MIT
        licence_url: https://github.com/ollama/ollama/blob/main/LICENSE
        contribution: >
          Ollama runs supported AI models on your computer. Holder can send requests to those models
          locally, which gives you an option that keeps prompts on your machine.
      - name: Python
        url: https://www.python.org/
        licence: Python Software Foundation License
        licence_url: https://docs.python.org/3/license.html
        contribution: >
          Install Python and the holder-python package to search your projects, create cards and
          analyse your knowledge from a script or notebook. You can automate repetitive work and
          explore your projects with the wider Python ecosystem.
---

<section class="page-panel foundations-hero">
  <h1>Built on solid foundations</h1>
  <p class="lead">The same engines the biggest technology companies rely on.</p>
  <p>
    Decades of the finest open-source engineering power the way Holder searches, protects and preserves your knowledge.
  </p>
  <p>
    Holder is independent, but it does not stand alone. Inside it is the database in billions of
    devices, the version control created for the Linux kernel, and text recognition developed at
    HP Labs and Google.
  </p>
</section>

<section class="section foundations-showcase" aria-label="The technology inside Holder">
  <article class="card foundations-feature foundations-spotlight">
    <div>
      <h2>SQLite</h2>
      <h3>A world-class database on your computer</h3>
      <p>
        SQLite ships in every Android device and iPhone and in Firefox, Chrome and Safari. Holder uses
        the same database engine and its FTS5 full-text index so you can search cards and documents
        directly on your computer.
      </p>
      <p><a href="https://www.sqlite.org/mostdeployed.html">Where SQLite is deployed</a></p>
    </div>
    <div class="foundations-proof">
      <p><strong>100%</strong> branch test coverage</p>
      <p>
        In the SQLite core’s default configuration. SQLite also tests for power loss, crashes and disk
        errors.
      </p>
      <p><a href="https://www.sqlite.org/testing.html#test_coverage">SQLite’s testing programme</a></p>
    </div>
  </article>

  <div class="grid two">
    <article class="card foundations-feature">
      <h2>Git</h2>
      <h3>Your knowledge, with a history</h3>
      <p>
        Linus Torvalds created Git in 2005 to manage development of the Linux kernel. Holder brings that
        same version control to your knowledge through libgit2. You can inspect and restore earlier
        versions of a card and sync projects between computers through Git.
      </p>
      <p><a href="https://git-scm.com/book/en/v2/Getting-Started-A-Short-History-of-Git">The history of Git</a></p>
    </article>

    <article class="card foundations-feature">
      <h2>Tesseract</h2>
      <h3>Decades of research behind every scan</h3>
      <p>
        Tesseract began as Ray Smith’s PhD research at Hewlett-Packard Labs in Bristol in the mid-1980s.
        HP built on his research and released Tesseract as open source in 2005. Dr Smith continued developing
        it at Google, where he led the project until 2017. Holder runs Tesseract on your computer so you
        can search the text in scanned PDFs, photos and screenshots.
      </p>
      <p>
        <a href="https://tesseract-ocr.github.io/docs/tesseracticdar2007.pdf">Ray Smith’s research paper</a> ·
        <a href="https://github.com/tesseract-ocr/tesseract#brief-history">The history of Tesseract</a>
      </p>
    </article>
  </div>

  <div class="grid three">
    <article class="card foundations-feature">
      <h2>libsodium and OpenSSL</h2>
      <h3>Encryption you don’t have to take on trust</h3>
      <p>
        Cryptography is not something to reinvent. Holder encrypts private project data with libsodium
        and derives keys from passwords with OpenSSL. Both have been independently audited: libsodium
        by Dr Matthew Green of Cryptography Engineering, and OpenSSL by Trail of Bits.
      </p>
      <p>
        <a href="https://www.privateinternetaccess.com/blog/libsodium-audit-results/">libsodium audit</a> ·
        <a href="https://openssl-library.org/post/2024-05-02-ostif/">OpenSSL audit</a>
      </p>
    </article>

    <article class="card foundations-feature">
      <h2>GTK</h2>
      <h3>A native desktop application (not a website pretending to be one)</h3>
      <p>
        Holder is built using GTK, the toolkit behind the GNOME desktop environment and decades of native
        desktop application development.
      </p>
      <p>
        Unlike some other applications that embed an entire web browser to display their interface,
        Holder’s interface is real desktop code, not a web page, so it starts quickly and stays light on Linux, macOS
        and Windows, with no hidden web browser.
      </p>
      <p><a href="https://developer.gnome.org/documentation/introduction/overview/libraries.html">The GNOME platform</a></p>
    </article>

    <article class="card foundations-feature">
      <h2>pandas and NetworkX</h2>
      <h3>Research tools for your own knowledge</h3>
      <p>
        With Holder’s Python API, you can turn your project into pandas tables to analyse it in a notebook
        or use NetworkX to explore a graph of your cards and their links.
      </p>
      <p>
        Scientists, researchers, engineers and academics around the world use these tools. Holder
        hands them your knowledge already shaped as tables and graphs.
      </p>
      <p>
        <a href="https://pandas.pydata.org/docs/getting_started/overview.html">pandas</a> ·
        <a href="https://networkx.org/documentation/stable/">NetworkX</a>
      </p>
    </article>
  </div>

  <div class="grid three">
    <article class="card foundations-feature">
      <h2>curl</h2>
      <h3>Trusted to move data</h3>
      <p>
        Holder downloads language packs and syncs with cloud storage through libcurl, the same transfer
        library that NASA, carmakers and TV makers rely on.
      </p>
      <p><a href="https://curl.se/docs/companies.html">Who uses curl</a></p>
    </article>

    <article class="card foundations-feature">
      <h2>ICU</h2>
      <h3>Every language, handled properly</h3>
      <p>
        ICU is the Unicode Consortium’s own library for text in the world’s languages. Apple, Google and
        Microsoft use it in their operating systems. Holder uses it to find sentence boundaries in your documents.
      </p>
      <p><a href="https://icu.unicode.org/home#h.f9qwubthqabj">Who uses ICU</a></p>
    </article>

    <article class="card foundations-feature">
      <h2>CTranslate2 and SentencePiece</h2>
      <h3>Translation on your own computer</h3>
      <p>
        Holder translates documents with CTranslate2, from the OpenNMT project started by Harvard NLP
        and SYSTRAN, and SentencePiece from Google. Once a language pack is installed, your text stays
        on your computer.
      </p>
      <p><a href="https://opennmt.net/">The OpenNMT project</a></p>
    </article>
  </div>
</section>

<section class="page-panel foundations-ownership">
  <div class="section-head">
    <h2>Built to last</h2>
    <p>
      Your choice of knowledge software should serve you for decades. Holder keeps your knowledge in plain
      Markdown files in a Git repository, tests every change automatically, and publishes its source code
      under the GPL, so your ability to read and work with your knowledge can outlast any one company,
      including ours.
    </p>
  </div>
  <div class="button-row">
    <a class="button primary" href="{{ '/#download' | relative_url }}">Download Holder</a>
    <a href="https://github.com/HolderTeam/holder">Read the source code</a>
  </div>
</section>

<section class="section foundations-credits" aria-labelledby="project-credits">
  <div class="section-head">
    <h2 id="project-credits">Project credits</h2>
    <p>Thank you to the people who build, review, test and maintain the projects Holder depends on.</p>
  </div>

  {% for group in page.groups %}
  <details open>
    <summary>{{ group.title | escape }}</summary>
    <dl class="foundations-credit-list">
      {% for project in group.projects %}
      <div>
        <dt><a href="{{ project.url | escape }}">{{ project.name | escape }}</a></dt>
        <dd>
          <p>{{ project.contribution | escape }}</p>
          <p>
            <a href="{{ project.licence_url | escape }}"
               aria-label="{{ project.licence | escape }} — {{ project.name | escape }}">{{ project.licence | escape }}</a>
          </p>
        </dd>
      </div>
      {% endfor %}
    </dl>
  </details>
  {% endfor %}
</section>
