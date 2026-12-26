package team.holder.android.git

import java.security.MessageDigest
import java.util.Base64

/** The OpenSSH fingerprint of [publicKeyLine]'s key, `SHA256:` and the unpadded base64 of its
 * blob's SHA-256, as `ssh-keygen -l` and GitHub show it. */
fun keyFingerprint(publicKeyLine: String): String {
    val blob = Base64.getDecoder().decode(publicKeyLine.trim().split(Regex("""\s+"""))[1])
    val digest = MessageDigest.getInstance("SHA-256").digest(blob)
    return "SHA256:" + Base64.getEncoder().withoutPadding().encodeToString(digest)
}
