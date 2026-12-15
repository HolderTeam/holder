package team.holder.android

import android.content.Context
import android.content.SharedPreferences
import android.util.Log
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.callbackFlow

/**
 * Holder's logging rule. Logs always say which step failed and its status codes, never content.
 * Error messages, response bodies and stack traces can hold names, accounts and document text,
 * so they go through [detail], which logs only when Detailed logs is on in Privacy. Release builds
 * start with it off, so users opt in. Debug builds, which only developers install, start with it
 * on. Logs stay on the device: nothing is sent.
 */
object HolderLog {
    private const val DETAILED = "detailed"

    // SharedPreferences, not DataStore: a log call needs the answer at once, from any thread.
    private fun prefs(context: Context): SharedPreferences =
        context.applicationContext.getSharedPreferences("holder_logging", Context.MODE_PRIVATE)

    fun detailed(context: Context): Boolean = prefs(context).getBoolean(DETAILED, BuildConfig.DEBUG)

    fun setDetailed(context: Context, on: Boolean) {
        prefs(context).edit().putBoolean(DETAILED, on).apply()
    }

    fun observeDetailed(context: Context): Flow<Boolean> = callbackFlow {
        val preferences = prefs(context)
        val listener = SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
            if (key == null || key == DETAILED) trySend(detailed(context))
        }
        preferences.registerOnSharedPreferenceChangeListener(listener)
        trySend(detailed(context))
        awaitClose { preferences.unregisterOnSharedPreferenceChangeListener(listener) }
    }

    /** Logs [message] and [error] in full, only when Detailed logs is on. */
    fun detail(context: Context, tag: String, message: () -> String, error: Throwable? = null) {
        if (detailed(context)) Log.d(tag, message(), error)
    }
}
