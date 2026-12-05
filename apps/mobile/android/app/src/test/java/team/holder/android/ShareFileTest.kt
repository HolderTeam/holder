package team.holder.android

import org.junit.Assert.assertEquals
import org.junit.Test

class ShareFileTest {
    @Test
    fun aSharedFileNameKeepsLettersAndDropsPathCharacters() {
        assertEquals("Pixel-6-key-request.hdk", safeFileName("Pixel 6-key-request.hdk"))
        assertEquals("Café-Notes-recovery.hrk", safeFileName("Café Notes-recovery.hrk"))
        assertEquals("etc-passwd-recovery.hrk", safeFileName("../etc/passwd-recovery.hrk"))
        assertEquals("holder", safeFileName("///"))
    }
}
