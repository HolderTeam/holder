package team.holder.android

import android.content.Context
import com.google.mlkit.common.MlKit
import kotlinx.coroutines.flow.first

// The manifest disables ML Kit's startup provider, so nothing starts until an allowed request.
internal object OnDeviceMlKit {
    private var initialized = false

    /** Fails unless the user has chosen the setting that allows ML Kit's diagnostics. */
    suspend fun checkAllowed(context: Context, refusal: String) {
        check(HolderSettings.strictPrivacyMode(context).first() == false) { refusal }
    }

    /** Manual initialisation is process-wide. Call [checkAllowed] first. */
    @Synchronized
    fun initialize(context: Context) {
        if (initialized) return
        MlKit.initialize(context.applicationContext)
        initialized = true
    }
}
