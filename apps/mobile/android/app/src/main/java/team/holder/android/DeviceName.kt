package team.holder.android

import android.content.Context
import android.os.Build
import android.provider.Settings

/** What the person called this phone, for the list of devices in their Home. */
internal fun deviceName(context: Context): String =
    Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() } ?: Build.MODEL
