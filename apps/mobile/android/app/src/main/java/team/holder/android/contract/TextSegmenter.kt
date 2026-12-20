// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

import androidx.annotation.Keep

/** Word and sentence boundaries for any language, such as ICU's dictionary-based breaking. */
@Keep
interface TextSegmenter {
    /**
     * Every word and sentence of [text], in order. Spans are UTF-8 byte offsets into [text], not
     * String indices. [language] is null when the caller gave none.
     */
    @Keep
    fun segment(text: String, language: String?): Segmentation
}

object TextHosts {
    init {
        System.loadLibrary("holder_jni")
    }

    @JvmStatic
    external fun registerTextSegmenter(segmenter: TextSegmenter)
}
