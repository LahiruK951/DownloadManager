package com.klahiru.fluxdm.ui.downloads

import androidx.lifecycle.ViewModel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/** What the downloads screen shows. The skeleton has no engine yet, so the list is always empty. */
data class DownloadsUiState(
    val items: List<DownloadItem> = emptyList(),
) {
    val isEmpty: Boolean get() = items.isEmpty()
}

/** One row of the list. Grows with the engine (status, speed, progress...). */
data class DownloadItem(
    val id: Long,
    val fileName: String,
    val totalBytes: Long,
)

class DownloadsViewModel : ViewModel() {
    private val _state = MutableStateFlow(DownloadsUiState())
    val state: StateFlow<DownloadsUiState> = _state.asStateFlow()
}
