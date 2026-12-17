package cl.inacap.securelock.ui.lockers

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import cl.inacap.securelock.data.model.Locker
import cl.inacap.securelock.data.repository.AuthRepository
import cl.inacap.securelock.data.repository.LockerRepository
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.flatMapLatest
import kotlinx.coroutines.flow.flowOf
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class LockerListUiState(
    val nombreUsuario: String = "",
    val lockers: List<Locker> = emptyList(),
    val cargando: Boolean = true,
    val refrescando: Boolean = false,
)

data class AgregarDispositivoUiState(
    val visible: Boolean = false,
    val lockerId: String = "",
    val codigo: String = "",
    val enviando: Boolean = false,
    val error: String? = null,
    val mensaje: String? = null,
)

@OptIn(ExperimentalCoroutinesApi::class)
class LockerListViewModel(
    private val auth: AuthRepository,
    private val lockers: LockerRepository,
) : ViewModel() {

    private val refreshing = MutableStateFlow(false)
    private val _agregar = MutableStateFlow(AgregarDispositivoUiState())
    val agregar: StateFlow<AgregarDispositivoUiState> = _agregar.asStateFlow()

    val state: StateFlow<LockerListUiState> = combine(
        auth.currentUser.flatMapLatest { user ->
            if (user == null) {
                flowOf(LockerListUiState(cargando = false))
            } else {
                lockers.observeLockers(user.uid).map { LockerListUiState(user.nombre, it, cargando = false) }
            }
        },
        refreshing,
    ) { base, isRefreshing -> base.copy(refrescando = isRefreshing) }
        .stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), LockerListUiState())

    fun refresh() {
        viewModelScope.launch {
            refreshing.value = true
            delay(600)
            refreshing.value = false
        }
    }

    fun abrirAgregar() {
        _agregar.update { AgregarDispositivoUiState(visible = true, mensaje = it.mensaje) }
    }

    fun cerrarAgregar() {
        if (_agregar.value.enviando) return
        _agregar.update { it.copy(visible = false, lockerId = "", codigo = "", error = null) }
    }

    fun onLockerIdChange(valor: String) {
        _agregar.update { it.copy(lockerId = valor.take(MAX_ID), error = null) }
    }

    fun onCodigoChange(valor: String) {
        _agregar.update { it.copy(codigo = valor.take(MAX_CODIGO), error = null) }
    }

    fun mensajeMostrado() {
        _agregar.update { it.copy(mensaje = null) }
    }

    fun confirmarAgregar() {
        val actual = _agregar.value
        if (actual.enviando) return
        val id = actual.lockerId.trim()
        val codigo = actual.codigo.trim()
        val error = when {
            id.isEmpty() -> "Ingresa el ID del dispositivo"
            !ID_VALIDO.matches(id) -> "El ID solo puede tener letras, números, - o _"
            codigo.isEmpty() -> "Ingresa el código de vinculación"
            state.value.lockers.any { it.id == id } -> "Ese dispositivo ya está en tu lista"
            else -> null
        }
        if (error != null) {
            _agregar.update { it.copy(error = error) }
            return
        }
        val uid = auth.currentUser.value?.uid ?: run {
            _agregar.update { it.copy(error = "Sesión no válida") }
            return
        }
        _agregar.update { it.copy(enviando = true, error = null) }
        viewModelScope.launch {
            lockers.addLocker(uid, id, codigo).fold(
                onSuccess = { _agregar.value = AgregarDispositivoUiState(mensaje = "Dispositivo $id agregado") },
                onFailure = { e ->
                    _agregar.update { it.copy(enviando = false, error = e.message ?: "No se pudo agregar el dispositivo") }
                },
            )
        }
    }

    private companion object {
        val ID_VALIDO = Regex("[A-Za-z0-9_-]{1,32}")
        const val MAX_ID = 32
        const val MAX_CODIGO = 32
    }
}
