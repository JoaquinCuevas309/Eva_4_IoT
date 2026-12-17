package cl.inacap.securelock

import cl.inacap.securelock.ui.lockers.LockerListViewModel
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.launch
import kotlinx.coroutines.test.UnconfinedTestDispatcher
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test

@OptIn(ExperimentalCoroutinesApi::class)
class LockerListViewModelTest {

    @get:Rule
    val mainRule = MainDispatcherRule()

    private fun kotlinx.coroutines.test.TestScope.vm(repo: FakeLockerRepository): LockerListViewModel {
        val vm = LockerListViewModel(FakeAuthRepository(usuarioDePrueba), repo)
        backgroundScope.launch(UnconfinedTestDispatcher(testScheduler)) { vm.state.collect {} }
        runCurrent()
        return vm
    }

    @Test
    fun `agregar con datos validos llama al repositorio y cierra el dialogo`() = runTest {
        val repo = FakeLockerRepository()
        val vm = vm(repo)
        vm.abrirAgregar()
        vm.onLockerIdChange(" L2 ")
        vm.onCodigoChange("123456")
        vm.confirmarAgregar()
        runCurrent()
        assertEquals(listOf("L2" to "123456"), repo.addCalls)
        assertFalse(vm.agregar.value.visible)
        assertEquals("Dispositivo L2 agregado", vm.agregar.value.mensaje)
    }

    @Test
    fun `un id invalido o sin codigo muestra error sin llamar al repositorio`() = runTest {
        val repo = FakeLockerRepository()
        val vm = vm(repo)
        vm.abrirAgregar()
        vm.onLockerIdChange("L/2")
        vm.onCodigoChange("123456")
        vm.confirmarAgregar()
        assertEquals("El ID solo puede tener letras, números, - o _", vm.agregar.value.error)
        vm.onLockerIdChange("L2")
        vm.onCodigoChange("")
        vm.confirmarAgregar()
        assertEquals("Ingresa el código de vinculación", vm.agregar.value.error)
        assertTrue(repo.addCalls.isEmpty())
    }

    @Test
    fun `un locker que ya esta en la lista no se vuelve a pedir`() = runTest {
        val repo = FakeLockerRepository()
        val vm = vm(repo)
        vm.abrirAgregar()
        vm.onLockerIdChange("L1")
        vm.onCodigoChange("123456")
        vm.confirmarAgregar()
        assertEquals("Ese dispositivo ya está en tu lista", vm.agregar.value.error)
        assertTrue(repo.addCalls.isEmpty())
    }

    @Test
    fun `si el repositorio rechaza el codigo el dialogo sigue abierto con el error`() = runTest {
        val repo = FakeLockerRepository().apply { addResult = Result.failure(IllegalStateException("ID o código de vinculación incorrecto")) }
        val vm = vm(repo)
        vm.abrirAgregar()
        vm.onLockerIdChange("L2")
        vm.onCodigoChange("000000")
        vm.confirmarAgregar()
        runCurrent()
        assertTrue(vm.agregar.value.visible)
        assertFalse(vm.agregar.value.enviando)
        assertEquals("ID o código de vinculación incorrecto", vm.agregar.value.error)
        assertNull(vm.agregar.value.mensaje)
    }
}
