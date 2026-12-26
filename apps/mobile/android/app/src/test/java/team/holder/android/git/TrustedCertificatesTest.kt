package team.holder.android.git

import java.security.cert.CertificateFactory
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class TrustedCertificatesTest {
    @Test
    fun theFileHoldsEveryTrustedCertificate() {
        val trusted = TrustedCertificates.trusted()
        val pem = TrustedCertificates.pem(trusted)

        val read = CertificateFactory.getInstance("X.509").generateCertificates(pem.byteInputStream())
        assertEquals(trusted, read.toList())
        assertTrue("OpenSSL wants short lines", pem.lines().all { it.length <= 64 })
    }
}
