package team.holder.android.language

import org.commonmark.ext.autolink.AutolinkExtension
import org.commonmark.ext.gfm.tables.TablesExtension
import org.commonmark.node.Block
import org.commonmark.node.Code
import org.commonmark.node.FencedCodeBlock
import org.commonmark.node.HardLineBreak
import org.commonmark.node.HtmlBlock
import org.commonmark.node.HtmlInline
import org.commonmark.node.Image
import org.commonmark.node.IndentedCodeBlock
import org.commonmark.node.Link
import org.commonmark.node.Node
import org.commonmark.node.SoftLineBreak
import org.commonmark.node.Text
import org.commonmark.parser.Parser

private val proseParser: Parser = Parser.builder()
    .extensions(listOf(TablesExtension.create(), AutolinkExtension.create()))
    .build()

/**
 * The words a reader sees in a card's Markdown, for language identification. Code, URLs, images
 * and HTML are left out because they would pull the estimate towards English or nothing at all.
 */
internal fun cardProse(markdown: String): String = buildString {
    fun visit(node: Node) {
        when (node) {
            is Code, is FencedCodeBlock, is IndentedCodeBlock, is HtmlBlock, is HtmlInline, is Image -> return
            // A bare URL turned into a link has the URL itself as its text.
            is Link -> if (linkText(node) == node.destination) return
            is Text -> append(node.literal)
            is SoftLineBreak, is HardLineBreak -> append(' ')
        }
        var child = node.firstChild
        while (child != null) {
            visit(child)
            child = child.next
        }
        if (node is Block && isNotEmpty() && last() != '\n') append('\n')
    }
    visit(proseParser.parse(markdown))
}.trim()

private fun linkText(link: Link): String = buildString {
    var child = link.firstChild
    while (child != null) {
        if (child is Text) append(child.literal)
        child = child.next
    }
}
