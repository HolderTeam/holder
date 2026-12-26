package team.holder.android.git

import android.content.Context
import android.util.Log
import java.io.File
import java.security.KeyStore
import java.security.cert.X509Certificate
import java.util.Base64
import javax.net.ssl.TrustManagerFactory
import javax.net.ssl.X509TrustManager
import team.holder.android.contract.Runtime

/**
 * Tells core's Git which certificate authorities this device trusts, so that it can check who it
 * is talking to over HTTPS. Core's OpenSSL looks where a desktop system keeps them, finds nothing
 * on Android, and then refuses every server. Android's own files can't be named instead: their
 * names use a hash OpenSSL no longer does, and Android 14 moved them.
 */
internal object TrustedCertificates {
    /** Written again on each start, as system updates change the list. If it can't be, Git over
     * HTTPS keeps refusing to connect: it never goes unchecked. (OpenSSL's SSL_CERT_FILE variable
     * won't do: it ignores its variables in Android apps.) */
    fun register(context: Context) {
        try {
            val file = File(context.noBackupFilesDir, "trusted-certificates.pem")
            val pem = pem(trusted())
            if (!file.exists() || file.readText() != pem) {
                val fresh = File(file.path + ".new")
                fresh.writeText(pem)
                check(fresh.renameTo(file)) { "couldn't replace ${file.name}" }
            }
            Runtime.configureGitCertificates(file.absolutePath)
        } catch (error: Exception) {
            Log.w("TrustedCertificates", "Git can't check servers over HTTPS", error)
        }
    }

    /** What this app's other connections trust. */
    fun trusted(): List<X509Certificate> {
        val factory = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm())
        factory.init(null as KeyStore?)
        return factory.trustManagers.filterIsInstance<X509TrustManager>().flatMap { it.acceptedIssuers.asList() }
            .also { check(it.isNotEmpty()) { "this device lists no certificate authorities" } }
    }

    fun pem(certificates: List<X509Certificate>): String {
        val base64 = Base64.getMimeEncoder(64, "\n".toByteArray())
        return certificates.joinToString("") {
            "-----BEGIN CERTIFICATE-----\n${base64.encodeToString(it.encoded)}\n-----END CERTIFICATE-----\n"
        }
    }
}
