package team.holder.android.ui

import com.google.zxing.BarcodeFormat
import com.google.zxing.qrcode.QRCodeWriter
import kotlin.math.cos
import kotlin.math.sin
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class QrScannerTest {
    private val stride = 1984 // Wider than the picture, as cameras have it.
    private val width = 1920
    private val height = 1080

    /** A camera's grey picture of a code, [size] wide and turned by [degrees]. */
    private fun picture(text: String, size: Int, degrees: Double = 0.0): ByteArray {
        val code = QRCodeWriter().encode(text, BarcodeFormat.QR_CODE, 0, 0)
        val turn = Math.toRadians(degrees)
        return ByteArray(stride * height) { at ->
            val x = at % stride - width / 2.0
            val y = at / stride - height / 2.0
            val column = ((x * cos(turn) + y * sin(turn)) / size + 0.5) * code.width
            val row = ((y * cos(turn) - x * sin(turn)) / size + 0.5) * code.height
            val inside = column >= 0 && row >= 0 && column < code.width && row < code.height
            (if (inside && code[column.toInt(), row.toInt()]) 60 else 190).toByte()
        }
    }

    private fun read(text: String, size: Int, degrees: Double = 0.0) =
        readQrCode(picture(text, size, degrees), stride, width, height)

    @Test
    fun `a code is read at any angle`() {
        val code = """{"holder_add_device":2,"home":"https://github.com/alice/home.git"}"""
        for (degrees in listOf(0.0, 12.0, 90.0, 200.0)) assertEquals(code, read(code, 400, degrees))
    }

    @Test
    fun `a code with a long server key in it is read`() {
        val code = (1..900).joinToString("") { "abcdefghijklmnopqrstuvwxyzABCDEF0123456789+/"[it * 7 % 44].toString() }
        assertEquals(code, read(code, 900, 5.0))
    }

    @Test
    fun `a picture without a code has none`() {
        assertNull(readQrCode(ByteArray(stride * height) { (it * 31 % 251).toByte() }, stride, width, height))
    }
}
