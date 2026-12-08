package team.holder.android

import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Receives a Holder Message (.holder) file opened from a file app or an email, and hands its text to the
 * Holder already running, in Holder's own task. Opened directly, MainActivity would start a
 * second Holder window inside the file app's task. A file Holder can't use is reported here,
 * leaving the file app in front. */
class OpenFileActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val uri = intent?.data
        if (savedInstanceState != null || uri == null) {
            finish()
            return
        }
        lifecycleScope.launch {
            val text = withContext(Dispatchers.IO) {
                runCatching { readSmallTextFile(this@OpenFileActivity, uri) }.getOrNull()
            }?.takeIf { it.isNotBlank() }
            when (val opened = if (text == null) null else OpenedFile.of(text)) {
                is OpenedFile.DeviceRequest, is OpenedFile.RecoveryKey -> startActivity(
                    Intent(this@OpenFileActivity, MainActivity::class.java)
                        .setAction(ACTION_OPEN_FILE_TEXT)
                        .putExtra(EXTRA_FILE_TEXT, text)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP),
                )
                is OpenedFile.Refused -> tell(opened.reason)
                OpenedFile.NotAMessage -> tell("This file isn't one Holder opens.")
                null -> tell("Couldn't read that file.")
            }
            finish()
        }
    }

    private fun tell(message: String) = Toast.makeText(applicationContext, message, Toast.LENGTH_LONG).show()

    companion object {
        const val ACTION_OPEN_FILE_TEXT = "team.holder.android.action.OPEN_FILE_TEXT"
        const val EXTRA_FILE_TEXT = "team.holder.android.extra.FILE_TEXT"
    }
}
