package team.holder.android

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.click
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performSemanticsAction
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.TextRange
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.nio.file.Files
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.ui.screens.CardEditScreen
import team.holder.android.ui.screens.CardViewScreen

@RunWith(AndroidJUnit4::class)
class CodeBlockEditTest {
    @get:Rule
    val composeRule = holderComposeRule()

    @Test
    fun nestedFenceAfterWikilinkPlacesCursorInSeparateBody() {
        val body = "[[Another card]]\n\n> ```kotlin\n> first line\n> second line\n> ```"
        tapCodeAndCheckCursor(body, "first line\nsecond line", "second", separateTitle = true)
    }

    @Test
    fun indentedCodePlacesCursorInBodyThatIncludesTheTitle() {
        val body = "Introduction\n\n    first line\n    second line"
        tapCodeAndCheckCursor(body, "first line\nsecond line", "second", separateTitle = false)
    }

    private fun tapCodeAndCheckCursor(body: String, displayedCode: String, target: String, separateTitle: Boolean) {
        val title = "Code example"
        val markdown = "# $title\n\n$body"
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val originalTitleMode = runBlocking { HolderSettings.separateTitleEnabled(context).first() }
        val dataDir = Files.createTempDirectory(context.cacheDir.toPath(), "code-block-edit-").toFile()
        pinTestStore(dataDir)
        try {
            runBlocking { HolderSettings.setSeparateTitleEnabled(context, separateTitle) }
            HolderNative.close()
            HolderNative.initialize(
                context = context,
                dataDir = dataDir,
                schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
            )
            val project = HolderNative.createProject("Code block project")
            val card = HolderNative.createCard(project.projectId, title, markdown)
            composeRule.setContent {
                var editOffset by remember { mutableStateOf<Int?>(null) }
                val cursor = editOffset
                if (cursor == null) {
                    CardViewScreen(
                        cardId = card.cardId,
                        projectId = project.projectId,
                        cardTitle = title,
                        refreshKey = Unit,
                        focusMode = false,
                        onExitFocusMode = {},
                        onEditRequested = { _, offset -> editOffset = offset },
                        onNavigateToCard = { _, _ -> },
                        onNavigateToTag = {},
                        onCardCreated = { _, _, _ -> },
                        onDeleted = {},
                        onBack = {},
                    )
                } else {
                    CardEditScreen(
                        screenTitle = "Edit card",
                        initialTitle = title,
                        initialContent = markdown,
                        projectId = project.projectId,
                        cardId = card.cardId,
                        initialCursorOffset = cursor,
                        onDone = {},
                        recoveryStore = EditorRecoveryStore(dataDir.resolve("editor-recovery")),
                    )
                }
            }
            composeRule.waitUntil(15_000) {
                composeRule.onAllNodesWithText(displayedCode).fetchSemanticsNodes().isNotEmpty()
            }
            val code = composeRule.onNodeWithText(displayedCode)
            val layouts = mutableListOf<TextLayoutResult>()
            code.performSemanticsAction(SemanticsActions.GetTextLayoutResult) { it(layouts) }
            val caret = layouts.single().getCursorRect(displayedCode.indexOf(target) + 2)
            code.performTouchInput { click(caret.center) }

            val editorText = if (separateTitle) body else markdown
            val expected = TextRange(editorText.indexOf(target) + 2)
            val bodyField = hasSetTextAction() and SemanticsMatcher.expectValue(
                SemanticsProperties.EditableText,
                AnnotatedString(editorText),
            )
            val selection = composeRule.onNode(bodyField).fetchSemanticsNode().config[SemanticsProperties.TextSelectionRange]
            assertEquals(expected, selection)
        } finally {
            runBlocking { HolderSettings.setSeparateTitleEnabled(context, originalTitleMode) }
            HolderNative.close()
            dataDir.deleteRecursively()
            unpinTestStore()
        }
    }
}
