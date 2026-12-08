package team.holder.android.resource

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.resource.drive.GoogleDriveAuthException

class AttachProblemTest {
    @Test
    fun `without Google Drive the message says where to connect it`() {
        assertEquals(
            "\"report.pdf\" isn't attached: connect Google Drive in Settings → Storage.",
            attachProblem("report.pdf", GoogleDriveAuthException("needs consent")),
        )
    }

    @Test
    fun `any other failure gives its own reason`() {
        assertEquals("\"a.bin\" isn't attached: disk full", attachProblem("a.bin", IllegalStateException("disk full")))
    }
}
