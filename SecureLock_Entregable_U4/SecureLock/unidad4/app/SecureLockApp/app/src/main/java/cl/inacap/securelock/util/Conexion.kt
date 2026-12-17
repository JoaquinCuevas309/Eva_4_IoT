package cl.inacap.securelock.util

import kotlinx.coroutines.FlowPreview
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.debounce
import kotlinx.coroutines.flow.distinctUntilChanged

@OptIn(FlowPreview::class)
fun Flow<Boolean>.estableEnLinea(esperaMs: Long = 2_000): Flow<Boolean> =
    distinctUntilChanged().debounce { enLinea -> if (enLinea) 0L else esperaMs }.distinctUntilChanged()
