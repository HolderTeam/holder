package team.holder.android

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.time.LocalDate
import java.time.OffsetDateTime
import java.time.ZoneOffset
import java.util.UUID
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import org.json.JSONArray
import org.json.JSONObject
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Before
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.launch
import kotlinx.coroutines.Dispatchers
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.editor.HolderCardWriter
import team.holder.android.contract.Cards
import team.holder.android.contract.ConflictException
import team.holder.android.contract.ClaimReference
import team.holder.android.contract.ClaimReferenceObjectType
import team.holder.android.contract.ClaimText
import team.holder.android.contract.ClaimTextKind
import team.holder.android.contract.GitAuthorConfirmation
import team.holder.android.contract.HistoryAttributionState
import team.holder.android.contract.Identities
import team.holder.android.contract.MyCommitAuthorChoice
import team.holder.android.contract.MyCommitAuthorChoiceMode
import team.holder.android.contract.NewClaim
import team.holder.android.contract.PreferredName
import team.holder.android.contract.NewCard
import team.holder.android.contract.Milestones
import team.holder.android.contract.MilestoneDate
import team.holder.android.contract.NewMilestone
import team.holder.android.contract.NewProject
import team.holder.android.contract.NewProjectPrivacyMode
import team.holder.android.contract.RegisterStorageProviderKind
import team.holder.android.contract.HostServices
import team.holder.android.contract.StorageErrorCode
import team.holder.android.contract.StorageFailure
import team.holder.android.contract.StorageHosts
import team.holder.android.contract.StorageProvider
import team.holder.android.contract.TimeZoneProvider
import team.holder.android.time.AndroidTimeZones
import team.holder.android.ui.screens.loadStartScreenData

/**
 * Representative Kotlin -> JNI -> C API -> libholder tests.
 *
 * These deliberately cover a small number of end-to-end round trips rather than duplicating the
 * exhaustive holder-core C API suite. Every test uses a unique cache directory and closes the
 * process-wide HolderNative context after each case.
 */
@RunWith(AndroidJUnit4::class)
class HolderNativeIntegrationTest {
    private lateinit var context: android.content.Context
    private lateinit var dataDir: File
    private lateinit var schemaSql: String

    @Before
    fun setUp() {
        context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = context.cacheDir.resolve("holder-jni-test-${UUID.randomUUID()}")
        check(dataDir.mkdirs()) { "Could not create test data directory: $dataDir" }
        schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() }
        pinTestStore(dataDir)
        HolderNative.close()
    }

    @After
    fun tearDown() {
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    @Test
    fun termStatisticsAndCardKeyphrases_countOnTheDerivedLaneAndGiveWayToSaves() {
        initialize()
        val project = HolderNative.createProject("Terms")
        repeat(30) { HolderNative.createCard(project.projectId, "Note $it", "Holder keeps notes. Note $it.") }
        val quokka = HolderNative.createCard(project.projectId, "Zebra", "Holder quokka.")
        // A bad request fails at once, before the cold project is counted.
        val refusedAt = System.nanoTime()
        assertThrows(team.holder.android.contract.NotFoundException::class.java) {
            HolderNative.cardKeyphrases(project.projectId, "missing", "en")
        }
        assertThrows(team.holder.android.contract.InvalidArgumentException::class.java) {
            HolderNative.cardKeyphrases(project.projectId, quokka.cardId, "en", limit = 0)
        }
        assertTrue((System.nanoTime() - refusedAt) / 1_000_000 < 2_000)
        // A save while counting goes between its reads, and is counted by the next.
        val counting = Thread { HolderNative.termStatistics(project.projectId, "en", listOf("holder")) }
        counting.start()
        val saved = HolderNative.createCard(project.projectId, "Late", "Holder quokka again.")
        counting.join()
        val stats = HolderNative.termStatistics(project.projectId, "en-GB", listOf("holder", "quokka", "absent"))
        assertTrue(stats.complete)
        assertEquals(32L, stats.liveCards)
        assertEquals(32L, stats.countedCards)
        assertEquals(listOf(32L, 2L, 0L), stats.terms.map { it.cards })
        val keys = HolderNative.cardKeyphrases(project.projectId, quokka.cardId, "en").keyphrases.map { it.key }
        assertTrue(keys.toString(), keys.indexOf("quokka") in 0 until keys.indexOf("holder"))
        assertThrows(team.holder.android.contract.NotFoundException::class.java) {
            HolderNative.cardKeyphrases(project.projectId, "missing", "en")
        }
        assertNotNull(saved.cardId)
        // While people's work waits, each read counts one card and stops, keeping what it counted.
        try {
            team.holder.android.contract.UserWorkHosts.registerUserWork(object : team.holder.android.contract.UserWork {
                override fun waiting() = true
            })
            val waiting = HolderNative.termStatistics(project.projectId, "de", listOf("holder"), patienceMs = 0)
            assertFalse(waiting.complete)
            assertEquals(1L, waiting.countedCards)
        } finally {
            HolderNative.registerUserWork()
        }
        assertTrue(HolderNative.termStatistics(project.projectId, "de", listOf("holder")).complete)
    }

    @Test
    fun cardConnections_suggestTagsAndLinksOnTheDerivedLane() {
        initialize()
        val project = HolderNative.createProject("Connections")
        HolderNative.createCard(project.projectId, "Tagged", "#machine-learning #compost")
        val quartz = HolderNative.createCard(project.projectId, "Quartz Garden", "A place.")
        val card = HolderNative.createCard(project.projectId, "Walking", "The quartz garden taught me machine learning.")
        // Without patience, the first answer stands: matched, but the counts not caught up.
        val hurried = HolderNative.cardConnections(project.projectId, card.cardId, "en", patienceMs = 0)
        assertFalse(hurried.complete)
        assertEquals(0L, hurried.countedCards)
        assertEquals(listOf(quartz.cardId), hurried.links.map { it.card.cardId })
        val found = HolderNative.cardConnections(project.projectId, card.cardId, "en")
        assertTrue(found.complete)
        assertEquals(listOf("machine-learning"), found.tags.map { it.tag })
        assertEquals(listOf(quartz.cardId), found.links.map { it.card.cardId })
        assertTrue(found.links[0].exact)
        // Accepted: a link that sync made meanwhile, with a label, is kept as it is.
        HolderNative.addCardLink(project.projectId, card.cardId, quartz.cardId, "ref", label = "made elsewhere")
        HolderNative.addCardLink(project.projectId, card.cardId, quartz.cardId, "ref", ifAbsent = true)
        val links = HolderNative.listCardLinks(project.projectId, card.cardId).outgoing
        assertEquals(listOf("made elsewhere"), links.filter { it.toCardId == quartz.cardId }.map { it.label })
        assertTrue(HolderNative.cardConnections(project.projectId, card.cardId, "en").links.isEmpty())
    }

    @Test
    fun cardNeighbours_comeFromCoreThroughJni() {
        initialize()
        val project = HolderNative.createProject("Neighbours")
        val a = HolderNative.createCard(project.projectId, "A", "# A")
        val b = HolderNative.createCard(project.projectId, "B", "# B")
        val c = HolderNative.createCard(project.projectId, "C", "# C")
        val around = HolderNative.cardNeighbours(project.projectId, b.cardId)
        assertEquals(HolderCardRef(a.cardId, "A"), around.previousSibling)
        assertEquals(HolderCardRef(c.cardId, "C"), around.nextSibling)
        HolderNative.deleteCard(project.projectId, c.cardId)
        assertNull(HolderNative.cardNeighbours(project.projectId, b.cardId).nextSibling)
        assertThrows(team.holder.android.contract.NotFoundException::class.java) {
            HolderNative.cardNeighbours(project.projectId, c.cardId)
        }
    }

    @Test
    fun resolveCardReference_findsATitleIgnoringCase() {
        initialize()
        val project = HolderNative.createProject("References")
        val card = HolderNative.createCard(project.projectId, "Straße Notes", "# Straße Notes")
        val resolution = HolderNative.resolveCardReference(project.projectId, "STRASSE NOTES")
        assertTrue(resolution is CardReferenceResolution.Resolved)
        assertEquals(card.cardId, (resolution as CardReferenceResolution.Resolved).card.cardId)
        assertEquals(CardReferenceResolution.NotFound, HolderNative.resolveCardReference(project.projectId, "Strasse"))
    }

    @Test
    fun initialize_refusesAnotherStoreWhileOneIsOpen() {
        // Opened while pinned, so no worker can open the app's store first; unpinned only once
        // open, so it's the open-store check that refuses.
        HolderNative.initialize(context, dataDir, schemaSql)
        unpinTestStore()
        val other = context.cacheDir.resolve("holder-jni-other-${UUID.randomUUID()}")
        try {
            val refused = assertThrows(IllegalStateException::class.java) { HolderNative.initialize(context, other, schemaSql) }
            assertTrue(refused.message, refused.message!!.startsWith("Holder is already open on"))
            assertFalse(other.exists())
            // The same store again is fine.
            HolderNative.initialize(context, dataDir, schemaSql)
            assertTrue(HolderNative.isInitialized)
        } finally {
            other.deleteRecursively()
        }
    }

    @Test
    fun pinTestStore_waitsForARunningWorkerToExit() {
        val seconds = java.util.concurrent.TimeUnit.SECONDS
        val release = java.util.concurrent.CountDownLatch(1)
        val started = java.util.concurrent.CountDownLatch(1)
        // A stand-in worker, bounded so a failure here can't leave it counted for later tests.
        val worker = Thread { HolderNative.asWorker { started.countDown(); release.await(30, seconds) } }.apply { start() }
        try {
            assertTrue("the worker started", started.await(5, seconds))
            val pinned = java.util.concurrent.CountDownLatch(1)
            Thread { pinTestStore(dataDir, timeoutMs = 10_000); pinned.countDown() }.start()
            assertFalse("pinned while the worker ran", pinned.await(500, java.util.concurrent.TimeUnit.MILLISECONDS))
            release.countDown()
            assertTrue("pinned once it exited", pinned.await(5, seconds))
        } finally {
            release.countDown()
            worker.join(5_000)
        }
    }

    @Test
    fun initialize_refusesAnotherStoreWhilePinned_evenWhenClosed() {
        HolderNative.pinnedDataDir = dataDir
        val other = context.cacheDir.resolve("holder-jni-other-${UUID.randomUUID()}")
        try {
            assertFalse(HolderNative.isInitialized)
            val refused = assertThrows(IllegalStateException::class.java) { HolderNative.initialize(context, other, schemaSql) }
            assertTrue(refused.message, refused.message!!.startsWith("Holder is pinned to"))
            assertFalse(other.exists())
            HolderNative.initialize(context, dataDir, schemaSql)
            assertTrue(HolderNative.isInitialized)
        } finally {
            other.deleteRecursively()
        }
    }

    @Test
    fun version_isAvailableThroughTheGeneratedClient() {
        val version = HolderNative.version()

        assertFalse(version.startsWith("native load failed:"))
        assertFalse(version.startsWith("native call failed:"))
        assertTrue(version.isNotBlank())
    }

    @Test
    fun generatedStorageHost_roundTripsAndReportsTypedFailureFromWorkerThread() {
        initialize()
        val project = HolderNative.createProject("Storage host", "plain")
        val card = HolderNative.createCard(project.projectId, "Attachment", "Body")
        val locationId = UUID.randomUUID().toString()
        HolderNative.createLocation(locationId, project.projectId, "Drive", "google-drive",
                                    emptyMap(), System.currentTimeMillis() / 1000)

        val objects = mutableMapOf<String, ByteArray>()
        var callbackThread: Thread? = null
        var reentryRejected = false
        var failNextPut = true
        val source = File(dataDir, "storage-host.txt").apply { writeText("storage host bytes") }
        StorageHosts.registerStorageProvider(RegisterStorageProviderKind.GOOGLE_DRIVE, object : StorageProvider {
            override fun put(objectKey: String, stagedFilePath: String, storedSize: Long, storedSha256: String) {
                callbackThread = Thread.currentThread()
                if (failNextPut) {
                    failNextPut = false
                    throw StorageFailure(StorageErrorCode.CAPACITY.ordinal, "test quota exceeded")
                }
                val reentry = assertThrows(IllegalStateException::class.java) {
                    HolderNative.importAsset(project.projectId, card.cardId, locationId, source.absolutePath)
                }
                reentryRejected = reentry.message.orEmpty().contains("already executing a native call")
                val bytes = File(stagedFilePath).readBytes()
                assertEquals(storedSize, bytes.size.toLong())
                objects[objectKey] = bytes
            }
            override fun get(objectKey: String, destinationFilePath: String) {
                File(destinationFilePath).writeBytes(objects.getValue(objectKey))
            }
            override fun exists(objectKey: String): Boolean = objects.containsKey(objectKey)
            override fun remove(objectKey: String) { objects.remove(objectKey) }
        })

        val failure = assertThrows(RuntimeException::class.java) {
            HolderNative.importAsset(project.projectId, card.cardId, locationId, source.absolutePath)
        }
        assertTrue(failure.message.orEmpty().contains("test quota exceeded"))
        assertTrue(source.isFile)

        val imported = HolderNative.importAsset(project.projectId, card.cardId, locationId, source.absolutePath)
        assertNotEquals(Thread.currentThread(), callbackThread)
        assertTrue(reentryRejected)
        val placement = HolderNative.getResource(project.projectId, imported.resourceId)
            .assets.single().placements.single()
        val destination = File(dataDir, "retrieved.txt")
        HolderNative.retrieveAsset(imported.resourceId, imported.assetId, placement.placementId,
                                   destination.absolutePath)
        assertEquals(source.readText(), destination.readText())
    }

    @Test
    fun aCardMovesToAnotherProjectWithItsFileFromTheCloud() {
        initialize()
        val now = System.currentTimeMillis() / 1000
        val from = HolderNative.createProject("Garden")
        val to = HolderNative.createProject("Shopping")
        val card = HolderNative.createCard(from.projectId, "Tomatoes", "Body")
        val locationId = UUID.randomUUID().toString()
        HolderNative.createLocation(locationId, from.projectId, "Drive", "google-drive", emptyMap(), now)
        val objects = mutableMapOf<String, ByteArray>()
        StorageHosts.registerStorageProvider(RegisterStorageProviderKind.GOOGLE_DRIVE, object : StorageProvider {
            override fun put(objectKey: String, stagedFilePath: String, storedSize: Long, storedSha256: String) {
                objects[objectKey] = File(stagedFilePath).readBytes()
            }
            override fun get(objectKey: String, destinationFilePath: String) {
                File(destinationFilePath).writeBytes(objects.getValue(objectKey))
            }
            override fun exists(objectKey: String): Boolean = objects.containsKey(objectKey)
            override fun remove(objectKey: String) { objects.remove(objectKey) }
        })
        val source = File(dataDir, "photo.txt").apply { writeText("a photo") }
        HolderNative.importAsset(from.projectId, card.cardId, locationId, source.absolutePath)

        // Nowhere to keep it there yet, so nothing moves.
        assertThrows(ConflictException::class.java) {
            HolderNative.moveCardToProject(from.projectId, card.cardId, to.projectId)
        }
        assertEquals(emptyList<HolderCard>(), HolderNative.listCards(to.projectId))

        HolderNative.createLocation(UUID.randomUUID().toString(), to.projectId, "Drive", "google-drive", emptyMap(), now)
        val moved = HolderNative.moveCardToProject(from.projectId, card.cardId, to.projectId)
        assertEquals(moved.card.cardId, HolderNative.listCards(to.projectId).single().cardId)
        val resource = HolderNative.listResources(to.projectId).single()
        val asset = HolderNative.getResource(to.projectId, resource.resourceId).assets.single()
        val back = File(dataDir, "back.txt")
        HolderNative.retrieveAsset(resource.resourceId, asset.assetId, asset.placements.single().placementId,
                                   back.absolutePath)
        assertEquals("a photo", back.readText())
    }

    @Test
    fun anUploadInProgressHoldsUpNothingElse() {
        initialize()
        val project = HolderNative.createProject("Slow upload", "plain")
        val card = HolderNative.createCard(project.projectId, "Attachment", "Body")
        val locationId = UUID.randomUUID().toString()
        HolderNative.createLocation(locationId, project.projectId, "Drive", "google-drive",
                                    emptyMap(), System.currentTimeMillis() / 1000)
        val source = File(dataDir, "slow.txt").apply { writeText("slow bytes") }
        val uploading = CountDownLatch(1)
        val finish = CountDownLatch(1)
        val stored = mutableSetOf<String>()
        StorageHosts.registerStorageProvider(RegisterStorageProviderKind.GOOGLE_DRIVE, object : StorageProvider {
            override fun put(objectKey: String, stagedFilePath: String, storedSize: Long, storedSha256: String) {
                uploading.countDown()
                finish.await(60, TimeUnit.SECONDS)
                stored += objectKey
            }
            override fun get(objectKey: String, destinationFilePath: String) = error("not downloaded here")
            override fun exists(objectKey: String): Boolean = objectKey in stored
            override fun remove(objectKey: String) { stored -= objectKey }
        })

        val threads = Executors.newFixedThreadPool(2)
        val before = HolderNative.onLocalChange
        val changes = AtomicInteger()
        try {
            val upload = threads.submit<HolderAssetImportResult> {
                HolderNative.importAsset(project.projectId, card.cardId, locationId, source.absolutePath)
            }
            assertTrue(uploading.await(20, TimeUnit.SECONDS))
            // Sync and history share a lane; saving has its own, but writes to the same project.
            val meanwhile = threads.submit {
                HolderNative.listCardHistory(project.projectId, card.cardId)
                HolderNative.gitSyncNow(project.projectId)
                HolderNative.createCard(project.projectId, "Saved meanwhile", "Body")
            }
            meanwhile.get(20, TimeUnit.SECONDS)
            assertFalse(upload.isDone)
            HolderNative.onLocalChange = { changes.incrementAndGet() }
            finish.countDown()
            val resourceId = upload.get(20, TimeUnit.SECONDS).resourceId
            // That sync missed the attachment, so it asks for another.
            assertEquals(1, changes.get())
            assertEquals(1, HolderNative.getResource(project.projectId, resourceId).assets.size)
        } finally {
            HolderNative.onLocalChange = before
            finish.countDown()
            threads.shutdownNow()
        }
    }

    @Test
    fun generatedTimeZoneHost_attachesNativeThreadAndReplacesFailedCallback() {
        initialize()
        val project = HolderNative.createProject("Native thread callbacks", "plain")
        var failedCalls = 0
        var successfulCalls = 0
        var callbackThread: Thread? = null
        try {
            HostServices.registerTimeZoneProvider(object : TimeZoneProvider {
                override fun currentZone(): String {
                    failedCalls++
                    throw IllegalStateException("test time-zone callback failure")
                }
                override fun utcOffset(zone: String, utcSeconds: Long): Long? = 0
            })
            val failureStatus = HolderNative.onContract { handle ->
                HostAdapterNativeProbe.calendarFromNativeThread(handle, project.projectId)
            }
            assertNotEquals(0, failureStatus)
            assertTrue(failedCalls > 0)
            val callsBeforeReplacement = failedCalls

            HostServices.registerTimeZoneProvider(object : TimeZoneProvider {
                override fun currentZone(): String {
                    successfulCalls++
                    callbackThread = Thread.currentThread()
                    return "UTC"
                }
                override fun utcOffset(zone: String, utcSeconds: Long): Long? {
                    successfulCalls++
                    return 0
                }
            })
            HolderNative.onContract { handle ->
                val laneThread = Thread.currentThread()
                repeat(2) {
                    assertEquals(0, HostAdapterNativeProbe.calendarFromNativeThread(handle, project.projectId))
                }
                assertNotEquals(laneThread, callbackThread)
            }
            assertTrue(successfulCalls >= 2)
            assertEquals(callsBeforeReplacement, failedCalls)
        } finally {
            AndroidTimeZones.register()
        }
    }

    @Test
    fun initialize_saysWhatThisPhoneIsCalledAndWhichKeyItUses() {
        initialize()
        val said = org.json.JSONObject(dataDir.walk().single { it.name == "this-device.json" }.readText())
        assertEquals(deviceName(context), said.getString("name"))
        assertEquals(team.holder.android.git.keyFingerprint(team.holder.android.git.GitIdentity.sshPublicKeyLine()), said.getString("ssh_key"))
        // Home syncs nowhere yet, so there's nothing to list.
        assertEquals(emptyList<Any>(), HolderNative.listHomeDevices())
        val unknown = UUID.randomUUID().toString()
        assertThrows(team.holder.android.contract.NotFoundException::class.java) { HolderNative.removeHomeDevice(unknown) }
        assertThrows(team.holder.android.contract.NotFoundException::class.java) { HolderNative.restoreHomeDevice(unknown) }

        val home = HolderNative.listProjects().single { it.isHome }
        val folder = dataDir.resolve("projects").listFiles().orEmpty().single { it.resolve(".git").exists() }
        HolderNative.updateProjectGitRemote(home.projectId, folder.absolutePath)
        assertEquals("succeeded", HolderNative.gitSyncNow(home.projectId).pullStatus)
        val listed = HolderNative.listHomeDevices().single()
        assertEquals(deviceName(context), listed.name)
        assertEquals(said.getString("ssh_key"), listed.sshKey)
        assertTrue(listed.thisDevice)
        assertNotNull(listed.joinedAt)
        assertThrows(team.holder.android.contract.ConflictException::class.java) { HolderNative.removeHomeDevice(listed.deviceId) }
    }

    @Test
    fun initialize_bootstrapsEncryptedHomeWithTheContractsWelcomeCard() {
        initialize()

        val projects = HolderNative.listProjects()
        assertEquals(1, projects.size)
        assertEquals(team.holder.android.contract.HOME_PROJECT_NAME, projects.single().name)
        assertEquals("encrypted_git", projects.single().privacyMode)

        val cards = HolderNative.listCards(projects.single().projectId)
        assertEquals(1, cards.size)
        assertEquals("Welcome to Holder", cards.single().title)
        assertEquals(
            team.holder.android.contract.WELCOME_CARD,
            HolderNative.getCardContent(projects.single().projectId, cards.single().cardId),
        )

        // Opening again leaves the device's projects alone.
        HolderNative.close()
        initialize()
        assertEquals(projects, HolderNative.listProjects())
    }

    @Test
    fun projectAndCardRoundTrip_preservesUtf8AndSearchResults() {
        initialize()

        val project = HolderNative.createProject("Проект 🚀")
        val title = "Café 日本語 📝"
        val content = "# $title\n\nПривет, мир — résumé."
        val card = HolderNative.createCard(project.projectId, title, content)

        assertEquals(project.projectId, card.projectId)
        assertEquals(title, card.title)
        assertEquals(content, HolderNative.getCardContent(project.projectId, card.cardId))
        assertEquals(card, HolderNative.listCards(project.projectId).single { it.cardId == card.cardId })
        assertEquals(card, HolderNative.getCard(project.projectId, card.cardId))

        val results = HolderNative.searchCards(project.projectId, "résumé")
        assertEquals(1, results.size)
        assertEquals(card.cardId, results.single().cardId)
        assertEquals(title, results.single().title)
        assertNotNull(results.single().snippet)
    }

    @Test
    fun contractCardPage_exposesResponseOptionsAndFilters() {
        initialize()
        val project = HolderNative.createProject("Page proof")
        val parent = HolderNative.createCard(project.projectId, "Parent 🌍", "Parent body #proof")
        val child = HolderNative.createCard(project.projectId, "Child", "Child body", parent.cardId)

        val items = ArrayList<team.holder.android.contract.CardListItem>()
        var cursor: String? = null
        do {
            val page = HolderNative.listCardsPage(
                project.projectId, order = team.holder.android.contract.ListCardsOrder.SORT_KEY_ASC, limit = 1, cursor = cursor,
                includeContent = true, includeChildCount = true,
            )
            items.addAll(page.items)
            cursor = page.nextCursor
        } while (cursor != null)
        assertEquals(setOf(parent.cardId, child.cardId), items.map { it.cardId }.toSet())
        assertEquals("Parent body #proof", items.single { it.cardId == parent.cardId }.content)
        assertEquals(1, items.single { it.cardId == parent.cardId }.childCount)
        assertEquals("Child body", items.single { it.cardId == child.cardId }.content)

        val roots = HolderNative.listCardsPage(project.projectId, parent = team.holder.android.contract.ListCardsParent.Roots)
        assertEquals(listOf(parent.cardId), roots.items.map { it.cardId })
        assertNull(roots.items.single().content)
        assertNull(roots.items.single().childCount)
        val children = HolderNative.listCardsPage(project.projectId, parent = team.holder.android.contract.ListCardsParent.CardId(parent.cardId))
        assertEquals(listOf(child.cardId), children.items.map { it.cardId })
        val tagged = HolderNative.listCardsPage(project.projectId, tag = "proof")
        assertEquals(listOf(parent.cardId), tagged.items.map { it.cardId })
    }

    @Test
    fun cardReferenceResolution_acrossScopes() {
        initialize()
        val project = HolderNative.createProject("References")
        val first = HolderNative.createCard(project.projectId, "Shared title", "# Shared title")
        val second = HolderNative.createCard(project.projectId, "Shared title", "# Shared title")

        val byId = HolderNative.resolveCardReference(project.projectId, first.cardId) as CardReferenceResolution.Resolved
        assertEquals(first.cardId, byId.card.cardId)
        val byTitle = HolderNative.resolveCardReference(project.projectId, "Shared title") as CardReferenceResolution.Ambiguous
        assertEquals(setOf(first.cardId, second.cardId), byTitle.candidates.map { it.cardId }.toSet())
        assertEquals(CardReferenceResolution.NotFound,
            HolderNative.resolveCardReference(project.projectId, "missing-reference"))

        HolderNative.deleteCard(project.projectId, second.cardId)
        val trashed = HolderNative.resolveCardReference(project.projectId, second.cardId, 1) as CardReferenceResolution.Resolved
        assertEquals(second.cardId, trashed.card.cardId)
        assertNotNull(trashed.card.deletedAt)
    }

    @Test
    fun projectListing_preservesNullableFieldsAndUnicode() {
        initialize()
        val project = HolderNative.createProject("Café 日本語 📝", "plain")

        val projects = HolderNative.listProjects()
        assertEquals(2, projects.size)
        val listed = projects.single { it.projectId == project.projectId }
        assertEquals(project, listed)
        assertEquals("Café 日本語 📝", listed.name)
        assertNull(listed.gitRemoteUrl)
        assertEquals("plain", listed.privacyMode)
    }

    @Test
    fun projectWrites_defaultToEncryptedAndKeepTheirMode() {
        initialize()
        repeat(3) { round ->
            val created = HolderNative.createProject("Project $round 🚀")
            assertEquals("encrypted_git", created.privacyMode)
            assertNull(created.gitRemoteUrl)
            assertEquals(created, HolderNative.listProjects().single { it.projectId == created.projectId })

            val renamed = HolderNative.renameProject(created.projectId, "Renamed $round 日本語")
            assertEquals("Renamed $round 日本語", renamed.name)
            assertEquals("encrypted_git", renamed.privacyMode)
            assertEquals(renamed, HolderNative.listProjects().single { it.projectId == created.projectId })

            HolderNative.deleteProject(created.projectId)
            assertTrue(HolderNative.listProjects().none { it.projectId == created.projectId })
        }

        val encrypted = HolderNative.createProject("Encrypted 🚀", "encrypted_git")
        assertEquals("encrypted_git", encrypted.privacyMode)
    }

    @Test
    fun newProjectRequest_preservesImportedFields() {
        initialize()
        val id = UUID.randomUUID().toString()
        val root = dataDir.resolve("imported-project").absolutePath
        val createdAt = 1_700_000_000L
        val project = HolderNative.createProjectContract(NewProject(
            projectId = id,
            name = "Imported project",
            rootPath = root,
            gitProvider = "example",
            privacyMode = NewProjectPrivacyMode.PLAIN,
            createdAt = createdAt,
            updatedAt = createdAt + 10,
        ))
        assertEquals(id, project.projectId)
        assertEquals(root, project.rootPath)
        assertEquals("example", project.gitProvider)
        assertEquals(createdAt, project.createdAt)
        assertEquals(createdAt + 10, project.updatedAt)
    }

    @Test
    fun recoveryTokenExportAndImport_roundTripThroughJni() {
        initialize()
        val project = HolderNative.createProject("Recovery 🚀", "encrypted_git")
        val pin = "velvet badger-秘密"
        val exported = HolderNative.exportRecoveryToken(project.projectId, pin, team.holder.android.contract.RecoveryTokenExportRequestPurpose.SHARE)
        assertEquals(project.projectId, exported.projectId)
        assertTrue(exported.keyId.isNotEmpty())

        HolderNative.importRecoveryToken(project.projectId, pin, exported.recoveryToken)
        // Naming whoever was invited mustn't keep it from opening.
        HolderNative.importRecoveryToken(project.projectId, pin, OpenedFile.withInvitation(exported.recoveryToken, 40))
        val global = HolderNative.importRecoveryTokenGlobal(pin, exported.recoveryToken)
        assertEquals(project.projectId, global.projectId)
        assertFalse(global.projectCreated)
        assertFalse(global.remoteHintPresent)
        assertEquals("not_attempted", global.pullStatus)
        assertTrue(HolderNative.encryptionCheck(project.projectId).ok)
    }

    @Test
    fun globalRecoveryImport_createsProjectOnFreshDevice() {
        initialize()
        val project = HolderNative.createProject("New device recovery", "encrypted_git")
        val pin = "velvet badger lantern"
        val token = HolderNative.exportRecoveryToken(project.projectId, pin, team.holder.android.contract.RecoveryTokenExportRequestPurpose.SHARE).recoveryToken
        val originalDataDir = dataDir
        HolderNative.close()
        dataDir = context.cacheDir.resolve("holder-jni-recovery-${UUID.randomUUID()}")
        check(dataDir.mkdirs())
        originalDataDir.deleteRecursively()
        initialize()

        val imported = HolderNative.importRecoveryTokenGlobal(pin, token)
        assertEquals(project.projectId, imported.projectId)
        assertTrue(imported.projectCreated)
        assertFalse(imported.remoteHintPresent)
        assertEquals("not_attempted", imported.pullStatus)
        assertTrue(HolderNative.encryptionCheck(project.projectId).ok)
    }

    /** Text can still be on its way into the Home that has just become part of another one. */
    @Test
    fun textForTheHomeBefore_isSavedInTheOneNow() {
        initialize()
        val theirs = HolderNative.listProjects().single { it.isHome }
        val folder = HolderNative.onContract { team.holder.android.contract.Projects.getProject(it, theirs.projectId) }.rootPath
        HolderNative.updateProjectGitRemote(theirs.projectId, folder)
        val token = HolderNative.exportRecoveryToken(
            theirs.projectId, "a long password", team.holder.android.contract.RecoveryTokenExportRequestPurpose.RECOVER,
        ).recoveryToken
        HolderNative.close()
        val otherDevice = dataDir
        dataDir = context.cacheDir.resolve("holder-jni-home-${UUID.randomUUID()}")
        check(dataDir.mkdirs())
        pinTestStore(dataDir)
        try {
            initialize()
            val before = HolderNative.listProjects().single { it.isHome }.projectId
            val open = kotlinx.coroutines.runBlocking { HolderCardWriter.create(before, "Shopping", "Milk", null) }
            HolderNative.importRecoveryTokenGlobal("a long password", token)
            assertNull(HolderNative.homeBeingJoined())
            // As Core leaves it when the app is stopped before the cards came.
            val joined = HolderNative.onContract { team.holder.android.contract.Projects.getProject(it, theirs.projectId) }
            File(joined.rootPath, ".git/holder-joined-home").writeText("")
            assertEquals(theirs.projectId, HolderNative.homeBeingJoined())
            var changes = 0
            val onChange = HolderNative.onLocalChange
            HolderNative.onLocalChange = { changes++ }
            try {
                HolderNative.finishJoiningHome()
                assertEquals(1, changes)
                HolderNative.finishJoiningHome()
                assertEquals(1, changes)
            } finally {
                HolderNative.onLocalChange = onChange
            }
            assertNull(HolderNative.homeBeingJoined())
            assertEquals(theirs.projectId, HolderNative.listProjects().single().projectId)

            // As after a start, when only the phone's files say what was Home before.
            HolderNative.close()
            initialize()
            val copies = team.holder.android.editor.EditorRecoveryStore(dataDir.resolve("copies"))
            fun copy(key: String, cardId: String?, title: String, content: String) = copies.write(
                team.holder.android.editor.EditorRecoveryStore.Draft(
                    key, before, cardId, null, title, content, 0, 1, baseRevision = open.revision.takeIf { cardId != null },
                ),
            )
            copy("open", open.cardId, "Shopping", "Milk\nBread")
            copy("new", null, "Idea", "Written meanwhile")
            val saved = kotlinx.coroutines.runBlocking {
                team.holder.android.editor.RecoveryReplay.replay(copies, HolderCardWriter)
            }
            assertTrue("$saved", saved.size == 2 && saved.all { it.saved })
            assertEquals("Milk\nBread", HolderNative.getStoredCard(theirs.projectId, open.cardId).text.content)
            val idea = saved.single { it.key == "new" }.cardId!!
            assertEquals("Written meanwhile", HolderNative.getStoredCard(theirs.projectId, idea).text.content)
            assertTrue(copies.all().isEmpty())
        } finally {
            otherDevice.deleteRecursively()
        }
    }

    @Test
    fun globalRecoveryImport_retriesThroughJniWhenTheRemoteAppears() {
        initialize()
        val project = HolderNative.createProject("Retry recovery", "encrypted_git")
        val card = HolderNative.createCard(project.projectId, "Recovered card", "Remote body")
        val sourceDir = dataDir
        val remote = sourceDir.resolve("remote-repo")
        HolderNative.updateProjectGitRemote(project.projectId, remote.absolutePath)
        val pin = "velvet badger lantern"
        val token = HolderNative.exportRecoveryToken(project.projectId, pin, team.holder.android.contract.RecoveryTokenExportRequestPurpose.SHARE).recoveryToken
        HolderNative.close()
        dataDir = context.cacheDir.resolve("holder-jni-retry-${UUID.randomUUID()}")
        try {
            check(dataDir.mkdirs())
            initialize()
            val imported = HolderNative.importRecoveryTokenGlobal(pin, token)
            assertTrue(imported.projectCreated)
            assertTrue(imported.remoteConfigured)
            assertEquals("failed", imported.pullStatus)
            assertEquals("failed", HolderNative.gitSyncStatus(project.projectId).lastPullStatus)

            check(sourceDir.resolve("projects/retry-recovery").copyRecursively(remote))
            val retry = HolderNative.pullGit(project.projectId)
            assertEquals("succeeded", retry.status)
            assertEquals("Remote body", HolderNative.getCardContent(project.projectId, card.cardId))
            assertTrue(HolderNative.encryptionCheck(project.projectId).ok)
        } finally {
            sourceDir.deleteRecursively()
        }
    }

    @Test
    fun projectRemoteUpdate_setsAndClears() {
        initialize()
        val project = HolderNative.createProject("Remote project")
        val url = "https://example.com/holder-remote.git"

        val set = HolderNative.updateProjectGitRemote(project.projectId, url)
        assertEquals(url, set.gitRemoteUrl)
        assertEquals(set, HolderNative.listProjects().single { it.projectId == project.projectId })

        val cleared = HolderNative.updateProjectGitRemote(project.projectId, null)
        assertNull(cleared.gitRemoteUrl)
        assertEquals(cleared, HolderNative.listProjects().single { it.projectId == project.projectId })

        HolderNative.updateProjectGitRemote(project.projectId, url)
        assertNull(HolderNative.updateProjectGitRemote(project.projectId, "").gitRemoteUrl)
        assertThrows(RuntimeException::class.java) {
            HolderNative.updateProjectGitRemote("missing-project", url)
        }
    }

    @Test
    fun encryptionCheck_forPlainAndEncryptedProjects() {
        initialize()
        val plain = HolderNative.createProject("Plain check", "plain")
        val encrypted = HolderNative.createProject("Encrypted check", "encrypted_git")
        HolderNative.createCard(encrypted.projectId, "Private card", "# Private\n\nCafé 日本語 📝")

        val plainCheck = HolderNative.encryptionCheck(plain.projectId)
        assertEquals("plain", plainCheck.privacyMode)
        assertTrue(plainCheck.ok)
        assertEquals(0, plainCheck.checkedFiles)
        assertTrue(plainCheck.unsafePaths.isEmpty())

        val encryptedCheck = HolderNative.encryptionCheck(encrypted.projectId)
        assertEquals("encrypted_git", encryptedCheck.privacyMode)
        assertTrue(encryptedCheck.ok)
        assertTrue(encryptedCheck.checkedFiles > 0)
        assertEquals(0, encryptedCheck.unsafeFiles)
        assertTrue(encryptedCheck.unsafePaths.isEmpty())

        assertThrows(RuntimeException::class.java) {
            HolderNative.encryptionCheck("missing-project")
        }
    }

    @Test
    fun gitSyncState_beforeAndAfterFailedPush() {
        initialize()
        val project = HolderNative.createProject("Sync state project")
        val fresh = HolderNative.gitSyncStatus(project.projectId)
        assertNull(fresh.lastPushStatus)
        assertNull(fresh.lastPushAt)

        assertEquals("remote_unset", HolderNative.pushGit(project.projectId).status)
        assertEquals("remote_unset", HolderNative.gitSyncStatus(project.projectId).lastPushStatus)

        assertThrows(RuntimeException::class.java) { HolderNative.gitSyncStatus("missing-project") }
    }

    @Test
    fun gitPull_failsWithoutRemoteAndSucceedsWithOne() {
        initialize()
        val project = HolderNative.createProject("Pull project")

        val unset = HolderNative.pullGit(project.projectId)
        assertEquals("failed", unset.status)
        assertEquals(0, unset.conflictsResolved)
        assertThrows(RuntimeException::class.java) { HolderNative.pullGit("missing-project") }

        val repo = dataDir.resolve("projects/pull-project")
        assertTrue(repo.isDirectory)
        HolderNative.updateProjectGitRemote(project.projectId, repo.absolutePath)
        assertEquals("succeeded", HolderNative.pullGit(project.projectId).status)
    }

    @Test
    fun projectDataChanged_onlyWhenAPullMovesTheProject() = runBlocking {
        initialize()
        val project = HolderNative.createProject("Pull signal", "plain")
        // The project's commit, as the pull watch reads it, moves with a save.
        val before = HolderNative.projectHead(project.projectId)
        assertNotNull(before)
        HolderNative.createCard(project.projectId, "Moves HEAD", "")
        assertNotEquals(before, HolderNative.projectHead(project.projectId))

        // Pulling from itself brings nothing, so nothing is published.
        HolderNative.updateProjectGitRemote(
            project.projectId, dataDir.resolve("projects/pull-signal").absolutePath,
        )
        val published = mutableListOf<String>()
        val watcher = launch(Dispatchers.Unconfined) { HolderNative.projectDataChanged.collect { published += it } }
        assertEquals("succeeded", HolderNative.pullGit(project.projectId).status)
        assertEquals("succeeded", HolderNative.gitSyncNow(project.projectId).pullStatus)
        // ...while a published change reaches collectors.
        HolderNative.notifyProjectDataChanged(project.projectId)
        watcher.cancel()
        assertEquals(listOf(project.projectId), published)
    }

    @Test
    fun gitPushAndRemoteProbe_reportUnsetAndMissingRemotes() {
        initialize()
        val project = HolderNative.createProject("Git operations")

        val push = HolderNative.pushGit(project.projectId)
        assertEquals("remote_unset", push.status)
        assertEquals(0, push.aheadCount)

        val probe = HolderNative.probeRemoteUrl(project.projectId, dataDir.resolve("missing-remote").absolutePath)
        assertFalse(probe.remoteHasHead)
        assertNotEquals("reachable", probe.status)

        val test = HolderNative.testGitRemote(project.projectId, "main")
        assertEquals("remote_unset", test.status)
        assertEquals("Remote URL is not configured.", test.errorMessage)
    }

    @Test
    fun gitSyncNow_withAndWithoutRemote() {
        initialize()
        val project = HolderNative.createProject("Sync now")
        val untouched = HolderNative.gitSyncNow(project.projectId)
        assertFalse(untouched.pullAttempted)
        assertFalse(untouched.pushAttempted)

        HolderNative.updateProjectGitRemote(project.projectId, dataDir.resolve("projects/sync-now").absolutePath)
        val synced = HolderNative.gitSyncNow(project.projectId)
        assertTrue(synced.pullAttempted)
        assertEquals("succeeded", synced.pullStatus)
        assertTrue(synced.pushAttempted)
        assertNotNull(synced.pushStatus)
    }

    @Test
    fun gitSyncIfDue_followsCadenceAndSkipsProjectsWithoutRemote() {
        initialize()
        val project = HolderNative.createProject("Sync if due")
        val idle = HolderNative.gitSyncIfDue(project.projectId)
        assertFalse(idle.pullAttempted)
        assertFalse(idle.pushAttempted)

        HolderNative.updateProjectGitRemote(project.projectId, dataDir.resolve("projects/sync-if-due").absolutePath)
        assertTrue(HolderNative.gitSyncIfDue(project.projectId, 3600, 3600).pullAttempted)
        val again = HolderNative.gitSyncIfDue(project.projectId, 3600, 3600)
        assertFalse(again.pullAttempted)
        assertFalse(again.pushAttempted)

        assertThrows(RuntimeException::class.java) {
            HolderNative.gitSyncIfDue("no-such-project")
        }
    }

    @Test
    fun cardListing_returnsEveryCardInPlaceOrder() {
        initialize()
        val projectId = HolderNative.createProject("Card page").projectId
        val created = List(300) { index -> HolderNative.createCard(projectId, "Card $index 📝", "Body $index") }

        val listed = HolderNative.listCards(projectId)
        assertEquals(created.map { it.cardId }.toSet(), listed.map { it.cardId }.toSet())
        assertEquals(listed.sortedBy { it.sortKey }, listed)
        assertEquals("Card 7 📝", listed.single { it.cardId == created[7].cardId }.title)
    }

    @Test
    fun cardMetadata_respectsProjectScope() {
        initialize()
        val project = HolderNative.createProject("Metadata project")
        val other = HolderNative.createProject("Other project")
        val card = HolderNative.createCard(project.projectId, "Café 日本語 📝",
            "# Café 日本語 📝\n\n" + "body text ".repeat(4_096))

        assertEquals(card, HolderNative.getCard(project.projectId, card.cardId))
        assertThrows(RuntimeException::class.java) { HolderNative.getCard(other.projectId, card.cardId) }
    }

    @Test
    fun cardCreation_preservesUnicodeAndParent() {
        initialize()
        val project = HolderNative.createProject("Card creation")
        val parent = HolderNative.createCard(project.projectId, "Parent", "Parent body")
        val content = "# Café 日本語 📝\n\nПривет 🌍 #tag"

        val created = HolderNative.createCard(project.projectId, "Café 日本語 📝", content, parent.cardId)
        assertEquals(parent.cardId, created.parentCardId)
        assertEquals(created, HolderNative.getCard(project.projectId, created.cardId))
        assertEquals(content, HolderNative.getCardContent(project.projectId, created.cardId))
        assertThrows(RuntimeException::class.java) {
            HolderNative.createCard(project.projectId, "Missing parent", "body", "no-such-parent")
        }
        assertEquals("After error", HolderNative.createCard(project.projectId, "After error", "body").title)
    }

    @Test
    fun cardWrites_preserveEditorSemantics() {
        initialize()
        val project = HolderNative.createProject("Card writes")
        val other = HolderNative.createProject("Other project")
        val card = HolderNative.createCard(project.projectId, "Café 📝", "First body")
        assertThrows(RuntimeException::class.java) {
            updateCardText(other.projectId, card.cardId, "Wrong", "Wrong")
        }
        assertThrows(RuntimeException::class.java) {
            HolderNative.deleteCard(other.projectId, card.cardId)
        }
        // An empty title from the editor keeps the card's title.
        assertEquals("Café 📝", updateCardText(project.projectId, card.cardId, "", "Привет 🌍").text.title)
        assertEquals("Привет 🌍", HolderNative.getCardContent(project.projectId, card.cardId))

        repeat(3) { round ->
            val body = "Body $round #tag"
            updateCardText(project.projectId, card.cardId, "Café 📝", body)
            assertEquals(body, HolderNative.getCardContent(project.projectId, card.cardId))
            HolderNative.deleteCard(project.projectId, card.cardId)
            assertThrows(RuntimeException::class.java) { HolderNative.getCard(project.projectId, card.cardId) }
            assertEquals("Café 📝", HolderNative.restoreCard(project.projectId, card.cardId).title)
        }
    }

    @Test
    fun tagAndSearchLists_coverEveryCard() {
        initialize()
        val project = HolderNative.createProject("Record lists")
        repeat(8) { index ->
            HolderNative.createCard(project.projectId, "Résumé $index 📝", "A résumé about #urgent and #android $index")
        }
        assertEquals(setOf(HolderTagCount("android", 8), HolderTagCount("urgent", 8)),
            HolderNative.listProjectTags(project.projectId).toSet())
        val results = HolderNative.searchCards(project.projectId, "résumé")
        assertEquals(8, results.size)
        assertTrue(results.all { it.title.startsWith("Résumé ") })
    }

    @Test
    fun cardListing_followsCursorPastTheFirstPage() {
        initialize()
        // Seeded as one restore, from copies of a real card's snapshot line with their identity changed.
        val source = HolderNative.createProject("Seed source")
        HolderNative.createCard(source.projectId, "Seed", "Body")
        val template = JSONObject(HolderNative.recoverySnapshotPage(source.projectId, null, 1).lines.single())
        val lines = List(5_001) { index ->
            val card = JSONObject(template.getJSONObject("card").toString())
                .put("card_id", "seed-$index")
                .put("title", if (index == 5_000) "Café 日本語 📝" else "Card $index")
                .put("content", "Body $index")
                .put("created_at", index)
                .put("updated_at", index)
            JSONObject(template.toString()).put("card", card).toString()
        }
        val project = HolderNative.restoreRecoverySnapshot("Paged cards", "plain", lines.joinToString("\n"), "Seed card page")

        val listed = HolderNative.listCards(project.projectId)
        assertEquals(5_001, listed.size)
        assertEquals(5_001, listed.map { it.cardId }.toSet().size)
        assertEquals(List(5_000) { "Card $it" }.toSet() + "Café 日本語 📝", listed.map { it.title }.toSet())
        assertEquals(1, listed.count { it.title == "Café 日本語 📝" })
        assertEquals(listed, HolderNative.listCards(project.projectId))
    }

    @Test
    fun backupSnapshot_bringsTheProjectBackAsItWas() {
        initialize()
        val project = HolderNative.createProject("Backed up")
        val parent = HolderNative.createCard(project.projectId, "Parent", "Parent body")
        val child = HolderNative.createCard(project.projectId, "Child", "Child body", parent.cardId)
        HolderNative.createCard(project.projectId, "Grandchild", "Grandchild body", child.cardId)

        val file = File(dataDir, "backup/snapshot.jsonl.gz")
        val written = team.holder.android.git.backup.SnapshotWriter.writeDeviceSnapshot(file, pageSize = 2)
        assertFalse(written.truncated)
        val group = team.holder.android.git.backup.SnapshotReader.readGroups(file)
            .single { it.projectName == "Backed up" }
        assertEquals(3, group.cardCount)
        HolderNative.deleteProject(project.projectId)
        val (restored, added) = HolderNative.restoreBackup(group, "Restore")

        assertEquals(3, added)
        assertEquals(project.projectId, restored.projectId)
        val cards = HolderNative.listCards(restored.projectId).associateBy { it.title }
        assertEquals(setOf("Parent", "Child", "Grandchild"), cards.keys)
        assertNull(cards.getValue("Parent").parentCardId)
        assertEquals(cards.getValue("Parent").cardId, cards.getValue("Child").parentCardId)
        assertEquals(cards.getValue("Child").cardId, cards.getValue("Grandchild").parentCardId)
        assertEquals(parent.cardId, cards.getValue("Parent").cardId)
        assertEquals(child.cardId, cards.getValue("Child").cardId)
        assertEquals("Child body", HolderNative.getCardContent(restored.projectId, cards.getValue("Child").cardId))
    }

    @Test
    fun backupSnapshot_restoreRefusesALineCoreCannotRead() {
        initialize()
        val before = HolderNative.listProjects().size
        assertThrows(Exception::class.java) {
            HolderNative.restoreRecoverySnapshot("Broken", "plain", "not a snapshot line", "Restore")
        }
        assertEquals(before, HolderNative.listProjects().size)
    }

    @Test
    fun calendar_findsMilestonesOnTheDeviceLocalDay_westOfUtc() {
        val previous = java.util.TimeZone.getDefault()
        java.util.TimeZone.setDefault(java.util.TimeZone.getTimeZone("America/Los_Angeles"))
        try {
            initialize()
            val project = HolderNative.createProject("Calendar zones")
            val card = HolderNative.createCard(project.projectId, "Plans", "Plans")
            val zone = java.time.ZoneId.of("America/Los_Angeles")
            // An all-day milestone on 2 November, held as UTC midnight on the 2nd.
            val allDay = HolderNative.addCardMilestone(project.projectId, card.cardId,
                startAt = java.time.LocalDate.of(2026, 11, 2).atStartOfDay(java.time.ZoneOffset.UTC).toEpochSecond(),
                allDay = true, kind = "Birthday")
            // A timed milestone at 18:00 on 2 November in Los Angeles: 02:00 UTC on the 3rd.
            val timed = HolderNative.addCardMilestone(project.projectId, card.cardId,
                startAt = java.time.LocalDateTime.of(2026, 11, 2, 18, 0).atZone(zone).toEpochSecond(),
                kind = "Dinner")
            // The whole of 2 November in Los Angeles.
            val from = java.time.LocalDate.of(2026, 11, 2).atStartOfDay(zone).toEpochSecond()
            val to = java.time.LocalDate.of(2026, 11, 3).atStartOfDay(zone).toEpochSecond() - 1
            val found = HolderNative.listMilestonesInRange(project.projectId, from, to).map { it.milestoneId }.toSet()
            assertEquals(setOf(allDay.milestoneId, timed.milestoneId), found)
            // 3 November in Los Angeles has neither: the timed one is the 2nd here, though the 3rd in UTC.
            val nextFrom = to + 1
            val nextTo = java.time.LocalDate.of(2026, 11, 4).atStartOfDay(zone).toEpochSecond() - 1
            assertTrue(HolderNative.listMilestonesInRange(project.projectId, nextFrom, nextTo).isEmpty())
        } finally {
            java.util.TimeZone.setDefault(previous)
        }
    }

    @Test
    fun cardListing_errorLeavesReadLaneUsable() {
        initialize()
        val project = HolderNative.listProjects().single()

        assertThrows(RuntimeException::class.java) { HolderNative.listCards("missing-project") }
        assertEquals(1, HolderNative.listCards(project.projectId).size)
    }

    @Test
    fun projectActivity_countsCardsAndKeepsTheProjectAsCreated() {
        initialize()
        val project = HolderNative.createProject("Busy project")
        val empty = HolderNative.createProject("Empty project")
        HolderNative.createCard(project.projectId, "First card", "# First card")
        HolderNative.createCard(project.projectId, "Second card", "# Second card")

        val activity = HolderNative.listProjectActivity()
        assertEquals(2, activity.getValue(project.projectId).cardCount)
        assertNotNull(activity.getValue(project.projectId).lastCardChangeAt)
        assertEquals(0, activity.getValue(empty.projectId).cardCount)
        assertNull(activity.getValue(empty.projectId).lastCardChangeAt)
        // The activity is kept apart: the project itself is as it was made.
        assertEquals(project, HolderNative.listProjects().single { it.projectId == project.projectId })
    }

    @Test
    fun closeAndReopen_preservesProjectAndCardData() {
        initialize()
        val project = HolderNative.createProject("Persistent project")
        val card = HolderNative.createCard(project.projectId, "Persistent card", "# Persistent card\n\nBody")

        HolderNative.close()
        initialize()

        assertEquals(project, HolderNative.listProjects().single { it.projectId == project.projectId })
        assertEquals("# Persistent card\n\nBody", HolderNative.getCardContent(project.projectId, card.cardId))
    }

    @Test
    fun databaseRebuild_restoresProjectsAndCardsFromDurableFiles() {
        initialize()
        val project = HolderNative.createProject("Rebuild project")
        val card = HolderNative.createCard(
            project.projectId,
            "Rebuilt card",
            "# Rebuilt card\n\nThis body is durable.",
        )

        val dryRun = HolderNative.rebuildDatabase(
            context = context,
            dataDir = dataDir,
            schemaSql = schemaSql,
            dryRun = true,
        )
        assertTrue(dryRun.dryRun)
        assertEquals(2, dryRun.projects)

        HolderNative.close()
        assertTrue(dataDir.resolve("server/holder.db").delete())

        val rebuilt = HolderNative.rebuildDatabase(
            context = context,
            dataDir = dataDir,
            schemaSql = schemaSql,
        )
        assertEquals("missing", rebuilt.previousHealth)
        assertEquals(2, rebuilt.projects)
        assertEquals(
            "# Rebuilt card\n\nThis body is durable.",
            HolderNative.getCardContent(project.projectId, card.cardId),
        )
    }

    @Test
    fun initialize_rebuildsEncryptedProjectUsingAndroidKeyring() {
        initialize()
        val project = HolderNative.createProject(
            name = "Encrypted rebuild project",
            privacyMode = "encrypted_git",
        )
        val content = "# Private card\n\nThis encrypted body survives reconstruction."
        val card = HolderNative.createCard(project.projectId, "Private card", content)
        assertTrue(HolderNative.encryptionCheck(project.projectId).ok)

        HolderNative.close()
        assertTrue(dataDir.resolve("server/holder.db").delete())

        // initialize() must register the Android keyring before holder_context_open()
        // notices the missing projection and reconstructs the encrypted project.
        initialize()

        assertEquals("encrypted_git", HolderNative.listProjects()
            .single { it.projectId == project.projectId }
            .privacyMode)
        assertEquals(content, HolderNative.getCardContent(project.projectId, card.cardId))
        assertTrue(HolderNative.encryptionCheck(project.projectId).ok)
    }

    /** #994: the folder a deleted project leaves behind stopped Holder from opening. */
    @Test
    fun deletedProject_staysDeletedAfterAnAppUpdateOrALostDatabase() {
        initialize()
        val kept = HolderNative.createProject("Kept")
        val card = HolderNative.createCard(kept.projectId, "Kept card", "Still here.")
        val before = dataDir.resolve("projects").listFiles().orEmpty().toSet()
        val deleted = HolderNative.createProject("Deleted")
        val folder = (dataDir.resolve("projects").listFiles().orEmpty().toSet() - before).single()
        HolderNative.deleteProject(deleted.projectId)
        assertTrue(folder.isDirectory)
        val expected = HolderNative.listProjects().map { it.projectId }.toSet()

        fun reopenAfter(change: () -> Unit) {
            HolderNative.close()
            change()
            initialize()
            assertEquals(expected, HolderNative.listProjects().map { it.projectId }.toSet())
            assertEquals("Still here.", HolderNative.getCardContent(kept.projectId, card.cardId))
            assertTrue(folder.isDirectory)
        }
        reopenAfter {
            android.database.sqlite.SQLiteDatabase.openDatabase(
                dataDir.resolve("server/holder.db").path, null,
                android.database.sqlite.SQLiteDatabase.OPEN_READWRITE,
            ).use { it.execSQL("UPDATE schema_version SET version = version - 1") }
        }
        reopenAfter {
            dataDir.resolve("server").listFiles { f -> f.name.startsWith("holder.db") }?.forEach { it.delete() }
        }
    }

    @Test
    fun deletingMissingCard_returnsNativeErrorThroughKotlinBoundary() {
        initialize()

        val error = assertThrows(RuntimeException::class.java) {
            HolderNative.deleteCard("project-that-does-not-exist", "card-that-does-not-exist")
        }

        assertTrue(error.message.orEmpty().isNotBlank())
    }

    @Test
    fun trashRestorePurge_roundTripsThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("Trash test project")
        val card = HolderNative.createCard(project.projectId, "Doomed", "original content")

        HolderNative.deleteCard(project.projectId, card.cardId)

        assertTrue(HolderNative.listCards(project.projectId).none { it.cardId == card.cardId })
        val trashed = HolderNative.listTrashedCards(project.projectId).single { it.cardId == card.cardId }
        assertNotNull(trashed.deletedAt)
        assertThrows(RuntimeException::class.java) { HolderNative.getCard(project.projectId, card.cardId) }

        val restored = HolderNative.restoreCard(project.projectId, card.cardId)
        assertEquals(card.cardId, restored.cardId)
        assertEquals("original content", HolderNative.getCardContent(project.projectId, card.cardId))
        assertEquals(1, HolderNative.listCards(project.projectId).count { it.cardId == card.cardId })
        assertTrue(HolderNative.listTrashedCards(project.projectId).none { it.cardId == card.cardId })

        HolderNative.deleteCard(project.projectId, card.cardId)
        HolderNative.purgeCard(project.projectId, card.cardId)

        assertTrue(HolderNative.listTrashedCards(project.projectId).none { it.cardId == card.cardId })
        assertThrows(RuntimeException::class.java) { HolderNative.getCardContent(project.projectId, card.cardId) }
    }

    @Test
    fun trashPurge_respectsProjectAndEmptiesOnlyItsCards() {
        initialize()
        val project = HolderNative.createProject("Trash purge")
        val other = HolderNative.createProject("Other trash")
        val first = HolderNative.createCard(project.projectId, "First", "body")
        val second = HolderNative.createCard(project.projectId, "Second", "body")
        val otherCard = HolderNative.createCard(other.projectId, "Other", "body")
        for ((projectId, cardId) in listOf(
            project.projectId to first.cardId,
            project.projectId to second.cardId,
            other.projectId to otherCard.cardId,
        )) HolderNative.deleteCard(projectId, cardId)

        assertThrows(RuntimeException::class.java) {
            HolderNative.purgeCard(other.projectId, first.cardId)
        }
        HolderNative.purgeCard(project.projectId, first.cardId)
        assertEquals(listOf(second.cardId), HolderNative.listTrashedCards(project.projectId).map { it.cardId })
        HolderNative.emptyCardTrash(project.projectId)
        assertTrue(HolderNative.listTrashedCards(project.projectId).isEmpty())
        assertEquals(otherCard.cardId, HolderNative.listTrashedCards(other.projectId).single().cardId)
    }

    @Test
    fun cardLinks_roundTripThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("Connections test project")
        val blocked = HolderNative.createCard(project.projectId, "Blocked task", "content")
        val blocking = HolderNative.createCard(project.projectId, "Blocking task", "content")

        val empty = HolderNative.listCardLinks(project.projectId, blocked.cardId)
        assertTrue(empty.outgoing.isEmpty())
        assertTrue(empty.backlinks.isEmpty())

        HolderNative.addCardLink(project.projectId, blocked.cardId, blocking.cardId, "blocked_by", "waiting")
        val outgoing = HolderNative.listCardLinks(project.projectId, blocked.cardId).outgoing
        assertEquals(1, outgoing.size)
        assertEquals("waiting", outgoing.single().label)
        assertEquals(blocking.cardId, outgoing.single().toCardId)
        assertEquals("Blocking task", outgoing.single().toTitle)

        val blockingLinks = HolderNative.listCardLinks(project.projectId, blocking.cardId)
        assertEquals(1, blockingLinks.backlinks.size)
        assertEquals(blocked.cardId, blockingLinks.backlinks.single().fromCardId)
        assertEquals("Blocked task", blockingLinks.backlinks.single().fromTitle)

        HolderNative.removeCardLink(project.projectId, blocked.cardId, blocking.cardId, "blocked_by")
        assertTrue(HolderNative.listCardLinks(project.projectId, blocked.cardId).outgoing.isEmpty())
        assertTrue(HolderNative.listCardLinks(project.projectId, blocking.cardId).backlinks.isEmpty())
    }

    @Test
    fun linkKinds_labelBothEndsAndHumanizeUnknownKinds() {
        initialize()
        val kinds = HolderNative.listLinkKinds()
        assertEquals(100, kinds.size)
        assertEquals(HolderLinkKind("ref", "References", "Referenced by"), kinds.single { it.id == "ref" })
        assertEquals("Depends on", HolderNative.linkKindLabel("depends_on", forward = true))
        assertEquals("Required by", HolderNative.linkKindLabel("depends_on", forward = false))
        assertEquals("My custom kind", HolderNative.linkKindLabel("my_custom_kind", forward = false))
        // Sync's link from a conflict copy to its card: the card's side must not read "copy of".
        assertEquals("Conflict copy of", HolderNative.linkKindLabel("conflict_copy_of", forward = true))
        assertEquals("Has conflict copy", HolderNative.linkKindLabel("conflict_copy_of", forward = false))
    }

    @Test
    fun cardLinks_reflectParentChildHierarchyThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("Hierarchy test project")
        val parent = HolderNative.createCard(project.projectId, "Parent card", "content")
        val child = HolderNative.createCard(project.projectId, "Child card", "content", parent.cardId)

        val parentLinks = HolderNative.listCardLinks(project.projectId, parent.cardId)
        assertEquals(null, parentLinks.parent)
        assertEquals(1, parentLinks.children.size)
        assertEquals(child.cardId, parentLinks.children.single().cardId)

        val childLinks = HolderNative.listCardLinks(project.projectId, child.cardId)
        assertEquals(parent.cardId, childLinks.parent?.cardId)
        assertEquals("Parent card", childLinks.parent?.title)
        assertTrue(childLinks.children.isEmpty())
    }

    @Test
    fun locations_listNewestFirstAndNoneForAnUnknownProject() {
        initialize()
        val project = HolderNative.createProject("Locations project")
        HolderNative.createLocation("older", project.projectId, "Older", "local_directory", mapOf("path" to "/a"), 1_700_000_000)
        HolderNative.createLocation("newer", project.projectId, "Newer 📁", "s3_compatible", mapOf("bucket" to "b"), 1_700_000_100)

        val listed = HolderNative.listLocations(project.projectId)
        assertEquals(listOf("newer", "older"), listed.map { it.locationId })
        assertEquals("Newer 📁", listed.first().name)
        assertEquals("s3_compatible", listed.first().provider)
        assertEquals(mapOf("bucket" to "b"), listed.first().configuration)
        assertTrue(HolderNative.listLocations("no-such-project").isEmpty())
    }

    @Test
    fun cardTags_offerRemovalOnlyWhereRemoveCardTagWorks() {
        initialize()
        val project = HolderNative.createProject("Removable tags project")
        val card = HolderNative.createCard(project.projectId, "Tagged",
            "Prose with #prose\n\n#line")
        HolderNative.addCardTag(project.projectId, card.cardId, "Kept")

        val tags = HolderNative.cardTags(project.projectId, card.cardId)
        assertEquals(listOf("kept", "line", "prose"), tags.tags)
        // A tag written in the text would stay, so it is not offered.
        assertEquals(listOf("kept"), tags.removable)

        assertEquals(HolderNative.RemoveTagResult.REMOVED,
            HolderNative.removeCardTag(project.projectId, card.cardId, "kept"))
        assertEquals(HolderNative.RemoveTagResult.WRITTEN_IN_TEXT,
            HolderNative.removeCardTag(project.projectId, card.cardId, "line"))
        assertEquals(listOf("line", "prose"), HolderNative.cardTags(project.projectId, card.cardId).tags)
    }

    @Test
    fun tags_roundTripThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("Tags test project")
        val card = HolderNative.createCard(project.projectId, "Tagged", "Body mentioning #TODO and #android.")

        assertEquals(listOf("android", "todo"), HolderNative.listCardTags(project.projectId, card.cardId))

        val withTodo = HolderNative.cardsWithTag(project.projectId, "TODO")
        assertEquals(1, withTodo.size)
        assertEquals(card.cardId, withTodo.single().cardId)

        val projectTags = HolderNative.listProjectTags(project.projectId)
        assertEquals(2, projectTags.size)
        assertTrue(projectTags.all { it.count == 1 })

        updateCardText(project.projectId, card.cardId, "Tagged", "Only #urgent now.")
        assertEquals(listOf("urgent"), HolderNative.listCardTags(project.projectId, card.cardId))
        assertTrue(HolderNative.cardsWithTag(project.projectId, "todo").isEmpty())
    }

    @Test
    fun tagFilteredCards_pageWithinTheirProject() {
        initialize()
        val project = HolderNative.createProject("Tag pages")
        val other = HolderNative.createProject("Other tags")
        val cards = listOf(20L, 20L, 15L).mapIndexed { index, updatedAt ->
            HolderNative.onContract {
                Cards.createCard(it, project.projectId, NewCard(
                    title = "Tagged $index", content = "Body #TODO",
                    createdAt = (index + 1).toLong(), updatedAt = updatedAt,
                ))
            }
        }
        HolderNative.createCard(project.projectId, "Untagged", "Body")
        HolderNative.createCard(other.projectId, "Other project tag", "Body #TODO")

        val tagged = HolderNative.cardsWithTag(project.projectId, "todo")
        val expected = cards.take(2).map { it.cardId }.sortedDescending() + cards.last().cardId
        assertEquals(expected, tagged.map { it.cardId })
        assertEquals(tagged, HolderNative.cardsWithTagPaged(project.projectId, "TODO", 1))
        assertTrue(HolderNative.cardsWithTag(project.projectId, "missing").isEmpty())
    }

    @Test
    fun milestones_roundTripThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("Milestones test project")
        val card = HolderNative.createCard(project.projectId, "Renewal", "content")

        assertTrue(HolderNative.listCardMilestones(project.projectId, card.cardId).isEmpty())

        // An all-day milestone is a calendar date, stored as its midnight UTC.
        val start = 1_799_971_200L
        val added = HolderNative.addCardMilestone(
            projectId = project.projectId,
            cardId = card.cardId,
            startAt = start,
            endAt = null,
            allDay = true,
            kind = "Renewal",
            description = "Car insurance",
        )
        assertEquals(card.cardId, added.cardId)
        assertEquals(start, added.startAt)
        assertNull(added.endAt)
        assertTrue(added.allDay)
        assertEquals("Renewal", added.kind)
        assertEquals("Car insurance", added.description)

        assertEquals(added, HolderNative.listCardMilestones(project.projectId, card.cardId).single())

        val moved = HolderNative.updateCardMilestone(project.projectId, card.cardId, added.milestoneId,
            startAt = start + 86_400, kind = OptionalString.Clear)
        assertEquals(start + 86_400, moved.startAt)
        assertTrue(moved.allDay)
        assertNull(moved.kind)
        assertEquals("Car insurance", moved.description)
        HolderNative.updateCardMilestone(project.projectId, card.cardId, added.milestoneId, startAt = start)

        val inRange = HolderNative.listMilestonesInRange(project.projectId, start - 3600, start + 3600)
        assertEquals(1, inRange.size)
        assertEquals(added.milestoneId, inRange.single().milestoneId)
        assertEquals("Renewal", inRange.single().cardTitle)

        // An all-day milestone is on its whole day, not just at midnight; the next day has none.
        val startDay = java.time.Instant.ofEpochSecond(start).atOffset(java.time.ZoneOffset.UTC).toLocalDate()
        val zone = java.time.ZoneId.systemDefault()
        val laterThatDay = startDay.atTime(15, 0).atZone(zone).toEpochSecond()
        assertEquals(added.milestoneId,
            HolderNative.listMilestonesInRange(project.projectId, laterThatDay, laterThatDay + 3600).single().milestoneId)
        val nextDay = startDay.plusDays(1).atTime(15, 0).atZone(zone).toEpochSecond()
        assertTrue(HolderNative.listMilestonesInRange(project.projectId, nextDay, nextDay + 3600).isEmpty())

        HolderNative.removeCardMilestone(project.projectId, card.cardId, added.milestoneId)
        assertTrue(HolderNative.listCardMilestones(project.projectId, card.cardId).isEmpty())
        assertTrue(HolderNative.listMilestonesInRange(project.projectId, start - 3600, start + 3600).isEmpty())
    }

    @Test
    fun milestones_supportASpanWithAnEndAndSurviveCardTrash() {
        initialize()
        val project = HolderNative.createProject("Milestone span test project")
        val card = HolderNative.createCard(project.projectId, "Conference", "content")

        val start = 1_800_000_000L
        val end = start + 2 * 24 * 60 * 60
        val added = HolderNative.addCardMilestone(project.projectId, card.cardId, startAt = start, endAt = end)
        assertEquals(end, added.endAt)

        val inRange = HolderNative.listMilestonesInRange(project.projectId, start - 3600, start + 3600)
        assertEquals(1, inRange.size)

        HolderNative.deleteCard(project.projectId, card.cardId)
        assertTrue(HolderNative.listMilestonesInRange(project.projectId, start - 3600, end + 3600).isEmpty())
    }

    @Test
    fun startScreen_aMissingCardFileLeavesTheRestOfRecent() {
        initialize()
        val root = dataDir.resolve("recent-missing-file").absolutePath
        val project = HolderNative.createProjectContract(NewProject(
            name = "Recent missing file", rootPath = root, privacyMode = NewProjectPrivacyMode.PLAIN))
        val cards = (1..3).map { HolderNative.createCard(project.projectId, "Recent $it", "Body $it") }
        val gone = cards[1]
        val relPath = HolderNative.listCardsPage(project.projectId).items.single { it.cardId == gone.cardId }.relPath
        assertTrue(File(root, relPath).delete())

        val recent = loadStartScreenData().recentCards.filter { it.projectId == project.projectId }
        assertEquals(cards.map { it.cardId }.toSet(), recent.map { it.cardId }.toSet())
        assertEquals("", recent.single { it.cardId == gone.cardId }.snippet)
        assertEquals("Body 1", recent.single { it.cardId == cards[0].cardId }.snippet)
    }

    @Test
    fun milestones_withoutASingleStartAreShownByTheirOwnDate() {
        initialize()
        val project = HolderNative.createProject("Due milestone test project")
        val card = HolderNative.createCard(project.projectId, "Tax return", "content")
        // As the CLI writes `holder milestone add --date due=2026-12-01`: no start at all. And a
        // hand-edited one with two starts and a single review date.
        val due = HolderNative.onContract {
            Milestones.addCardMilestone(it, project.projectId, card.cardId,
                NewMilestone(dates = listOf(MilestoneDate(role = "due", date = "2026-12-01"))))
        }
        val twoStarts = HolderNative.onContract {
            Milestones.addCardMilestone(it, project.projectId, card.cardId, NewMilestone(dates = listOf(
                MilestoneDate(role = "start", date = "2026-12-10"),
                MilestoneDate(role = "start", date = "2026-12-11"),
                MilestoneDate(role = "review", datetime = "2026-12-12T09:00:00Z"),
            )))
        }

        val shown = HolderNative.listCardMilestones(project.projectId, card.cardId).associateBy { it.milestoneId }
        val dueShown = shown.getValue(due.milestoneId)
        assertEquals(LocalDate.parse("2026-12-01").atStartOfDay(ZoneOffset.UTC).toEpochSecond(), dueShown.startAt)
        assertEquals("due", dueShown.role)
        assertTrue(dueShown.allDay)
        assertNull(dueShown.endAt)
        assertFalse(dueShown.hasSpan)
        assertEquals("Due", dueShown.displayKind)
        val reviewShown = shown.getValue(twoStarts.milestoneId)
        assertEquals("review", reviewShown.role)
        assertEquals(OffsetDateTime.parse("2026-12-12T09:00:00Z").toEpochSecond(), reviewShown.startAt)
        assertFalse(reviewShown.allDay)

        // The calendar finds it by its due date.
        val dueDay = dueShown.startAt
        assertEquals(listOf(due.milestoneId),
            HolderNative.listMilestonesInRange(project.projectId, dueDay, dueDay + 3600).map { it.milestoneId })

        // Moving it changes the due date in place: it doesn't gain a start.
        val newDay = LocalDate.parse("2026-12-03").atStartOfDay(ZoneOffset.UTC).toEpochSecond()
        val moved = HolderNative.updateCardMilestone(project.projectId, card.cardId, due.milestoneId,
            startAt = newDay, endAt = OptionalLong.Clear, allDay = true, kind = OptionalString.Value("Tax"))
        assertEquals(newDay, moved.startAt)
        assertEquals("Tax", moved.displayKind)
        val stored = HolderNative.onContract { Milestones.listCardMilestones(it, project.projectId, card.cardId) }
        assertEquals(listOf(MilestoneDate(role = "due", date = "2026-12-03")),
            stored.single { it.milestoneId == due.milestoneId }.dates)
        // The others are kept as they were.
        assertEquals(twoStarts.dates, stored.single { it.milestoneId == twoStarts.milestoneId }.dates)
        assertThrows(IllegalArgumentException::class.java) {
            HolderNative.updateCardMilestone(project.projectId, card.cardId, due.milestoneId,
                endAt = OptionalLong.Value(newDay + 86400))
        }
    }

    @Test
    fun history_rereadsThePersonAndEvidenceWithoutChangingTheGitAuthor() {
        initialize()
        val project = HolderNative.createProject("House").projectId
        val email = "4+bob@users.noreply.github.com"
        val person = HolderNative.onContract {
            Identities.setMyCommitAuthor(it, project, MyCommitAuthorChoice(
                mode = MyCommitAuthorChoiceMode.CUSTOM, name = "B. Jones", email = email,
            ))
            Identities.createIdentity(it, project).identityId
        }
        val card = HolderNative.createCard(project, "Kitchen", "Order tiles").cardId
        fun read() = HolderNative.listCardHistory(project, card).entries.single()
        fun name(text: String, previous: String? = null) = HolderNative.onContract {
            val alias = Identities.addClaim(it, project, NewClaim(
                subject = ClaimReference(ClaimReferenceObjectType.IDENTITY, person),
                property = "known_as", value = ClaimText(ClaimTextKind.TEXT, text),
            ))
            Identities.setPreferredName(it, project, person, PreferredName(previous, alias.claimId))
            alias.claimId
        }

        val original = read()
        assertEquals("B. Jones", original.authorName)
        assertEquals(email, original.authorEmail)
        assertEquals("B. Jones (@bob)", original.authorCredit())
        val link = HolderNative.onContract {
            Identities.confirmGitAuthor(it, project, GitAuthorConfirmation(person, original.authorName, email))
        }
        assertEquals(original.authorCredit(), read().authorCredit())
        val first = name("Robert Jones")
        val recognised = read()
        assertEquals("Robert Jones", recognised.authorCredit())
        val save = recognised.saves.single()
        val evidence = HolderNative.contributorsForSave(project, recognised, save).single()
        assertEquals(person, evidence.identityId)
        assertEquals(link.claimId, evidence.claims.single().claimId)
        assertEquals("B. Jones", evidence.recent!!.authors.single().name)

        name("Rob Jones", first)
        assertEquals("Rob Jones", read().authorCredit())
        HolderNative.onContract { Identities.withdrawClaim(it, project, link.claimId) }
        assertTrue(HolderNative.contributorsForSave(project, recognised, save).isEmpty())
        assertEquals(original, read())
    }

    @Test
    fun history_roundTripsListCompareAndRestoreThroughTheFullJniBoundary() {
        initialize()
        val project = HolderNative.createProject("History test project")
        val card = HolderNative.createCard(project.projectId, "Knife care", "Sharpen at 15 degrees")

        val firstPage = HolderNative.listCardHistory(project.projectId, card.cardId)
        assertEquals(1, firstPage.entries.size)
        assertEquals("created", firstPage.entries.single().kind)
        val creation = firstPage.entries.single()
        assertEquals(HistoryAttributionState.UNKNOWN, creation.attribution?.state)
        assertEquals(creation.attribution, creation.saves.single().attribution)
        assertNotNull(firstPage.headOid)
        val creationOid = firstPage.entries.single().lastOid

        updateCardText(project.projectId, card.cardId, "Knife care", "Sharpen at 15-20 degrees")

        val page = HolderNative.listCardHistory(project.projectId, card.cardId)
        assertEquals(2, page.entries.size)
        assertEquals(page.headOid, page.entries.first().lastOid)

        // "Since this version": the creation event's own state through to the current saved
        // version -- from is the state AT creationOid, which exists, not the absent state
        // before it (that's the separate creationComparison case below).
        val sinceComparison = HolderNative.compareCardHistory(
            project.projectId, card.cardId, creationOid, page.headOid!!,
        )
        assertTrue(sinceComparison.from.exists)
        assertEquals("Sharpen at 15 degrees", sinceComparison.from.body)
        assertTrue(sinceComparison.to.exists)
        assertEquals("Sharpen at 15-20 degrees", sinceComparison.to.body)

        // The card's creation event has no earlier version: fromOid omitted entirely.
        val creationComparison = HolderNative.compareCardHistory(
            project.projectId, card.cardId, null, creationOid,
        )
        assertFalse(creationComparison.from.exists)
        assertEquals("", creationComparison.from.oid)
        assertEquals("Sharpen at 15 degrees", creationComparison.to.body)

        // Tags kept outside the text are named, as the text comparison can't show them.
        HolderNative.addCardTag(project.projectId, card.cardId, "kitchen")
        val tagged = HolderNative.listCardHistory(project.projectId, card.cardId).headOid!!
        val tagChange = HolderNative.compareCardHistory(project.projectId, card.cardId, page.headOid, tagged)
        assertEquals("Added #kitchen", tagChange.summary)
        assertEquals(listOf("kitchen"), tagChange.addedTags)
        assertEquals(emptyList<String>(), tagChange.removedTags)
        HolderNative.removeCardTag(project.projectId, card.cardId, "kitchen")

        // Restoration is a new forward commit -- never a rewrite -- so the pre-restore edit
        // remains its own reachable history entry afterwards.
        val restored = HolderNative.restoreCardHistory(project.projectId, card.cardId, creationOid)
        assertEquals(card.cardId, restored.cardId)
        assertEquals("Sharpen at 15 degrees", HolderNative.getCardContent(project.projectId, card.cardId))

        val afterRestore = HolderNative.listCardHistory(project.projectId, card.cardId)
        assertEquals(3, afterRestore.entries.size)
        assertEquals("restored", afterRestore.entries.first().kind)
    }

    @Test
    fun cardHistory_pagesByCursor() {
        initialize()
        val project = HolderNative.createProject("History pages")
        val card = HolderNative.createCard(project.projectId, "Résumé", "First version")
        updateCardText(project.projectId, card.cardId, "Résumé", "Second version")

        val history = HolderNative.listCardHistory(project.projectId, card.cardId)
        assertEquals(2, history.entries.size)
        val first = HolderNative.listCardHistory(project.projectId, card.cardId, limit = 1)
        assertEquals(history.entries.first().lastOid, first.entries.single().lastOid)
        assertNotNull(first.nextCursor)
        val second = HolderNative.listCardHistory(project.projectId, card.cardId, first.nextCursor, 1)
        assertEquals(history.entries.last().lastOid, second.entries.single().lastOid)
    }

    @Test
    fun cardHistoryComparison_sinceAVersionAndFromCreation() {
        initialize()
        val project = HolderNative.createProject("History comparisons")
        val card = HolderNative.createCard(project.projectId, "Résumé", "First line\nOld line")
        val createdOid = HolderNative.listCardHistory(project.projectId, card.cardId).entries.single().lastOid
        updateCardText(project.projectId, card.cardId, "Résumé", "First line\nNew café line")
        val updatedOid = HolderNative.listCardHistory(project.projectId, card.cardId).entries.first().lastOid

        val since = HolderNative.compareCardHistory(project.projectId, card.cardId, createdOid, updatedOid)
        assertTrue(since.lines.any { it.origin == "+" && it.oldLine == null && it.text.contains("café") })
        assertTrue(since.lines.any { it.origin == "-" && it.newLine == null && it.text.contains("Old line") })

        val creation = HolderNative.compareCardHistory(project.projectId, card.cardId, null, createdOid)
        assertFalse(creation.from.exists)
        assertEquals("", creation.from.oid)
        assertTrue(creation.to.exists)
    }

    @Test
    fun cardHistoryRestore_returnsTheRestoredCard() {
        initialize()
        val project = HolderNative.createProject("History restore")
        repeat(2) { index ->
            val card = HolderNative.createCard(project.projectId, "Restore $index", "Earlier version")
            val oid = HolderNative.listCardHistory(project.projectId, card.cardId).entries.single().lastOid
            updateCardText(project.projectId, card.cardId, "Restore $index", "Later version")

            val restored = HolderNative.restoreCardHistory(project.projectId, card.cardId, oid)
            assertEquals(card.cardId, restored.cardId)
            assertEquals("Restore $index", restored.title)
            assertNull(restored.deletedAt)
            assertEquals("Earlier version", HolderNative.getCardContent(project.projectId, card.cardId))
        }

        val trashed = HolderNative.createCard(project.projectId, "Trashed history", "Body")
        HolderNative.deleteCard(project.projectId, trashed.cardId)
        val trashOid = HolderNative.listCardHistory(project.projectId, trashed.cardId).entries.first().lastOid
        val restoredTrash = HolderNative.restoreCardHistory(project.projectId, trashed.cardId, trashOid)
        assertNotNull(restoredTrash.deletedAt)
        assertEquals(trashed.cardId, restoredTrash.cardId)
    }

    @Test
    fun resourceListing_respectsProjectScope() {
        initialize()
        val project = HolderNative.createProject("Resources")
        val other = HolderNative.createProject("Other resources")
        fun addResource(projectId: String, name: String, body: String): String {
            val card = HolderNative.createCard(projectId, "Attachment host", "Body")
            val locationId = UUID.randomUUID().toString()
            HolderNative.createLocation(locationId, projectId, "Local", "local_directory", emptyMap(),
                System.currentTimeMillis() / 1000)
            val source = File(dataDir, name).apply { writeText(body) }
            return HolderNative.importAsset(projectId, card.cardId, locationId, source.absolutePath).resourceId
        }
        val firstId = addResource(project.projectId, "café.txt", "first attachment")
        val secondId = addResource(project.projectId, "second.txt", "second attachment")
        addResource(other.projectId, "other.txt", "other attachment")

        val listed = HolderNative.listResources(project.projectId)
        assertEquals(setOf(firstId, secondId), listed.map { it.resourceId }.toSet())
        assertTrue(listed.all { it.projectId == project.projectId && it.assets.single().placements.size == 1 })
        assertEquals(listed, HolderNative.listResources(project.projectId))
        assertEquals(other.projectId, HolderNative.listResources(other.projectId).single().projectId)
    }

    /**
     * Opens Holder on a project holding a real conflict copy pair: androidTest/assets/
     * conflict-copy-extras.zip, made by the Desktop conflict sandbox's copy-extras scenario (a
     * pull that kept both versions). Only sync can make that pair, so it comes as a fixture.
     * The copy, "Reading list (conflicted copy)", has a tag, a link and a milestone the
     * original lacks, and "Weekly review" links to the copy.
     */
    private fun openConflictFixture(): HolderProject {
        // A first open marks the data directory as one core may rebuild a database for.
        initialize()
        HolderNative.close()
        val testAssets = InstrumentationRegistry.getInstrumentation().context.assets
        val projects = dataDir.resolve("projects").apply { mkdirs() }
        java.util.zip.ZipInputStream(testAssets.open("conflict-copy-extras.zip")).use { zip ->
            generateSequence { zip.nextEntry }.forEach { entry ->
                val out = projects.resolve(entry.name)
                if (entry.isDirectory) out.mkdirs() else out.apply { parentFile?.mkdirs() }.outputStream().use { zip.copyTo(it) }
            }
        }
        // Without its database, the next open rebuilds it from the project files, fixture included.
        dataDir.resolve("server").listFiles { f -> f.name.startsWith("holder.db") }?.forEach { it.delete() }
        initialize()
        return HolderNative.listProjects().single { it.name == "Conflict: copy-extras" }
    }

    @Test
    fun conflictReview_keepingAVersion_savesItAndTrashesTheCopyCarryingItsExtras() {
        val project = openConflictFixture()
        val pair = HolderNative.listConflictCopies(project.projectId).single()
        val comparison = HolderNative.compareConflictCopy(project.projectId, pair.copyCardId)

        // Keep the original's own version (the other device's).
        val outcome = HolderNative.keepConflictResult(
            project.projectId, pair.copyCardId, comparison.reviewToken, comparison.original.title, comparison.original.content,
        )

        assertEquals(ConflictKeepOutcome.COPY_IN_TRASH, outcome)
        assertTrue(HolderNative.listConflictCopies(project.projectId).isEmpty())
        assertTrue(HolderNative.listTrashedCards(project.projectId).any { it.cardId == pair.copyCardId })
        // What only the copy had is now on the original: its tags, link and milestone, and the
        // link that pointed at the copy.
        assertTrue("later" in HolderNative.listCardTags(project.projectId, pair.originalCardId))
        val links = HolderNative.listCardLinks(project.projectId, pair.originalCardId)
        assertTrue(links.toString(), links.toString().contains("Library"))
        assertTrue(links.toString(), links.toString().contains("Weekly review"))
        // Through the contract: HolderNative's own listCardMilestones skips date-only milestones.
        val milestones = HolderNative.onContract {
            team.holder.android.contract.Milestones.listCardMilestones(it, project.projectId, pair.originalCardId)
        }
        assertEquals(listOf("Return books"), milestones.map { it.description })
    }

    @Test
    fun conflictReview_keepingBoth_leavesTwoOrdinaryCards() {
        val project = openConflictFixture()
        val pair = HolderNative.listConflictCopies(project.projectId).single()
        val comparison = HolderNative.compareConflictCopy(project.projectId, pair.copyCardId)

        HolderNative.keepBothConflictVersions(project.projectId, pair.copyCardId, comparison.reviewToken, "Reading list")

        assertEquals("Reading list", HolderNative.getCard(project.projectId, pair.copyCardId).title)
        assertNull(HolderNative.getCard(project.projectId, pair.copyCardId).deletedAt)
        assertTrue(HolderNative.listConflictCopies(project.projectId).isEmpty())
    }

    @Test
    fun siblingOrder_onTiedSortKeys_isTheOrderMovesUse() {
        initialize()
        val project = HolderNative.createProject("Tied siblings", "plain")
        // Created in this order, so card IDs ascend; the later one is also more recently updated.
        val zulu = HolderNative.createCard(project.projectId, "Zulu", "# Zulu")
        val alpha = HolderNative.createCard(project.projectId, "alpha", "# alpha")
        // Older or imported data: both on the same sort key. Rewrite the files, then rebuild the
        // database from them, as a device importing such a project would.
        // alpha, the higher card ID, is also the more recently updated, so "newest first" and
        // core's card-ID order disagree about which comes first.
        for ((card, updatedAt) in listOf(zulu to 1_700_000_000L, alpha to 1_800_000_000L)) {
            val file = dataDir.walkTopDown().single { it.name == "${card.cardId}.md" }
            file.writeText(
                file.readText()
                    .replace(Regex("(?m)^sort_key: .*$"), "sort_key: 1")
                    .replace(Regex("(?m)^updated_at: .*$"), "updated_at: $updatedAt"),
            )
        }
        HolderNative.rebuildDatabase(context, dataDir, schemaSql)

        fun shown() = team.holder.android.ui.sortKeyOrderedSiblings(null, HolderNative.listCards(project.projectId))
        val before = shown()
        assertEquals(listOf(1.0, 1.0), before.map { it.sortKey })
        assertTrue(before.single { it.cardId == alpha.cardId }.updatedAt > before.single { it.cardId == zulu.cardId }.updatedAt)
        // Card ID order, as core lists and moves them -- not most recently updated first.
        assertEquals(listOf(zulu.cardId, alpha.cardId), before.map { it.cardId })

        // The card shown second moves left past the one shown before it.
        HolderNative.moveCard(project.projectId, alpha.cardId, CardPlacementIntent.LEFT)
        assertEquals(listOf(alpha.cardId, zulu.cardId), shown().map { it.cardId })
        // ...and back right again: distinct keys now, still in step.
        HolderNative.moveCard(project.projectId, alpha.cardId, CardPlacementIntent.RIGHT)
        assertEquals(listOf(zulu.cardId, alpha.cardId), shown().map { it.cardId })
    }

    @Test
    fun deleteProject_withEnoughDataToSpillSQLitesTemporaryFiles() {
        initialize()
        val project = HolderNative.createProject("Big project", "plain")
        // Enough rows that deleting the project (a cascade through cards, tags, history and the
        // search index) outgrows SQLite's in-memory statement journal and spills it to a file.
        val body = "Line of text for the search index. ".repeat(40)
        repeat(200) { i -> HolderNative.createCard(project.projectId, "Card $i", "Card $i\n\n$body #tag$i") }

        HolderNative.deleteProject(project.projectId)

        assertTrue(HolderNative.listProjects().none { it.projectId == project.projectId })
    }

    /** Opens [dataDir], pinning it first: some tests move to a fresh store partway through. */
    private fun initialize() {
        HolderNative.pinnedDataDir = dataDir
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = schemaSql,
        )
    }
}
