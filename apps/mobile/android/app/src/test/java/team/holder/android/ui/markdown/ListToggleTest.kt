package team.holder.android.ui.markdown

import androidx.compose.ui.text.TextRange
import org.junit.Assert.assertEquals
import org.junit.Test

class ListToggleTest {
    private fun apply(text: String, sel: TextRange, kind: ListKind): Pair<String, TextRange> {
        val e = toggleListLines(text, sel, kind)
        return text.replaceRange(e.start, e.end, e.replacement) to e.selection
    }

    @Test
    fun cursorOnEmptyLineGetsAMarkerAndMovesPastIt() {
        assertEquals("a\n- " to TextRange(4), apply("a\n", TextRange(2), ListKind.Bullet))
        assertEquals("- [ ] " to TextRange(6), apply("", TextRange(0), ListKind.Todo))
    }

    @Test
    fun secondTapTurnsTheLineBack() {
        assertEquals("milk" to TextRange(4), apply("- milk", TextRange(6), ListKind.Bullet))
        assertEquals("milk" to TextRange(4), apply("- [x] milk", TextRange(10), ListKind.Todo))
    }

    @Test
    fun bulletsSwitchToTodosKeepingIndent() {
        assertEquals("  - [ ] a" to TextRange(9), apply("  - a", TextRange(5), ListKind.Todo))
        assertEquals("- b" to TextRange(3), apply("1. b", TextRange(4), ListKind.Bullet))
    }

    @Test
    fun selectionOverSeveralLinesSkipsBlankOnes() {
        val (text, _) = apply("x\na\n\nb\ny", TextRange(2, 6), ListKind.Bullet)
        assertEquals("x\n- a\n\n- b\ny", text)
        val (back, _) = apply(text, TextRange(2, 10), ListKind.Bullet)
        assertEquals("x\na\n\nb\ny", back)
    }
}

class ListContinuationMarkerTest {
    @Test
    fun todoContinuesAsAnUntickedTodo() {
        assertEquals(ListMarker("- [ ] ", "milk"), detectListMarker("- [x] milk"))
        assertEquals(ListMarker("  - [ ] ", ""), detectListMarker("  - [ ] "))
    }

    @Test
    fun bulletsAndNumbersAreUnchanged() {
        assertEquals(ListMarker("- ", "eggs"), detectListMarker("- eggs"))
        assertEquals(ListMarker("3. ", "c"), detectListMarker("2. c"))
    }
}

class ToggleTaskAtTest {
    @Test
    fun ticksAndUnticks() {
        assertEquals("- [x] milk", toggleTaskAt("- [ ] milk", 2))
        assertEquals("- [ ] milk", toggleTaskAt("- [X] milk", 2))
    }

    @Test
    fun refusesWhenThereIsNoBoxThere() {
        assertEquals(null, toggleTaskAt("- milk", 2))
        assertEquals(null, toggleTaskAt("- [", 2))
        assertEquals(null, toggleTaskAt("[[x]]", 0))
    }

    @Test
    fun twoTapsBeforeARedrawKeepBothTicks() {
        val drawn = "- [ ] milk\n- [ ] eggs"
        val first = toggleTaskInLatest(drawn, drawn.length, 2)!!
        // The second tap was measured against the same drawing, which still shows no ticks.
        val second = toggleTaskInLatest(first, drawn.length, 13)
        assertEquals("- [x] milk\n- [x] eggs", second)
    }
}
