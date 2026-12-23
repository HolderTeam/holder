package team.holder.android

import android.util.Log
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.UUID
import kotlin.random.Random
import org.junit.After
import org.junit.Assume.assumeTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.KeyphraseRequest
import team.holder.android.contract.KeyphraseRequestFormat
import team.holder.android.contract.Search
import team.holder.android.contract.TermStatisticsRequest
import team.holder.android.contract.Text
import team.holder.android.contract.TokenizeRequest
import team.holder.android.contract.TokenizeRequestScheme

/**
 * Times term statistics and keyphrases on a device, for slow phones such as the moto g6. Skipped
 * unless run with `-Pandroid.testInstrumentationRunnerArguments.benchmark=true`; results go to
 * logcat under "HolderBenchmark".
 */
@RunWith(AndroidJUnit4::class)
class TextBenchmarkTest {
    private lateinit var dataDir: File

    @Before
    fun setUp() {
        assumeTrue(InstrumentationRegistry.getArguments().getString("benchmark") == "true")
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = context.cacheDir.resolve("holder-benchmark-${UUID.randomUUID()}")
        check(dataDir.mkdirs())
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(context, dataDir, context.assets.open("schema.sql").bufferedReader().use { it.readText() })
    }

    @After
    fun tearDown() {
        if (!::dataDir.isInitialized) return
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    @Test
    fun termStatisticsAndKeyphrases() {
        val random = Random(843)
        val project = HolderNative.createProject("Benchmark")
        val cards = (0 until CARDS).map { HolderNative.createCard(project.projectId, title(random), body(random, 1_500)) }
        report("device", "${android.os.Build.MODEL}, Android ${android.os.Build.VERSION.RELEASE}")

        // Cold: every card counted, in 50 ms reads, while saves arrive.
        val waits = mutableListOf<Long>()
        val searches = mutableListOf<Long>()
        val counting = Thread {
            val started = System.nanoTime()
            var stats = HolderNative.termStatistics(project.projectId, "en", listOf("garden"), patienceMs = 600_000)
            report("cold count", "${ms(started)} ms for ${stats.countedCards} cards, complete ${stats.complete}")
            stats = timed("warm count") { HolderNative.termStatistics(project.projectId, "en", listOf("garden")) }
            check(stats.complete)
        }
        counting.start()
        while (counting.isAlive) {
            val started = System.nanoTime()
            val card = cards[random.nextInt(cards.size)]
            HolderNative.updateCard(project.projectId, card.cardId, card.title, body(random, 1_500))
            waits += ms(started)
            val searched = System.nanoTime()
            HolderNative.searchCards(project.projectId, WORDS[random.nextInt(WORDS.size)])
            searches += ms(searched)
            Thread.sleep(200)
        }
        counting.join()
        report("save while counting", spread(waits, "saves"))
        report("search while counting", spread(searches, "searches"))
        val quiet = (0 until 20).map {
            val started = System.nanoTime()
            HolderNative.updateCard(project.projectId, cards[it].cardId, cards[it].title, body(random, 1_500))
            ms(started)
        }.sorted()
        report("save alone", "median ${quiet[quiet.size / 2]} ms, max ${quiet.last()} ms")

        // Quiet: a second language is a set of its own, counted with no saves waiting.
        var reads = 0
        val coldStarted = System.nanoTime()
        while (!HolderNative.termStatistics(project.projectId, "de", listOf("garden"), patienceMs = 0).complete) reads++
        report("cold count, quiet", "${ms(coldStarted)} ms in ${reads + 1} reads of 50 ms")
        timed("one read, 2 s budget, 1 card pending") {
            HolderNative.updateCard(project.projectId, cards[0].cardId, cards[0].title, body(random, 1_500))
            HolderNative.onContract {
                Search.getTermStatistics(it, TermStatisticsRequest(project.projectId, "de", listOf("garden")))
            }
        }
        timed("warm count x10, nothing pending") { repeat(10) { HolderNative.termStatistics(project.projectId, "de", listOf("garden")) } }
        timed("card keyphrases x10, nothing pending") {
            repeat(10) { HolderNative.cardKeyphrases(project.projectId, cards[it].cardId, "de") }
        }

        val card = body(random, 1_500)
        val long = body(random, 100_000)
        repeat(3) { Text.extractKeyphrases(KeyphraseRequest(card, "en", format = KeyphraseRequestFormat.MARKDOWN)) }
        timed("tokenize 1.5 KB") { repeat(10) { Text.tokenize(TokenizeRequest(card, "en", TokenizeRequestScheme.STEMS)) } }
        timed("keyphrases 1.5 KB x10") { repeat(10) { Text.extractKeyphrases(KeyphraseRequest(card, "en", format = KeyphraseRequestFormat.MARKDOWN)) } }
        timed("keyphrases 100 KB") { Text.extractKeyphrases(KeyphraseRequest(long, "en", format = KeyphraseRequestFormat.MARKDOWN)) }
        timed("card keyphrases x10 (warm counts)") {
            repeat(10) { HolderNative.cardKeyphrases(project.projectId, cards[it].cardId, "en") }
        }
        // Suggestions, as opening the tag chooser asks for them: titles are three common words,
        // so most cards mention several; tags are the words themselves.
        HolderNative.createCard(project.projectId, "Tags", WORDS.joinToString(" ") { "#$it" })
        timed("card connections, cold counts (fr)") { HolderNative.cardConnections(project.projectId, cards[0].cardId, "fr") }
        timed("card connections x10, warm counts") {
            repeat(10) { HolderNative.cardConnections(project.projectId, cards[it].cardId, "en") }
        }
        val suggested = HolderNative.cardConnections(project.projectId, cards[0].cardId, "en")
        report("card connections found", "${suggested.tags.size} tags, ${suggested.links.size} links, complete ${suggested.complete}")

        // A large card, ranked on the derived lane.
        val large = HolderNative.createCard(project.projectId, "Large", body(random, 138_000))
        HolderNative.termStatistics(project.projectId, "en", emptyList())
        HolderNative.cardKeyphrases(project.projectId, large.cardId, "en")
        val times = (0 until 5).map {
            val started = System.nanoTime()
            HolderNative.cardKeyphrases(project.projectId, large.cardId, "en")
            ms(started)
        }.sorted()
        report("card keyphrases 138 KB (warm counts)", "median ${times[2]} ms, max ${times.last()} ms")
        HolderNative.cardConnections(project.projectId, large.cardId, "en")
        val connectionTimes = (0 until 5).map {
            val started = System.nanoTime()
            HolderNative.cardConnections(project.projectId, large.cardId, "en")
            ms(started)
        }.sorted()
        report("card connections 138 KB (warm counts)", "median ${connectionTimes[2]} ms, max ${connectionTimes.last()} ms")

        // Saves and reads while it ranks: neither waits behind ranking on the derived lane.
        val ranking = Thread { repeat(3) { HolderNative.cardKeyphrases(project.projectId, large.cardId, "en") } }
        val saveWaits = mutableListOf<Long>()
        val readWaits = mutableListOf<Long>()
        ranking.start()
        while (ranking.isAlive) {
            var started = System.nanoTime()
            HolderNative.getCardContent(project.projectId, cards[random.nextInt(cards.size)].cardId)
            readWaits += ms(started)
            started = System.nanoTime()
            val saved = cards[random.nextInt(cards.size)]
            HolderNative.updateCard(project.projectId, saved.cardId, saved.title, body(random, 1_500))
            saveWaits += ms(started)
            Thread.sleep(50)
        }
        ranking.join()
        report("read while ranking 138 KB", spread(readWaits, "reads"))
        report("save while ranking 138 KB", spread(saveWaits, "saves"))
    }

    /** Suggestions in a large project: matching tokenises every title each call, so its cost
     * grows with the project. Run alone with -e class ...TextBenchmarkTest#largeProjectConnections. */
    @Test
    fun largeProjectConnections() {
        val random = Random(851)
        val project = HolderNative.createProject("Large")
        HolderNative.createCard(project.projectId, "Tags", WORDS.take(200).joinToString(" ") { "#$it" })
        val started = System.nanoTime()
        val cards = (0 until LARGE_CARDS).map {
            HolderNative.createCard(project.projectId, title(random), body(random, 300))
        }
        report("large: created $LARGE_CARDS cards", "${ms(started)} ms")
        // Counted in full first, however long that takes, so what follows times matching alone.
        val counting = System.nanoTime()
        var rounds = 0
        while (!HolderNative.termStatistics(project.projectId, "en", listOf("garden")).complete) rounds++
        report("large: cold counts", "${ms(counting)} ms in ${rounds + 1} calls")
        val note = HolderNative.createCard(project.projectId, title(random), body(random, 1_500))
        HolderNative.termStatistics(project.projectId, "en", listOf("garden"))
        // With no patience, each call is one match: the counts are complete, so nothing waits.
        val times = (0 until 10).map {
            val at = System.nanoTime()
            val found = HolderNative.cardConnections(
                project.projectId, if (it == 0) note.cardId else cards[it].cardId, "en", patienceMs = 0)
            check(found.complete) { "counts or matching incomplete" }
            ms(at)
        }.sorted()
        report("large: card connections x10, matching only", spread(times, "calls"))
        val found = HolderNative.cardConnections(project.projectId, note.cardId, "en", patienceMs = 0)
        report("large: found", "${found.tags.size} tags, ${found.links.size} links, complete ${found.complete}")
    }

    private fun <T> timed(name: String, block: () -> T): T {
        val started = System.nanoTime()
        return block().also { report(name, "${ms(started)} ms") }
    }

    private fun report(name: String, value: String) = Log.i("HolderBenchmark", "$name: $value")

    private fun spread(times: List<Long>, what: String): String {
        val sorted = times.sorted()
        return "${sorted.size} $what: median ${sorted[sorted.size / 2]} ms, " +
            "95th ${sorted[(sorted.size * 95 / 100).coerceAtMost(sorted.size - 1)]} ms, max ${sorted.last()} ms"
    }

    private fun ms(started: Long) = (System.nanoTime() - started) / 1_000_000

    private fun title(random: Random) = (1..3).joinToString(" ") { WORDS[random.nextInt(WORDS.size)] }
        .replaceFirstChar { it.uppercase() }

    /** About [bytes] of Markdown prose: paragraphs, a heading and some emphasis. */
    private fun body(random: Random, bytes: Int): String = buildString {
        append("## ").append(title(random)).append("\n\n")
        while (length < bytes) {
            repeat(4 + random.nextInt(4)) {
                val words = (1..(6 + random.nextInt(12))).map { WORDS[random.nextInt(WORDS.size)] }
                append(words.joinToString(" ").replaceFirstChar { it.uppercase() })
                append(if (random.nextInt(8) == 0) " **${WORDS[random.nextInt(WORDS.size)]}**. " else ". ")
            }
            append("\n\n")
        }
    }

    private companion object {
        const val CARDS = 500
        const val LARGE_CARDS = 10_000

        /** A vocabulary with common words and rarer ones, so terms repeat as in real notes. */
        val WORDS = (
            "the a of and to in is it that for on with as was at by this be from or have an they which " +
                "you one had not but what all were when we there can said each she do how their if will " +
                "garden tomato water sun soil seed plant harvest compost shed fence path rose apple pear " +
                "library book novel chapter author reading shelf loan index search card note project " +
                "meeting budget plan travel train station ticket holiday island quokka zebra museum " +
                "recipe flour butter oven bread cake soup pepper onion garlic lemon market cheese"
            ).split(" ")
    }
}
