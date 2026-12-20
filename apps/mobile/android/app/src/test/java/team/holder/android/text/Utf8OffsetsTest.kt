package team.holder.android.text

import org.junit.Assert.assertArrayEquals
import org.junit.Test

class Utf8OffsetsTest {
    @Test
    fun eachStringIndexMapsToItsUtf8ByteOffset() {
        // a (1 byte), é (2), 日 (3), 😀 (4, two chars), b (1)
        assertArrayEquals(intArrayOf(0, 1, 3, 6, 6, 10, 11), AndroidTextSegmenter.utf8Offsets("aé日😀b"))
        assertArrayEquals(intArrayOf(0), AndroidTextSegmenter.utf8Offsets(""))
    }
}
