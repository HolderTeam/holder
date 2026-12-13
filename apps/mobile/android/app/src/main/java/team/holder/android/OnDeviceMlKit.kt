package team.holder.android

import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import com.google.mlkit.common.MlKit
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch

/**
 * The one privacy gate for every ML Kit feature: text recognition, language identification and
 * any added later. The user chooses once, through the prompt shown at the app root, the first
 * time any of them is needed. Features call [use] and never ask for consent themselves.
 */
internal object OnDeviceMlKit {
    private var initialized = false

    class NotAllowedException(message: String) : IllegalStateException(message)

    /** True when ML Kit features are allowed, false under Strict Privacy Mode, null before the choice. */
    fun allowed(context: Context): Flow<Boolean?> = HolderSettings.strictPrivacyMode(context).map { it?.not() }

    /** Whether the app should show the one-time choice. */
    fun choicePending(context: Context): Flow<Boolean> = HolderSettings.attachmentChoicePending(context)

    /** Asks for the choice once. Does nothing when the user has already chosen. */
    suspend fun requestChoice(context: Context) = HolderSettings.requestAttachmentChoice(context)

    /** Records the choice, from the prompt or Settings. Null forgets it. */
    suspend fun setAllowed(context: Context, allowed: Boolean?) =
        HolderSettings.setStrictPrivacyMode(context, allowed?.not())

    /** Suspends until the user has chosen, and returns whether ML Kit is allowed. */
    suspend fun awaitChoice(context: Context): Boolean = allowed(context).filterNotNull().first()

    /** Fails with [NotAllowedException] unless the user has allowed ML Kit features. */
    suspend fun checkAllowed(context: Context) {
        when (allowed(context).first()) {
            true -> Unit
            false -> throw NotAllowedException("Strict Privacy Mode turns off on-device features.")
            null -> throw NotAllowedException("Choose a privacy setting before using on-device features.")
        }
    }

    /** Checks the choice, starts ML Kit if needed and runs [block]. */
    suspend fun <T> use(context: Context, block: suspend () -> T): T {
        checkAllowed(context)
        initialize(context)
        return block()
    }

    // The manifest disables ML Kit's startup provider. Manual initialisation is process-wide.
    @Synchronized
    private fun initialize(context: Context) {
        if (initialized) return
        MlKit.initialize(context.applicationContext)
        initialized = true
    }
}

/**
 * Returns a launcher for a user-requested ML Kit action, named by a saveable [key] such as the
 * item it acts on. It calls [onAllowed] with the key now when allowed. Before the choice it asks
 * once, then calls [onAllowed] if the user allows ML Kit. Under Strict Privacy Mode it does
 * nothing.
 */
@Composable
internal fun rememberOnDeviceMlKitLauncher(onAllowed: (key: String) -> Unit): (key: String) -> Unit {
    val context = LocalContext.current.applicationContext
    val allowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    val run by rememberUpdatedState(onAllowed)
    // A key, not the action, so a request made before the choice survives rotation.
    var waiting by rememberSaveable { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    LaunchedEffect(allowed) {
        if (allowed == null) return@LaunchedEffect
        val key = waiting
        waiting = null
        if (allowed == true && key != null) run(key)
    }
    return { key ->
        when (allowed) {
            true -> run(key)
            false -> Unit
            // The stored value may still be loading; requestChoice is a no-op once chosen.
            null -> {
                waiting = key
                scope.launch { OnDeviceMlKit.requestChoice(context) }
            }
        }
    }
}
