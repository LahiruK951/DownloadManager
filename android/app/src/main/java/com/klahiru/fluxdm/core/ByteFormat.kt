package com.klahiru.fluxdm.core

import java.util.Locale

/**
 * Human-readable sizes, the same way the desktop app shows them: 1024-based units up to TB, with
 * 2 decimals below 10, 1 below 100 and none above ("5.78 GB", "42.5 MB", "700 MB"). Whole bytes stay
 * exact ("512 B"), and an unknown size (negative) is "?".
 *
 * Android-free on purpose, so it runs as a plain JVM unit test.
 */
object ByteFormat {
    private val units = arrayOf("B", "KB", "MB", "GB", "TB")

    fun format(bytes: Long): String {
        if (bytes < 0) return "?"
        var value = bytes.toDouble()
        var unit = 0
        while (value >= 1024.0 && unit < units.lastIndex) {
            value /= 1024.0
            unit++
        }
        if (unit == 0) return "$bytes B"
        val decimals = when {
            value < 10 -> 2
            value < 100 -> 1
            else -> 0
        }
        return String.format(Locale.ROOT, "%.${decimals}f %s", value, units[unit])
    }
}
