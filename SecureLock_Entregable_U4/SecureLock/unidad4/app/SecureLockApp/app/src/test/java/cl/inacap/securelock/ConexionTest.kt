package cl.inacap.securelock

import cl.inacap.securelock.util.estableEnLinea
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.flow
import kotlinx.coroutines.flow.toList
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Test

@OptIn(ExperimentalCoroutinesApi::class)
class ConexionTest {

    @Test
    fun `un corte breve no se avisa`() = runTest {
        val origen = flow {
            emit(true)
            delay(500)
            emit(false)
            delay(1_000)
            emit(true)
            delay(5_000)
        }
        assertEquals(listOf(true), origen.estableEnLinea().toList())
    }

    @Test
    fun `un corte largo se avisa y la vuelta es inmediata`() = runTest {
        val origen = flow {
            emit(true)
            delay(500)
            emit(false)
            delay(5_000)
            emit(true)
            delay(100)
        }
        assertEquals(listOf(true, false, true), origen.estableEnLinea().toList())
    }

    @Test
    fun `los valores repetidos no se emiten dos veces`() = runTest {
        val origen = flow {
            emit(true)
            emit(true)
            delay(100)
        }
        assertEquals(listOf(true), origen.estableEnLinea().toList())
    }
}
