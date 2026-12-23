package team.holder.android

import org.junit.Assert.assertEquals
import org.junit.Test

class TermReadBudgetTest {
    @Test
    fun aReadCountsForTheTimeLeftUpToASecond() {
        assertEquals(400, termReadBudgetMs(400))
        assertEquals(1_000, termReadBudgetMs(1_000))
        assertEquals(1_000, termReadBudgetMs(5_000))
    }

    @Test
    fun aReadWithLittleOrNoPatienceLeftIsOneShortRead() {
        assertEquals(50, termReadBudgetMs(30))
        assertEquals(50, termReadBudgetMs(0))
        assertEquals(50, termReadBudgetMs(-200))
    }
}
