package team.holder.android

import android.accessibilityservice.AccessibilityService
import android.app.DownloadManager
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.pdf.PdfDocument
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.os.Build
import android.os.ParcelFileDescriptor
import android.util.Log
import android.view.WindowManager
import android.view.inspector.WindowInspector
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.material3.Text
import androidx.compose.runtime.remember
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.runtime.setValue
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.platform.ViewRootForTest
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.ComposeTimeoutException
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.click
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.isDisplayed
import androidx.compose.ui.test.isNotSelected
import androidx.compose.ui.test.isSelected
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.pinch
import androidx.compose.ui.test.swipeLeft
import androidx.compose.ui.test.swipeRight
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.google.mlkit.common.MlKitException
import java.io.File
import java.util.UUID
import java.util.concurrent.ConcurrentLinkedQueue
import java.util.concurrent.atomic.AtomicInteger
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeoutOrNull
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeFalse
import team.holder.android.language.GOOGLE_TRANSLATION_DISCLAIMER
import team.holder.android.language.LanguageModelState
import team.holder.android.language.ML_KIT_TRANSLATION
import team.holder.android.language.PrimaryLanguage
import team.holder.android.language.TRANSLATED_BY_GOOGLE
import team.holder.android.language.TRANSLATE_WITH_GOOGLE
import team.holder.android.language.TranslationModels
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.AutomaticExtraction
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.ExtractionProvenance
import team.holder.android.contract.ExtractionSource
import team.holder.android.contract.DocumentRevision
import team.holder.android.contract.Extractions
import team.holder.android.contract.History
import team.holder.android.contract.Maintenance
import team.holder.android.contract.NewProject
import team.holder.android.contract.NewProjectPrivacyMode
import team.holder.android.contract.NewResource
import team.holder.android.contract.NewTranslation
import team.holder.android.contract.Projects
import team.holder.android.contract.RebuildRequest
import team.holder.android.contract.Resources
import team.holder.android.contract.Runtime
import team.holder.android.contract.TranslationPage
import team.holder.android.contract.TranslationProvenance
import team.holder.android.resource.PdfDocumentSession
import team.holder.android.resource.AttachmentTranslationNeeds
import team.holder.android.resource.PdfRendererDisconnectedException
import team.holder.android.resource.indexAttachment
import team.holder.android.resource.recognizeImageAttachment
import team.holder.android.ui.screens.OnDeviceMlKitPrompt
import team.holder.android.ui.markdown.HolderMarkdownViewer
import team.holder.android.ui.screens.CardEditScreen
import team.holder.android.ui.screens.PDF_VIEWER_TITLE_TAG
import team.holder.android.ui.screens.PdfAttachmentViewer
import team.holder.android.ui.screens.PrivacySettingsScreen
import team.holder.android.ui.screens.ResourcesScreen
import team.holder.android.ui.screens.editWithAttachmentText

/**
 * Non-image resources need a real imported Asset to render against -- HolderMarkdownViewer's
 * dispatch (ResourceAttachment/rememberResourceAttachmentKind) reads the Asset's actual
 * media_type back from holder-core, not from which markdown syntax referenced it, so this
 * can't be exercised with a fake/unresolvable id the way
 * ComposeUiTest.markdownViewer_resourceImageReference_fallsBackToAnErrorRatherThanCrashing
 * does. Imports directly via HolderNative.importAsset against the built-in "local_directory"
 * provider (no Drive/network involved) rather than going through the photo picker, which is
 * image-only and irrelevant to what's being tested here.
 */
@RunWith(AndroidJUnit4::class)
class ResourceAttachmentViewerTest {
    @get:Rule
    val composeRule = holderAndroidComposeRule<ComponentActivity>()

    // rememberResourceAttachmentKind resolves asynchronously (a real HolderNative.getResource
    // JNI round trip inside a LaunchedEffect, starting from ResourceAttachmentKind.Loading) --
    // asserting right after setContent was a race that happened to win often enough on a fast
    // emulator to go unnoticed. Matches ComposeUiTest's own budget for this class of wait.
    private val backgroundWorkTimeoutMs = 15_000L

    private lateinit var context: android.content.Context
    private lateinit var dataDir: File
    private var originalPrivacy: Boolean? = null

    @Before
    fun setUp() {
        context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = context.cacheDir.resolve("holder-resource-viewer-test-${UUID.randomUUID()}")
        check(dataDir.mkdirs()) { "Could not create test data directory: $dataDir" }
        openStore(dataDir)
        runBlocking {
            originalPrivacy = OnDeviceMlKit.allowed(context).first()
            OnDeviceMlKit.setAllowed(context, true)
        }
    }

    private fun openStore(directory: File) {
        HolderNative.close()
        pinTestStore(directory)
        HolderNative.initialize(
            context = context,
            dataDir = directory,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
    }

    @After
    fun tearDown() {
        runBlocking { OnDeviceMlKit.setAllowed(context, originalPrivacy) }
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    private fun createImageCard(original: String): Pair<HolderCard, String> {
        val project = HolderNative.createProject("Image OCR", "encrypted_git")
        val card = HolderNative.createCard(project.projectId, "Notes", original)
        val locationId = UUID.randomUUID().toString()
        HolderNative.createLocation(
            locationId, project.projectId, "Local", "local_directory", emptyMap(),
            System.currentTimeMillis() / 1000,
        )
        val sourceFile = File(dataDir, "notice.png")
        val bitmap = Bitmap.createBitmap(960, 280, Bitmap.Config.ARGB_8888)
        try {
            Canvas(bitmap).apply {
                drawColor(Color.WHITE)
                drawText("Meeting notes", 64f, 140f, Paint(Paint.ANTI_ALIAS_FLAG).apply {
                    color = Color.BLACK
                    textSize = 64f
                })
            }
            sourceFile.outputStream().use { check(bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)) }
        } finally {
            bitmap.recycle()
        }
        val image = HolderNative.importAsset(project.projectId, card.cardId, locationId, sourceFile.absolutePath)
        return card to image.resourceId
    }

    @Test
    fun firstAttachment_waitsForChoiceAndIndexesWithoutEditingTheCard() {
        val (card, resource) = createImageCard("Original")
        val asset = HolderNative.getResource(card.projectId, resource).assets.single()
        val image = File(dataDir, "notice.png")
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        composeRule.setContent { OnDeviceMlKitPrompt() }
        composeRule.onNodeWithText("Recommended").assertDoesNotExist()
        runBlocking {
            OnDeviceMlKit.requestChoice(context)
            indexAttachment(context, card.projectId, asset, image)
            assertEquals(null, HolderNative.readAttachmentExtraction(card.projectId, asset))
            assertTrue(runCatching { recognizeImageAttachment(context, card.projectId, resource) }.isFailure)
        }
        awaitText("Recommended")
        composeRule.onNodeWithText("Recommended").assertIsSelected()
        composeRule.onNodeWithText("Continue").performClick()
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            runBlocking { OnDeviceMlKit.allowed(context).first() == true }
        }
        runBlocking { indexAttachment(context, card.projectId, asset, image) }
        val result = HolderNative.searchCards(card.projectId, "meeting", includeAttachments = true)
        assertEquals(card.cardId, result.single().cardId)
        assertTrue(result.single().snippet.contains("Meeting", ignoreCase = true))
        assertEquals("Original", HolderNative.getCardContent(card.projectId, card.cardId))
        assertTrue(HolderNative.searchCards(card.projectId, "meeting").isEmpty())
        val saved = HolderNative.readAttachmentExtraction(card.projectId, asset)
        assertEquals("image_ocr", saved?.provenance?.operation)
        runBlocking {
            OnDeviceMlKit.setAllowed(context, false)
            OnDeviceMlKit.requestChoice(context)
            assertTrue(!OnDeviceMlKit.choicePending(context).first())
            indexAttachment(context, card.projectId, asset, image)
        }
        assertEquals(saved, HolderNative.readAttachmentExtraction(card.projectId, asset))
        assertEquals(card.cardId, HolderNative.searchCards(card.projectId, "meeting", includeAttachments = true).single().cardId)
    }

    @Test
    fun privacySettings_asksTheChoiceWhenUnsetAndSavingEndsThePrompt() {
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        composeRule.setContent { PrivacySettingsScreen(onBack = {}) }
        awaitText("Save")
        composeRule.onNodeWithText("Recommended").assertIsSelected()
        composeRule.onNodeWithText("Strict Privacy").assertIsNotSelected().performClick()
        composeRule.onNodeWithText("Save").performClick()
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            runBlocking { OnDeviceMlKit.allowed(context).first() == false }
        }
        // Once saved, the screen switches to the normal options and no feature asks again.
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText("Save").fetchSemanticsNodes().isEmpty()
        }
        composeRule.onNodeWithText("Strict Privacy").assertIsSelected()
        runBlocking {
            OnDeviceMlKit.requestChoice(context)
            assertTrue(!OnDeviceMlKit.choicePending(context).first())
        }
    }

    @Test
    fun extractText_beforeTheChoice_survivesRotationAndRunsOnceAllowed() {
        val (card, _) = createImageCard("# Notes")
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        val restoration = StateRestorationTester(composeRule)
        restoration.setContent {
            ResourcesScreen(card.projectId, card.cardId, card.title, Unit, onBack = {}, onInsertText = {})
        }
        awaitText("Extract text")
        composeRule.onNodeWithText("Extract text").performClick()
        composeRule.waitUntil(backgroundWorkTimeoutMs) { runBlocking { OnDeviceMlKit.choicePending(context).first() } }
        restoration.emulateSavedInstanceStateRestore()
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        awaitText("Meeting notes")
    }

    @Test
    fun strictPrivacyChoice_hidesAndBlocksImageRecognitionUntilDisabled() {
        val (card, resourceId) = createImageCard("# Notes")
        var settings by mutableStateOf(true)
        composeRule.setContent {
            if (settings) {
                PrivacySettingsScreen(onBack = { settings = false })
            } else {
                ResourcesScreen(card.projectId, card.cardId, card.title, Unit, onBack = {}, onInsertText = {})
            }
        }
        val toggle = hasText("Strict Privacy")
        awaitText("Strict Privacy")
        composeRule.onNode(toggle).assertIsNotSelected().performClick()
        composeRule.waitUntil(backgroundWorkTimeoutMs) { composeRule.onNode(toggle and isSelected()).isDisplayed() }
        composeRule.onNodeWithContentDescription("Back").performClick()
        awaitText("Remove")
        composeRule.onNodeWithText("Extract text").assertDoesNotExist()
        val failure = runCatching { runBlocking { recognizeImageAttachment(context, card.projectId, resourceId) } }
            .exceptionOrNull()
        assertEquals("Strict Privacy Mode turns off on-device features.", failure?.message)
        composeRule.runOnIdle { settings = true }
        awaitText("Strict Privacy")
        composeRule.onNode(toggle).assertIsSelected()
        composeRule.onNodeWithText("Recommended").performClick()
        composeRule.waitUntil(backgroundWorkTimeoutMs) { composeRule.onNode(toggle and isNotSelected()).isDisplayed() }
        composeRule.onNodeWithContentDescription("Back").performClick()
        // Manual ML Kit initialization must also work for subsequent requests.
        repeat(2) {
            awaitText("Extract text")
            composeRule.onNodeWithText("Extract text").performClick()
            awaitText("Meeting notes")
            composeRule.onNodeWithText("Meeting notes").performTextReplacement("Discard this edit")
            composeRule.onNodeWithText("Cancel").performClick()
        }
        assertEquals("# Notes", HolderNative.getCardContent(card.projectId, card.cardId))
    }

    @Test
    fun resources_preservesEncryptedImageCorrectionsAcrossRecreationAndInsertsOnce() {
        val original = "# Notes\n\nExisting text"
        val (card, _) = createImageCard(original)

        val scenario = composeRule.activityRule.scenario
        var cardLoaded by mutableStateOf(false)
        fun showScreens() {
            scenario.onActivity { activity ->
                activity.setContent {
                    val nav = rememberNavController()
                    NavHost(nav, startDestination = "resources") {
                        composable("resources") {
                            ResourcesScreen(card.projectId, card.cardId, card.title, Unit, onBack = {}) { text ->
                                nav.editWithAttachmentText(card.projectId, card.cardId, text)
                            }
                        }
                        composable("projects/{projectId}/cards/{cardId}/edit") {
                            if (!cardLoaded) {
                                Text("Loading card")
                            } else {
                                CardEditScreen(
                                    screenTitle = "Edit card",
                                    initialTitle = card.title,
                                    initialContent = original,
                                    projectId = card.projectId,
                                    cardId = card.cardId,
                                    initialRevision = remember { HolderNative.getStoredCard(card.projectId, card.cardId).revision },
                                    onDone = {},
                                )
                            }
                        }
                    }
                }
            }
        }
        showScreens()
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText("Extract text").fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("Extract text").performClick()
        composeRule.waitUntil(30_000) {
            composeRule.onAllNodesWithText("Meeting notes").fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("Meeting notes").performTextReplacement("Reviewed meeting notes")
        composeRule.onNodeWithText("Identify language").performClick()
        awaitText("English")
        composeRule.waitForIdle()
        scenario.recreate()
        showScreens()
        awaitText("Reviewed meeting notes")
        assertEquals(original, HolderNative.getCardContent(card.projectId, card.cardId))
        composeRule.onNodeWithText("Add to card").performClick()
        composeRule.onNodeWithText("Loading card").assertIsDisplayed()
        scenario.recreate()
        showScreens()
        composeRule.onNodeWithText("Loading card").assertIsDisplayed()
        composeRule.runOnIdle { cardLoaded = true }
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText("Reviewed meeting notes", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
        scenario.recreate()
        showScreens()
        val body = composeRule.onNodeWithText("Reviewed meeting notes", substring = true)
            .fetchSemanticsNode().config[SemanticsProperties.EditableText].text
        assertEquals("Existing text\n\nReviewed meeting notes", body.removePrefix("# Notes\n\n").trimEnd())
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            HolderNative.getCardContent(card.projectId, card.cardId).trimEnd() ==
                "$original\n\nReviewed meeting notes"
        }
    }

    @Test
    fun markdownViewer_nonImageResource_showsAnOpenExternallyRowNotAnImageDecodeFailure() {
        val project = HolderNative.createProject("Resource viewer test")
        val card = HolderNative.createCard(project.projectId, "Notes", "# Notes\n\nBody")

        val locationId = UUID.randomUUID().toString()
        HolderNative.createLocation(
            locationId = locationId,
            projectId = project.projectId,
            name = "Local",
            provider = "local_directory",
            configuration = emptyMap(),
            now = System.currentTimeMillis() / 1000,
        )

        val sourceFile = File(dataDir, "notes.txt").apply { writeText("plain text content") }
        val result = HolderNative.importAsset(project.projectId, card.cardId, locationId, sourceFile.absolutePath)

        composeRule.setContent {
            HolderMarkdownViewer(
                markdown = "[notes.txt](holder://resource/${result.resourceId})",
                projectId = project.projectId,
                cardId = card.cardId,
                onNavigateToCard = { _, _ -> },
                onNavigateToTag = {},
                onCardCreated = { _, _, _ -> },
            )
        }

        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText("notes.txt").fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("notes.txt").assertIsDisplayed()
    }

    @Test
    fun pdfIndex_usesIsolatedRendererAndKeepsPagesInOrder() {
        val fixture = createPdfWithSavedText(saveText = false)
        val file = dataDir.resolve("sample.pdf")
        runBlocking {
            OnDeviceMlKit.setAllowed(context, false)
            indexAttachment(context, fixture.projectId, fixture.asset, file)
            if (!team.holder.android.resource.supportsEmbeddedPdfText()) {
                assertEquals(null, HolderNative.readAttachmentExtraction(fixture.projectId, fixture.asset))
                OnDeviceMlKit.setAllowed(context, true)
                indexAttachment(context, fixture.projectId, fixture.asset, file)
            }
        }
        val saved = checkNotNull(HolderNative.readAttachmentExtraction(fixture.projectId, fixture.asset))
        assertEquals(listOf(1, 2), saved.pages.map { it.pageNumber })
        assertTrue(saved.pages.first().text.contains("Page 1"))
        assertTrue(saved.pages.last().text.contains("Page 2"))
        assertEquals(fixture.cardId, HolderNative.searchCards(fixture.projectId, "Page", includeAttachments = true).single().cardId)
    }

    @Test
    fun pdfIndex_completesDeferredPagesWithoutChangingSavedText() {
        val fixture = createPdfWithSavedText(saveText = false)
        val source = ExtractionSource(
            fixture.asset.resourceId, fixture.asset.assetId, fixture.asset.plaintextSha256,
        )
        HolderNative.saveAutomaticExtraction(
            fixture.projectId,
            AutomaticExtraction(
                source,
                ExtractionProvenance("pdf_embedded_text", "fixture", "1", "reading_order"),
                listOf(ExtractionPage(1, "Already saved"), ExtractionPage(2, "")),
                deferBlankPdfPages = true,
            ),
        )
        // The fixture has printable text on both pages. Force the completion path to
        // use OCR on page two and verify that it leaves the saved first page alone.
        runBlocking {
            OnDeviceMlKit.setAllowed(context, true)
            indexAttachment(context, fixture.projectId, fixture.asset, dataDir.resolve("sample.pdf"))
        }
        val saved = checkNotNull(HolderNative.readAttachmentExtraction(fixture.projectId, fixture.asset))
        assertEquals("Already saved", saved.pages[0].text)
        assertTrue(saved.pages[1].text.contains("Page 2"))
        assertEquals(null, HolderNative.deferredPdfOcr(fixture.projectId, source).revision)
    }

    @Test
    fun cardPdf_opensUncachedOriginalAndKeepsPageAcrossSavedViews() {
        val fixture = createPdfWithSavedText()
        openPdf(fixture)
        awaitPdfPage(1)
        awaitText("PDF")
        // The header titles the PDF from its saved text, not its file name.
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onNode(hasTestTag(PDF_VIEWER_TITLE_TAG) and hasText("First extracted page")).isDisplayed()
        }
        val title = composeRule.onNodeWithTag(PDF_VIEWER_TITLE_TAG)
        val titleCenter = title.fetchSemanticsNode().boundsInRoot.center.y
        val menuCenter = composeRule.onNodeWithText("PDF").fetchSemanticsNode().boundsInRoot.center.y
        val closeCenter = composeRule.onNodeWithText("Close").fetchSemanticsNode().boundsInRoot.center.y
        assertEquals(titleCenter, menuCenter, 1f)
        assertEquals(titleCenter, closeCenter, 1f)

        composeRule.onNodeWithText("Next").performClick()
        awaitPdfPage(2)
        selectPdfView("PDF", "Extracted text")
        awaitText("Second extracted page")
        awaitText("Page 2 of 2")
        composeRule.onNodeWithText("Page 2 of 2").assertIsDisplayed()
        selectPdfView("Extracted text", "fr")
        awaitText("Deuxième page")
        awaitText("Page 2 of 2")
        composeRule.onNodeWithText("Page 2 of 2").assertIsDisplayed()
    }

    @Test
    fun cardPdf_bottomControlsAndFullScreenKeepTheCurrentPage() {
        openPdf(createPdfWithSavedText())
        awaitPdfPage(1)
        val first = composeRule.onNodeWithContentDescription("PDF page 1")
        val normalBounds = first.fetchSemanticsNode().boundsInRoot
        val pageCounter = composeRule.onNodeWithText("Page 1 of 2")
        assertTrue(pageCounter.fetchSemanticsNode().boundsInRoot.center.y > normalBounds.bottom)

        composeRule.onNodeWithContentDescription("Full screen").performClick()
        val exit = composeRule.onNodeWithContentDescription("Exit full screen")
        exit.assertIsDisplayed()
        assertTrue(first.fetchSemanticsNode().boundsInRoot.height > normalBounds.height)
        pageCounter.assertDoesNotExist()
        composeRule.onNodeWithText("Close").assertDoesNotExist()
        first.performTouchInput { swipeLeft() }
        awaitPdfPage(2)

        exit.performClick()
        awaitText("Page 2 of 2")
        composeRule.onNodeWithContentDescription("Full screen").performClick()
        exit.assertIsDisplayed()
        pressSystemBack("leave full screen") { composeRule.onNodeWithText("Page 2 of 2").isDisplayed() }
        composeRule.onNodeWithText("Close").assertIsDisplayed()
        exit.assertDoesNotExist()

        pressSystemBack("close the viewer") { composeRule.onAllNodes(isDialog()).fetchSemanticsNodes().isEmpty() }
    }

    @Test
    fun cardPdf_swipesBetweenPagesAndPansOnlyWhileZoomedIn() {
        openPdf(createPdfWithSavedText())
        awaitPdfPage(1)
        val first = composeRule.onNodeWithContentDescription("PDF page 1")
        first.performTouchInput { swipeRight() }
        first.assertIsDisplayed()
        first.performTouchInput { swipeLeft() }

        awaitPdfPage(2)
        val second = composeRule.onNodeWithContentDescription("PDF page 2")
        second.performTouchInput { swipeLeft() }
        second.assertIsDisplayed()
        second.performTouchInput { click() }
        second.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Zoomed in"))
        second.performTouchInput { swipeRight() }
        second.assertIsDisplayed()
        second.performClick()
        second.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Fit to screen"))

        second.performTouchInput { swipeRight() }
        awaitPdfPage(1)
        first.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Fit to screen"))

        first.performTouchInput { click() }
        composeRule.onNodeWithText("Next").performClick()
        awaitPdfPage(2)
        second.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Fit to screen"))
    }

    @Test
    fun cardPdf_showsTheNeighborWhileDraggingAndSettlesBackAfterAShortSwipe() {
        openPdf(createPdfWithSavedText())
        awaitPdfPage(1)
        val first = composeRule.onNodeWithContentDescription("PDF page 1")
        val second = composeRule.onNodeWithContentDescription("PDF page 2")

        first.performTouchInput {
            down(center)
            moveTo(Offset(width * 0.24f, center.y), delayMillis = 300)
        }
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { second.isDisplayed() }
        first.assertIsDisplayed()
        first.performTouchInput {
            advanceEventTime(300)
            up()
        }
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { !second.isDisplayed() }
        composeRule.onNodeWithText("Page 1 of 2").assertIsDisplayed()

        first.performTouchInput { swipeLeft() }
        awaitPdfPage(2)
        awaitText("Page 2 of 2")
    }

    @Test
    fun cardPdf_snapsANearlyFittedPinchBeforeSwipingToTheNextPage() {
        openPdf(createPdfWithSavedText())
        awaitPdfPage(1)
        val first = composeRule.onNodeWithContentDescription("PDF page 1")
        first.performTouchInput {
            val near = Offset(width * 0.12f, 0f)
            val far = Offset(width * 0.28f, 0f)
            pinch(center - near, center - far, center + near, center + far)
        }
        first.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Zoomed in"))

        first.performTouchInput {
            val far = Offset(width * 0.3f, 0f)
            // The first pinch reached 0.28 / 0.12. This ends at about 1.02×.
            val near = Offset(width * 0.131f, 0f)
            down(0, center - far)
            down(1, center + far)
            updatePointerTo(0, center - near)
            updatePointerTo(1, center + near)
            move()
            up(1)
            // The remaining finger still belongs to the pinch until it lifts.
            moveTo(0, Offset(width * 0.06f, center.y))
            up(0)
        }
        first.assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Fit to screen"))
        first.performTouchInput { swipeLeft() }
        awaitPdfPage(2)
    }

    @Test
    fun cardPdf_readsSavedTextAndTranslationWhenAssetBytesAreMissing() {
        val receiver = dataDir.resolve("receiver")
        val fixture = createPdfWithSavedText(receiver)
        openStore(receiver)
        HolderNative.updateProjectGitRemote(fixture.projectId, dataDir.resolve("projects/pdf-test").absolutePath)
        val pull = HolderNative.pullGit(fixture.projectId)
        check(pull.status == "succeeded") { "Could not pull saved PDF text: ${pull.errorMessage}" }

        openPdf(fixture)
        awaitText("PDF file is unavailable")
        selectPdfView("PDF", "Extracted text")
        // The header shows the same line, as the PDF's title.
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onNode(hasText("First extracted page") and !hasTestTag(PDF_VIEWER_TITLE_TAG)).isDisplayed()
        }
        selectPdfView("Extracted text", "fr")
        awaitText("Première page")
        composeRule.onNodeWithText("Next").performClick()
        awaitText("Deuxième page")
    }

    @Test
    fun cardPdf_retriesAFailedPrefetchWhenItsPageBecomesActive() {
        val pageTwoAttempts = AtomicInteger()
        openPdfWithRenderer { session, number ->
            if (number == 2 && pageTwoAttempts.incrementAndGet() == 1) error("Transient prefetch failure")
            session.render(number)
        }
        awaitPdfPage(1)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { pageTwoAttempts.get() == 1 }
        composeRule.onNodeWithContentDescription("PDF page 1").performTouchInput { swipeLeft() }

        awaitText("Page 2 of 2")
        awaitPdfPage(2)
        assertEquals(2, pageTwoAttempts.get())
    }

    @Test
    fun cardPdf_retriesAnInFlightPrefetchAndOffersRetryIfTheActiveRenderFails() {
        val pageTwoAttempts = AtomicInteger()
        val finishPrefetch = CompletableDeferred<Unit>()
        openPdfWithRenderer { session, number ->
            if (number == 2) {
                when (pageTwoAttempts.incrementAndGet()) {
                    1 -> {
                        finishPrefetch.await()
                        error("Prefetch failed as the page became active")
                    }
                    2 -> error("Active render failed")
                }
            }
            session.render(number)
        }
        awaitPdfPage(1)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { pageTwoAttempts.get() == 1 }
        composeRule.onNodeWithContentDescription("PDF page 1").performTouchInput { swipeLeft() }
        awaitText("Page 2 of 2")
        finishPrefetch.complete(Unit)

        awaitText("Couldn't render PDF page")
        assertEquals(2, pageTwoAttempts.get())
        composeRule.onNodeWithText("Retry").performClick()
        awaitPdfPage(2)
        assertEquals(3, pageTwoAttempts.get())
    }

    @Test
    fun cardPdf_reopensDisconnectedRendererAtTheCurrentPage() {
        val renders = ConcurrentLinkedQueue<Pair<PdfDocumentSession, Int>>()
        openPdfWithRenderer { session, number ->
            renders.add(session to number)
            session.render(number)
        }
        awaitPdfPage(1)
        composeRule.onNodeWithText("Next").performClick()
        awaitText("Page 2 of 2")
        awaitPdfPage(2)

        val oldSession = renders.first().first
        composeRule.runOnIdle {
            oldSession.markDisconnected(PdfRendererDisconnectedException())
        }
        awaitText("PDF renderer disconnected")
        composeRule.onNodeWithContentDescription("PDF page 2").assertDoesNotExist()
        selectPdfView("PDF", "Extracted text")
        awaitText("Second extracted page")
        selectPdfView("Extracted text", "PDF")
        awaitText("PDF renderer disconnected")

        composeRule.onNodeWithText("Retry").performClick()
        awaitPdfPage(2)
        awaitText("Page 2 of 2")
        assertEquals(2, renders.first { (session, _) -> session !== oldSession }.second)
    }

    private fun openPdfWithRenderer(render: suspend (PdfDocumentSession, Int) -> Bitmap) {
        val fixture = createPdfWithSavedText()
        composeRule.setContent {
            PdfAttachmentViewer(
                fixture.projectId, fixture.asset, "sample.pdf",
                renderPage = render,
                onDismiss = {},
            )
        }
    }

    @Test
    fun cardPdf_showsTranslationPinnedToAnOversizedDeletedExtraction() {
        openPdf(createPdfWithSavedText(oversizedFrozenSource = true))
        awaitPdfPage(1)
        selectPdfView("PDF", "fr")
        awaitText("Première page")
        composeRule.onNodeWithText("Next").performClick()
        awaitText("Deuxième page")
    }

    private data class PdfFixture(val projectId: String, val cardId: String, val asset: HolderAsset)

    @Test
    fun resourcesPdf_showsPendingLanguageAndOpensCurrentPrimaryTranslation() {
        val originalLanguage = runBlocking { PrimaryLanguage.get(context) }
        runBlocking { HolderSettings.setPrimaryLanguageTag(context, "en") }
        val fixture = createPdfWithSavedText()
        val extraction = HolderNative.readAttachmentExtraction(fixture.projectId, fixture.asset)!!
        try {
            composeRule.setContent {
                ResourcesScreen(fixture.projectId, fixture.cardId, "Notes", Unit, onBack = {}, onInsertText = {})
            }
            awaitText("First extracted page")
            awaitText("sample.pdf · 2 pages")
            AttachmentTranslationNeeds.record(context, fixture.projectId, extraction.extractionId, listOf("sw"))
            // Identified while Resources is open: asked once, then left to the row.
            awaitText("Download Swahili?")
            awaitText("Holder needs Swahili to translate this document (about 30 MB).")
            composeRule.onNodeWithText("Not now").performClick()
            awaitText("Download Swahili (about 30 MB)")
            composeRule.onNodeWithText("Download Swahili?").assertDoesNotExist()

            HolderNative.createTranslation(
                fixture.projectId,
                NewTranslation(
                    source = HolderNative.pinExtraction(fixture.projectId, extraction.extractionId).source,
                    targetLanguage = "en",
                    pages = listOf(TranslationPage(1, "Current English title"), TranslationPage(2, "English page two")),
                    provenance = TranslationProvenance("desktop test translator", "1", sourceLanguage = "fr"),
                ),
            )
            awaitText("Current English title (First extracted page)")
            composeRule.onNodeWithText("Download Swahili (about 30 MB)").assertDoesNotExist()
            composeRule.onNodeWithText("Current English title (First extracted page)").performClick()
            val dialog = hasAnyAncestor(isDialog())
            val header = hasTestTag(PDF_VIEWER_TITLE_TAG)
            composeRule.waitUntil(backgroundWorkTimeoutMs) {
                composeRule.onNode(hasText("Current English title") and dialog and !header).isDisplayed()
            }
            composeRule.onNode(header and hasText("Current English title")).assertIsDisplayed()
            composeRule.onNode(hasText("English") and dialog).assertIsSelected()
            composeRule.onNode(hasText("Text") and dialog).performClick()
            composeRule.waitUntil(backgroundWorkTimeoutMs) {
                composeRule.onNode(hasText("First extracted page") and dialog).isDisplayed()
            }
            composeRule.onNode(hasText("Original") and dialog).performClick()
            awaitPdfPage(1)
        } finally {
            AttachmentTranslationNeeds.clear(context, fixture.projectId, extraction.extractionId)
            runBlocking { HolderSettings.setPrimaryLanguageTag(context, originalLanguage) }
        }
    }

    @Test
    fun cardPdf_translatesFrenchTextWithGoogleAndSavesItAgainstThePinnedText() {
        awaitFrenchTranslationModel()
        val fixture = createPdfWithSavedText(
            pages = listOf(
                "Nous avons acheté des pommes et du fromage au marché ce matin.",
                "La bibliothèque ouvre lundi.",
            ),
        )
        openPdf(fixture)
        awaitText("PDF")
        composeRule.onNode(hasContentDescription("More options") and hasAnyAncestor(isDialog())).performClick()
        awaitText(TRANSLATE_WITH_GOOGLE)
        composeRule.onNodeWithText(TRANSLATE_WITH_GOOGLE).performClick()
        // Language identification suggests French; English is the default target.
        awaitText("French")
        composeRule.onNodeWithText("English").assertIsDisplayed()
        composeRule.onNodeWithText("Translate").performClick()
        composeRule.waitUntil(60_000) {
            composeRule.onAllNodesWithText("apples", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithContentDescription(TRANSLATED_BY_GOOGLE).assertIsDisplayed()
        composeRule.onNodeWithText("Save").performClick()

        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            HolderNative.readPdfTranslations(fixture.projectId, fixture.asset).any { it.targetLanguage == "en" }
        }
        val saved = HolderNative.readPdfTranslations(fixture.projectId, fixture.asset).single { it.targetLanguage == "en" }
        assertEquals(listOf(1, 2), saved.pages.map { it.sourcePageNumber })
        assertTrue(saved.pages[1].text.contains("library", ignoreCase = true))
        assertEquals(ML_KIT_TRANSLATION.processor, saved.provenance.processor)
        assertEquals("fr", saved.provenance.sourceLanguage)
        val extraction = HolderNative.readAttachmentExtraction(fixture.projectId, fixture.asset)!!
        assertEquals(HolderNative.pinExtraction(fixture.projectId, extraction.extractionId).source, saved.source)
        // The viewer switches to the new translation and labels it.
        awaitText("English")
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onNodeWithContentDescription(TRANSLATED_BY_GOOGLE).isDisplayed()
        }
        composeRule.waitUntil(backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText("apples", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
        // The badge stays beside the text in full screen, and opens Google's disclaimer.
        composeRule.onNodeWithContentDescription("Full screen").performClick()
        composeRule.onNodeWithContentDescription("Exit full screen").assertIsDisplayed()
        composeRule.onNodeWithContentDescription(TRANSLATED_BY_GOOGLE).assertIsDisplayed().performClick()
        awaitText(GOOGLE_TRANSLATION_DISCLAIMER)
    }

    private fun awaitFrenchTranslationModel() = runBlocking {
        val connectivity = context.getSystemService(ConnectivityManager::class.java)
        var stage = "checking installed models"
        val ready = withTimeoutOrNull(180_000L) {
            try {
                TranslationModels.refresh(context)
            } catch (error: MlKitException) {
                throw AssertionError("ML Kit model lookup failed with code ${error.errorCode} (#912)", error)
            }
            if ("fr" in TranslationModels.downloaded.value.orEmpty()) return@withTimeoutOrNull true

            stage = "waiting for a validated network before requesting the French model"
            awaitValidatedNetwork(connectivity)
            stage = "waiting for the French model"
            val firstFailure = downloadFrenchTranslationModel()
            val failure = if (firstFailure?.isTransientDownloadFailure == true) {
                val diagnostic = firstFailure.downloadDiagnostic()
                Log.w("HolderAndroidTest", "French model download failed ($diagnostic, #912). Retrying once.")
                stage = "waiting for a validated network to retry after $diagnostic"
                delay(1_000)
                awaitValidatedNetwork(connectivity)
                stage = "retrying the French model after $diagnostic"
                downloadFrenchTranslationModel()
            } else {
                firstFailure
            }
            if (failure != null) {
                throw AssertionError("French model download failed (${failure.downloadDiagnostic()}, #912).")
            }
            true
        }
        if (ready != true) {
            // Without a network there's nothing to test. A failed download still fails, as does a phone.
            assumeFalse(
                "The emulator stayed offline after its networks were restarted (#912)",
                onEmulator && connectivity.activeNetwork == null,
            )
            val state = TranslationModels.changes.value["fr"] ?: LanguageModelState.NotDownloaded
            val downloads = context.getSystemService(DownloadManager::class.java)
                ?.query(DownloadManager.Query())?.use { cursor ->
                    val status = cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS)
                    val reason = cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_REASON)
                    val downloaded = cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_BYTES_DOWNLOADED_SO_FAR)
                    val total = cursor.getColumnIndexOrThrow(DownloadManager.COLUMN_TOTAL_SIZE_BYTES)
                    buildList {
                        while (cursor.moveToNext()) {
                            add(
                                "status=${cursor.getInt(status)}, reason=${cursor.getInt(reason)}, " +
                                    "downloadedBytes=${cursor.getLong(downloaded)}, totalBytes=${cursor.getLong(total)}",
                            )
                        }
                    }
                }.orEmpty()
            throw AssertionError(
                "Timed out after 180 s $stage (#912). French model state: $state. " +
                    "Default network: ${defaultNetworkDiagnostic(connectivity)}. DownloadManager queue: $downloads",
            )
        }
    }

    private suspend fun awaitValidatedNetwork(connectivity: ConnectivityManager) {
        var offlineSeconds = 0
        while (true) {
            val network = connectivity.activeNetwork
            val capabilities = network?.let(connectivity::getNetworkCapabilities)
            if (capabilities?.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED) == true) return
            if (network == null) offlineSeconds++ else offlineSeconds = 0
            // Sometimes an emulator starts with neither Wi-Fi nor mobile data. Android gives up on the
            // Wi-Fi after three goes of about 35 seconds, so the emulator would stay offline (#912).
            if (onEmulator && offlineSeconds % 45 == 5) restartNetworks()
            delay(1_000)
        }
    }

    // Never on somebody's phone.
    private val onEmulator = Build.HARDWARE in setOf("ranchu", "goldfish")

    private suspend fun restartNetworks() {
        Log.w("HolderAndroidTest", "The emulator is offline, so its networks are being restarted (#912).")
        shell("cmd connectivity airplane-mode enable")
        delay(2_000)
        shell("cmd connectivity airplane-mode disable")
    }

    private fun shell(command: String) {
        val output = InstrumentationRegistry.getInstrumentation().uiAutomation.executeShellCommand(command)
        ParcelFileDescriptor.AutoCloseInputStream(output).use { it.readBytes() }
    }

    private fun defaultNetworkDiagnostic(connectivity: ConnectivityManager): String {
        val network = connectivity.activeNetwork ?: return "no active network"
        val capabilities = connectivity.getNetworkCapabilities(network) ?: return "capabilities unavailable for $network"
        val transports = buildList {
            if (capabilities.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) add("Wi-Fi")
            if (capabilities.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR)) add("cellular")
            if (capabilities.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) add("Ethernet")
            if (capabilities.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) add("VPN")
        }
        val internet = capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
        val validated = capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED)
        return "$network (transports=$transports, internet=$internet, validated=$validated)"
    }

    private fun LanguageModelState.Failed.downloadDiagnostic(): String {
        val code = mlKitErrorCode?.let { "ML Kit code $it" } ?: "no ML Kit code reported"
        return "$code: ${mlKitErrorDetail ?: message}"
    }

    private suspend fun downloadFrenchTranslationModel(): LanguageModelState.Failed? {
        TranslationModels.download(context, "fr", allowMeteredNetwork = true)
        return combine(TranslationModels.downloaded, TranslationModels.changes) { installed, changes ->
            if ("fr" in installed.orEmpty()) LanguageModelState.Downloaded else changes["fr"]
        }.first { it == LanguageModelState.Downloaded || it is LanguageModelState.Failed } as? LanguageModelState.Failed
    }

    private fun createPdfWithSavedText(
        receiver: File? = null,
        oversizedFrozenSource: Boolean = false,
        saveText: Boolean = true,
        pages: List<String> = listOf("First extracted page", "Second extracted page"),
    ): PdfFixture {
        val projectRoot = dataDir.resolve("projects/pdf-test")
        val project = HolderNative.createProjectContract(NewProject(
            name = "PDF viewer test",
            rootPath = projectRoot.absolutePath,
            privacyMode = if (receiver == null) NewProjectPrivacyMode.ENCRYPTED_GIT else NewProjectPrivacyMode.PLAIN,
        ))
        val card = HolderNative.createCard(project.projectId, "Notes", "# Notes")
        val location = UUID.randomUUID().toString()
        HolderNative.createLocation(location, project.projectId, "Local", "local_directory", emptyMap(), 1L)
        val file = dataDir.resolve("sample.pdf")
        val pdf = PdfDocument()
        try {
            for (number in 1..2) {
                val page = pdf.startPage(PdfDocument.PageInfo.Builder(400, 540, number).create())
                if (saveText) {
                    // Keep each fixture out of the viewer's content-addressed PDF cache.
                    page.canvas.drawText("Page $number ${UUID.randomUUID()}", 40f, 80f, Paint())
                } else {
                    page.canvas.drawText("Page $number", 40f, 80f, Paint().apply { textSize = 28f })
                }
                pdf.finishPage(page)
            }
            file.outputStream().use(pdf::writeTo)
        } finally {
            pdf.close()
        }
        val imported = HolderNative.importAsset(project.projectId, card.cardId, location, file.absolutePath)
        updateCardText(project.projectId, card.cardId, card.title, "[sample.pdf](holder://resource/${imported.resourceId})")
        if (receiver != null) {
            val schema = context.assets.open("schema.sql").bufferedReader().use { it.readText() }
            // Import into the empty receiver before Android's normal startup creates Home.
            val handle = Runtime.contextOpen(receiver.absolutePath, schema)
            try {
                val copiedRoot = receiver.resolve("projects/pdf-test")
                check(projectRoot.copyRecursively(copiedRoot))
                Projects.importProject(handle, copiedRoot.absolutePath)
            } finally {
                Runtime.contextDestroy(handle)
            }
        }
        val asset = HolderNative.getResource(project.projectId, imported.resourceId).assets.single()
        if (!saveText) return PdfFixture(project.projectId, card.cardId, asset)
        HolderNative.onContract { handle ->
            // The desktop writes these same durable resource records and pins translations
            // to a committed source. Rebuild below exercises the read-back from Git files.
            val extraction = Resources.createResource(
                handle, project.projectId,
                NewResource(type = "extraction", label = "Saved PDF text", metadata = mapOf(
                    "extraction.source.resource_id" to listOf(imported.resourceId),
                    "extraction.source.asset_id" to listOf(imported.assetId),
                    "extraction.source.plaintext_sha256" to listOf(asset.plaintextSha256),
                    "extraction.operation" to listOf("pdf_embedded_text"),
                    "extraction.processor" to listOf("poppler-cpp"),
                    "extraction.processor_version" to listOf("test"),
                    "extraction.text_layout" to listOf("reading_order"),
                    "extraction.pages" to listOf(
                        if (oversizedFrozenSource) "x".repeat(2 * 1024 * 1024 + 1) else pages[0],
                        pages[1],
                    ),
                )),
            )
            val oid = History.listResourceHistory(handle, project.projectId, extraction.resourceId).revisions.first().oid
            Extractions.createTranslation(
                handle, project.projectId,
                NewTranslation(
                    source = DocumentRevision(extraction.resourceId, oid), targetLanguage = "fr",
                    pages = listOf(TranslationPage(1, "Première page"), TranslationPage(2, "Deuxième page")),
                    provenance = TranslationProvenance("test translator", "1"),
                ),
            )
            if (oversizedFrozenSource) Resources.deleteResource(handle, project.projectId, extraction.resourceId)
            Maintenance.rebuildProject(handle, RebuildRequest(project.projectId))
        }
        return PdfFixture(project.projectId, card.cardId, asset)
    }

    private fun openPdf(fixture: PdfFixture) {
        val markdown = HolderNative.getCardContent(fixture.projectId, fixture.cardId)
        composeRule.setContent {
            HolderMarkdownViewer(
                markdown = markdown,
                projectId = fixture.projectId,
                cardId = fixture.cardId,
                onNavigateToCard = { _, _ -> },
                onNavigateToTag = {},
                onCardCreated = { _, _, _ -> },
            )
        }
        awaitText("sample.pdf")
        composeRule.onNodeWithText("sample.pdf").performClick()
    }

    private fun selectPdfView(current: String, view: String) {
        awaitText(current)
        composeRule.onNodeWithText(current).performClick()
        val label = if (view == "fr") java.util.Locale.forLanguageTag(view).displayName else view
        awaitText(label)
        composeRule.onNodeWithText(label).performClick()
    }

    /** Android gives Back to the window with the focus, so it's lost if the viewer hasn't got it yet (#1111). */
    private fun pressSystemBack(purpose: String, done: () -> Boolean) {
        val automation = InstrumentationRegistry.getInstrumentation().uiAutomation
        awaitOrDescribe("The viewer never got the focus, to $purpose") {
            val viewer = composeRule.onNode(isDialog()).fetchSemanticsNode().root as ViewRootForTest
            composeRule.runOnUiThread { viewer.view.hasWindowFocus() }
        }
        assertTrue(automation.performGlobalAction(AccessibilityService.GLOBAL_ACTION_BACK))
        awaitOrDescribe("Back didn't $purpose", done)
    }

    private fun awaitOrDescribe(problem: String, done: () -> Boolean) {
        try {
            composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { done() }
        } catch (timeout: ComposeTimeoutException) {
            val fullScreen = composeRule.onAllNodesWithContentDescription("Exit full screen").fetchSemanticsNodes().isNotEmpty()
            val windows = if (Build.VERSION.SDK_INT < 29) "unknown" else composeRule.runOnUiThread {
                WindowInspector.getGlobalWindowViews().joinToString {
                    "${(it.layoutParams as? WindowManager.LayoutParams)?.title} (focus: ${it.hasWindowFocus()})"
                }
            }
            throw AssertionError("$problem. Full screen: $fullScreen. Holder's windows: $windows.", timeout)
        }
    }

    private fun awaitPdfPage(number: Int) {
        val description = "PDF page $number"
        val image = composeRule.onNodeWithContentDescription(description)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { image.isDisplayed() }
    }

    private fun awaitText(text: String) {
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onNodeWithText(text).isDisplayed()
        }
    }

}
