package team.holder.android

import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Test

class ShareFileTest {
    @Test
    fun aSharedFileNameKeepsLettersAndDropsPathCharacters() {
        assertEquals("Pixel-6-key-request.holder", safeFileName("Pixel 6-key-request.holder"))
        assertEquals("Café-Notes-recovery.holder", safeFileName("Café Notes-recovery.holder"))
        assertEquals("etc-passwd-recovery.holder", safeFileName("../etc/passwd-recovery.holder"))
        assertEquals("holder", safeFileName("///"))
    }

    @Test
    fun onlySharesOlderThanTheirLifetimeAreDeleted() {
        val root = Files.createTempDirectory("shared-files").toFile()
        val now = System.currentTimeMillis()
        val old = root.resolve("old").apply { mkdirs(); resolve("key.holder").writeText("x") }
        val recent = root.resolve("recent").apply { mkdirs(); resolve("key.holder").writeText("y") }
        old.setLastModified(now - SHARE_LIFETIME_MS - 1000)
        recent.setLastModified(now - 1000)

        pruneShares(root, now)

        assertEquals(listOf("recent"), root.list()!!.toList())
        root.deleteRecursively()
    }
}
