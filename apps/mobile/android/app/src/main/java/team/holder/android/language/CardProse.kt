package team.holder.android.language

import org.commonmark.ext.autolink.AutolinkExtension
import org.commonmark.ext.gfm.tables.TableCell
import org.commonmark.ext.gfm.tables.TableRow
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
            is Link -> if (isBareAddress(node)) return
            is Text -> append(node.literal)
            is SoftLineBreak, is HardLineBreak -> append(' ')
        }
        var child = node.firstChild
        while (child != null) {
            visit(child)
            child = child.next
        }
        // Table cells and rows aren't blocks, but their words mustn't run together.
        if (node is TableCell) append(' ')
        if ((node is Block || node is TableRow) && isNotEmpty() && last() != '\n') append('\n')
    }
    visit(proseParser.parse(markdown))
}.trim()

// An autolinked URL or email address: its text is its address, perhaps without the scheme
// ("www.example.com" links to "http://www.example.com").
private fun isBareAddress(link: Link): Boolean {
    val text = linkText(link)
    return link.destination in setOf(text, "http://$text", "https://$text", "mailto:$text")
}

private fun linkText(link: Link): String = buildString {
    var child = link.firstChild
    while (child != null) {
        if (child is Text) append(child.literal)
        child = child.next
    }
}
