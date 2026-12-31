package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.contract.HomeDevice

class YourDevicesTest {
    private fun device(name: String = "Alice's Pixel", joinedAt: Long? = 1, sshKey: String? = null, thisDevice: Boolean = false) =
        HomeDevice("d", name, 1798700000, joinedAt, sshKey, thisDevice)

    @Test
    fun `each device says what it is`() {
        assertEquals("This device", aboutDevice(device(thisDevice = true)))
        assertEquals("Didn't finish joining, but may be able to open your Home", aboutDevice(device(joinedAt = null)))
        assertTrue(aboutDevice(device()).startsWith("Added "))
        assertEquals("A device without a name", deviceTitle(device(name = " ")))
    }

    @Test
    fun `servers are named once, and local folders aren't servers`() {
        val remotes = listOf(
            "git@github.com:alice/home.git", "https://github.com/alice/garden.git",
            "ssh://git@git.example.com:2222/alice/a.git", "git@git.example.com:alice/b.git", "file:///tmp/home.git",
        )
        assertEquals(listOf("GitHub", "git.example.com"), serversOf(remotes))
    }

    @Test
    fun `what locks a device out depends on the servers`() {
        assertTrue(howToRemove(device(), emptyList()).endsWith("doesn't lock it out."))
        val both = howToRemove(device(sshKey = "SHA256:abc"), listOf("GitHub", "git.example.com"))
        assertTrue("take away Holder's access" in both && "SSH key there, delete it as well" in both)
        assertTrue("On git.example.com, delete its key (below) from your account." in both)
        assertTrue(both.endsWith("any other server that the lost device's projects use."))
        assertTrue("delete the key it uses" in howToRemove(device(), listOf("git.example.com")))
    }
}
