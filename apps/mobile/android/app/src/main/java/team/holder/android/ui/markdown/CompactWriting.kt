package team.holder.android.ui.markdown

import android.app.Activity
import android.content.Context
import android.content.ContextWrapper
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imeAnimationTarget
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat

// Below this much room above the keyboard, writing goes down to one bar.
private val COMPACT_WRITING_ROOM = 250.dp

/**
 * Whether the keyboard, up or on its way up, leaves too little room for the usual bars: a phone
 * on its side, mostly. Decided by the room left, not by rotation, so a tablet or a phone with a
 * hardware keyboard keeps the full layout. The keyboard's target rather than its current height,
 * so the layout changes once as it starts to move rather than partway.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun compactWritingRoom(): Boolean {
    val density = LocalDensity.current
    val windowHeight = LocalWindowInfo.current.containerSize.height
    val keyboardTarget = WindowInsets.imeAnimationTarget.getBottom(density)
    return keyboardTarget > 0 && with(density) { (windowHeight - keyboardTarget).toDp() } < COMPACT_WRITING_ROOM
}

/**
 * The one bar of compact writing, at the top: [leading], the formatting buttons, then [trailing].
 * The text gets whatever is left. The status bar is hidden while it's shown (a swipe brings it
 * back for a moment).
 */
@Composable
fun CompactWritingBar(
    state: TextFieldState,
    modifier: Modifier = Modifier,
    formattingShown: Boolean = true,
    attaching: Boolean = false,
    leading: @Composable RowScope.() -> Unit = {},
    trailing: @Composable RowScope.() -> Unit = {},
) {
    val view = LocalView.current
    DisposableEffect(view) {
        val controller = view.context.findActivity()?.window?.let { WindowCompat.getInsetsController(it, view) }
        controller?.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        controller?.hide(WindowInsetsCompat.Type.statusBars())
        onDispose { controller?.show(WindowInsetsCompat.Type.statusBars()) }
    }
    Row(
        modifier = modifier
            .fillMaxWidth()
            .background(MaterialTheme.colorScheme.surfaceContainer)
            .windowInsetsPadding(WindowInsets.safeDrawing.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal))
            .height(48.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        leading()
        if (formattingShown) {
            MarkdownFormattingToolbar(state = state, modifier = Modifier.weight(1f), attaching = attaching)
        } else {
            Spacer(Modifier.weight(1f))
        }
        trailing()
    }
}

private fun Context.findActivity(): Activity? = when (this) {
    is Activity -> this
    is ContextWrapper -> baseContext.findActivity()
    else -> null
}
