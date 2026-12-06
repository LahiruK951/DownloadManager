package com.klahiru.fluxdm.core

import org.junit.Assert.assertEquals
import org.junit.Test

class ByteFormatTest {

    @Test
    fun unknownSizeIsQuestionMark() {
        assertEquals("?", ByteFormat.format(-1))
    }

    @Test
    fun bytesStayExact() {
        assertEquals("0 B", ByteFormat.format(0))
        assertEquals("1023 B", ByteFormat.format(1023))
    }

    @Test
    fun decimalsShrinkAsTheValueGrows() {
        assertEquals("1.00 KB", ByteFormat.format(1024))
        assertEquals("1.50 MB", ByteFormat.format(1_572_864))
        assertEquals("42.5 MB", ByteFormat.format((42.5 * 1024 * 1024).toLong()))
        assertEquals("700 MB", ByteFormat.format(700L * 1024 * 1024))
    }

    @Test
    fun stopsAtTerabytes() {
        assertEquals("2048 TB", ByteFormat.format(2048L * 1024 * 1024 * 1024 * 1024))
    }
}
