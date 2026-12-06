package team.holder.android.git

import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.git.DeviceKeyRequest.Parsed

class DeviceKeyRequestTest {
    @Test
    fun aKeysFingerprintMatchesSshKeygens() {
        // ssh-keygen -l on this key prints SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8.
        assertEquals(
            "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8",
            DeviceKeyRequest.fingerprint("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf comment"),
        )
    }

    // Throwaway keys generated with ssh-keygen; only their public halves are kept.
    private val key = "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBMkYwobZqdUxOIO0z9K8" +
        "KpTl0cpByJvvqlcQB2+c6xGpuPeZNk3h/8VpEhEv1XxnR8qU1v++l7tC3tJZ+ugmWB4="
    private val otherKey = "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBH1mfHQKYgBuA4Xs" +
        "LcV9wW9KMlzk0W9tvsSZ+IqL2P3An2tmBPiTA5+XZjGJl2gYBv8GRNmR3l+r9QZXo0LV4e4="
    private val ed25519 = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHUP0KvOAQRRega6Ml0FUjrLaK2m3A4BQMR0GIwZUvNj"
    private val nistp521 = "ecdsa-sha2-nistp521 AAAAE2VjZHNhLXNoYTItbmlzdHA1MjEAAAAIbmlzdHA1MjEAAACFBAC8rV6MXxQUwS3t" +
        "JIFZIZw8Lj2y2tluDMNXD1N/Z3agRfP/BB+uCd+IOcpzxq/luoTZ59tOXdqlyKfO3PH8RCfJpQHgNtsJmGubxbAEK6OzQpZewD7Fnf/" +
        "FeIm02Lo3MAVF2BNfWR3euq3suppQELBgD1EQrRRHSWjXjuWvemY9bpJAXg=="
    private val rsa = "ssh-rsa AAAAB3NzaC1yc2EAAAADAQABAAABAQDQNQX20NAY25zne2cLpa4WxwmSClC8qyBvpWRmnIc+lvraHtBoB9kiS5Yi" +
        "2shyG4qUBevR80w3aAsg0y5Hu7h1kgVIhdM1H9i/oPDzMVSx2hgdFaLDBlmfKSwfqw2PLQRNsXMXgy55CQm/Z2PdiuuzPy0PkXeo2nreUU8u" +
        "L3ttWwC2jQsjTR3IBSyyINyoqbjW2keijME6HnKxjyvP/8SGbTPJzqC1+56+rle9nur3I/fd4yws4Cna92AM/S1gWWG23wedasVE4YKZTdPm" +
        "0FWbvKhCaNyRZ3IU9CdhYG3x4h5mQdvu/iRAOnbMlUHPqrTA58y+4xKWnH9evrCMj9+L"

    private fun found(request: DeviceKeyRequest) = Parsed.Found(request)

    @Test
    fun aRequestReadsBackAsWritten() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes")

        assertEquals(found(request), DeviceKeyRequest.parse(request.toText()))
    }

    @Test
    fun aRequestSurvivesBeingQuotedOrRespacedInAMessage() {
        val forwarded = "> Holder device key request\n> Repository: owner/holder-notes\n" +
            ">   Device: Pixel 6  \n> Key: ${key.replace(" ", "   ")}\n> Add this key..."

        assertEquals(
            found(DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes")),
            DeviceKeyRequest.parse(forwarded),
        )
    }

    @Test
    fun aKeyWrappedOntoSeveralLinesIsJoinedBack() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes")
        // A mail client wrapping at 76 characters, then the same message quoted in a reply. The
        // line after the key starts with Base64 characters ("Add"), which must not be taken.
        val wrapped = request.toText().lines().joinToString("\n") { it.chunked(76).joinToString("\n") }
        val quoted = wrapped.lines().joinToString("\r\n") { "> $it" }

        assertEquals(found(request), DeviceKeyRequest.parse(wrapped))
        assertEquals(found(request), DeviceKeyRequest.parse(quoted))
        assertEquals(found(DeviceKeyRequest(rsa)), DeviceKeyRequest.parse(rsa.chunked(70).joinToString("\n")))
    }

    @Test
    fun aKeyCutShortIsNotARequest() {
        val wrapped = DeviceKeyRequest(key).toText().lines().joinToString("\n") { it.chunked(76).joinToString("\n") }
        val firstLineOnly = wrapped.lines().filterIndexed { index, _ -> index != 2 }.joinToString("\n")

        assertEquals(Parsed.NoKey, DeviceKeyRequest.parse(firstLineOnly))
        assertEquals(Parsed.NoKey, DeviceKeyRequest.parse(key.dropLast(8)))
        // The type in front must match the one inside the key.
        assertEquals(Parsed.NoKey, DeviceKeyRequest.parse(key.replace("nistp256 ", "nistp384 ")))
    }

    @Test
    fun eachKeyTypeIsReadAndItsCommentIsDropped() {
        for (line in listOf(key, ed25519, nistp521, rsa)) {
            assertEquals(found(DeviceKeyRequest(line)), DeviceKeyRequest.parse("$line user@laptop\n"))
        }
    }

    @Test
    fun twoDifferentRequestsTogetherAreRefused() {
        val a = DeviceKeyRequest(key, deviceName = "Phone A", repository = "owner/a").toText()
        val b = DeviceKeyRequest(otherKey, deviceName = "Phone B", repository = "owner/b").toText()
        val reply = "$a\n\n" + b.lines().joinToString("\n") { "> $it" }

        assertEquals(Parsed.Ambiguous, DeviceKeyRequest.parse(reply))
        // The same key with conflicting details is just as unclear.
        val relabelled = DeviceKeyRequest(key, deviceName = "Phone B", repository = "owner/b").toText()
        assertEquals(Parsed.Ambiguous, DeviceKeyRequest.parse("$a\n$relabelled"))
    }

    @Test
    fun aCompleteKeyBesideACutOffRequestIsRefused() {
        // The quoted request's details must not be taken for the bare key's.
        val cutOff = DeviceKeyRequest(otherKey, deviceName = "Phone B", repository = "owner/b").toText()
            .replace(otherKey, otherKey.dropLast(20))
        val paste = "$ed25519\n" + cutOff.lines().joinToString("\n") { "> $it" }

        assertEquals(Parsed.Incomplete, DeviceKeyRequest.parse(paste))
        // Prose naming a key type isn't a key.
        assertEquals(
            found(DeviceKeyRequest(ed25519)),
            DeviceKeyRequest.parse("Use ssh-ed25519 keys, please:\n$ed25519"),
        )
    }

    @Test
    fun theSameRequestQuotedTwiceIsAccepted() {
        val request = DeviceKeyRequest(key, deviceName = "Pixel 6", repository = "owner/holder-notes")
        val text = request.toText() + "\n\n" + request.toText().lines().joinToString("\n") { "> $it" }

        assertEquals(found(request), DeviceKeyRequest.parse(text))
    }

    @Test
    fun textWithoutAPublicKeyIsNotARequest() {
        assertEquals(Parsed.NoKey, DeviceKeyRequest.parse("Holder device key request\nDevice: Pixel 6\n"))
        assertEquals(Parsed.NoKey, DeviceKeyRequest.parse("ssh-dss AAAAB3NzaC1kc3MAAACBAP"))
    }

    @Test
    fun theTitleNamesTheDeviceWhenKnown() {
        assertEquals("Holder — notes — Pixel 6", DeviceKeyRequest(key, deviceName = "Pixel 6").titleFor("notes"))
        assertEquals("Holder — notes", DeviceKeyRequest(key).titleFor("notes"))
    }
}
