# CS2 ESP — ultima version

## Inicio y controles

Cerrar versiones anteriores, abrir una partida local de CS2 en ventana sin
bordes y ejecutar cs2esp.exe como administrador. Opciones: -insecure -console.

| Accion | Control |
| --- | --- |
| Abrir/cerrar menu | F6 |
| Salir limpiamente | Fin, con CS2 o el menu en primer plano |
| Activar funciones | Interruptores en Autoapuntado y Disparo |
| Guardar / restaurar valores | Guardar / Restablecer |

Al cerrar el menu, los clics pasan al juego. El overlay sigue el area cliente,
se redimensiona y se oculta con CS2 minimizado o fuera de primer plano.

## Autoapuntado e Instalock

En Autoapuntado, marcar Activar autoapuntado y seleccionar:

- Suavizado: intensidad 1-100 % y cabeza/torso estimados.
- Instalock (sin suavizado): envia la correccion relativa completa en un frame
  y fija el punto en el centro de cabeza/cuello estimado (64 unidades). No utiliza el slider de intensidad.
- Radio: 30-500 px alrededor del centro de la pantalla.
- Activacion Mantener tecla: Alt izquierdo por defecto; tambien boton derecho,
  Shift izquierdo o botones laterales 1/2.
- Activacion Automatico: funciona sin mantener una tecla mientras CS2 esta en
  primer plano y se cumplen las condiciones de seleccion.

Cerrar el menu con F6 para que actue. Al abrirlo se pausa inmediatamente.
El modo Instalock elimina la transicion del controlador, pero usa eventos de
raton relativos: no garantiza llegar exactamente a la cabeza con un unico
evento. La respuesta efectiva depende de la sensibilidad y de la entrada que
acepte CS2. El punto es estimado a partir de los pies, no un hueso real.

## Autodisparo

En Disparo, activar Activar autodisparo. Puede utilizarse sin activar el
movimiento de Autoapuntado. Comparte radio, punto, alcance y activacion.

- Intervalo: 50-1000 ms entre clics, 150 ms por defecto.
- Tolerancia: 1-10 px alrededor del punto estimado, 3 px por defecto.
- Dispara solo cuando una muestra confirma que ese punto de un enemigo esta
  alineado con el centro. No dispara suponiendo que el movimiento previo acerto.
- Cada clic incluye pulsacion y liberacion. Se recupera una liberacion pendiente
  si Windows acepta una secuencia parcial.
- No genera clics mientras detecta el boton izquierdo ya pulsado manualmente.
- El contador muestra clics enviados, no impactos ni balas confirmadas.

Autoapuntado y autodisparo estan desactivados por defecto. La activacion
inicial es Mantener tecla. Se pausan con el menu abierto, fuera del juego,
con el jugador local muerto, sin matriz valida o con datos de mas de 250 ms.
No comprueban paredes ni oclusion. Solo seleccionan enemigos vivos/no dormidos.

## Triggerbot: tu apuntas, el programa solo dispara

1. Abrir el menu con F6 y entrar en Triggerbot.
2. Marcar Activar Triggerbot. La activacion inicial es Automatico.
3. Cerrar el menu con F6 y colocar la mira manualmente en el lugar deseado.
4. Dispara cuando el identificador de objetivo del juego corresponde a un
   enemigo vivo conocido. El modo no genera movimiento de raton.

Retardo 0-250 ms (20 ms iniciales) e intervalo 50-1000 ms (150 ms iniciales).
Tambien permite Mantener tecla y elegir Alt, boton derecho, Shift o laterales.
Para disparar sin retardo adicional, elegir 0 ms; siguen existiendo los tiempos
de muestreo, frame, entrada y respuesta del juego.

Tiene prioridad sobre Autoapuntado/Instalock y Autodisparo mientras esta
activado: esas opciones quedan pausadas, aunque sus preferencias se conserven.
No utiliza el radio ni el punto cabeza/torso del autoapuntado. El alcance de
Visuales sigue aplicandose cuando hay posicion local.

Descarta aliados, muertos, al jugador local, indices invalidos y objetivos que
no coinciden con jugadores del snapshot. Se pausa con el menu abierto, fuera
de CS2, sin vida local o con datos caducados. Antes de cada clic vuelve a leer
el objetivo, su vida y equipo. Cada clic lleva pulsacion y liberacion.

La seleccion usa m_iIDEntIndex del esquema del juego, no solo la posicion
proyectada del overlay. Depende de que ese campo sea compatible y este
actualizado; no hay una traza propia de visibilidad ni prueba de humo/paredes.
El campo nuevo se mantiene en src/trigger.hpp; offsets.hpp no se ha modificado.
En el menu puede consultarse si la lectura del objetivo esta disponible.
## Visuales y preferencias

Cajas, nombres, vida, colores RGBA, grosor, texto, equipos y distancias siguen
disponibles. El selector de aliados del ESP no cambia los enemigos elegidos
por las asistencias. El interruptor general del overlay pausa las funciones.

El alcance de Visuales se aplica tambien a las asistencias cuando hay posicion
local. Cero significa sin limite. Sin posicion local no se aplica el alcance.
La distancia usa 0.0254 m/unidad aproximados y el origen del pawn local; en
observador puede diferir de la camara.

Preferencias en cs2esp.ini, junto al exe; guardado tras 1.5 s sin cambios,
al cerrar el menu y al salir. Se validan valores y se reemplaza el archivo
mediante un temporal. No se incluye configuracion personal en el ZIP.
Logs desactivados por defecto, activables en Sistema, hasta 4 MB por archivo
mas una copia anterior cs2esp.log.1. Trazas detalladas una vez por segundo.

## Prueba local

En la consola:

```text
map de_dust2
bot_add
bot_add
bot_add
```

## Compilacion y pruebas

```powershell
.\build-msvc.ps1
.\test-msvc.ps1
```

Solo MSVC x64 Release, C++17, /W4 /WX, NDEBUG y sin DIAG.
CMakeLists.txt se mantiene, pero el generador no reconoce esta instalacion de
VS2026; se usa el script MSVC. Las pruebas no abren CS2 ni mueven/disparan el
raton del usuario: usan memoria propia y una ventana D3D oculta.

Ejecutable: build/x64/Release/cs2esp.exe.
Objetos: build/obj/x64/Release. Registros: build/logs/x64/Release.
Distribucion extraida: dist/cs2esp. ZIP unico: dist/cs2esp-x64-Release.zip.
Requiere runtime Microsoft Visual C++ x64 y las bibliotecas Windows
D3DCOMPILER_47.dll y dcomp.dll. No se incluyen instaladores.

## Tabla de fallos

| Sintoma | Comprobacion |
| --- | --- |
| F6 no abre menu | CS2 debe estar en primer plano; algunos teclados requieren Fn+F6. |
| Overlay invisible | Usar ventana sin bordes; revisar minimizado y foco. |
| Sin cajas | Selector de equipos, matriz/client.dll y lecturas de Sistema. |
| Cajas en muertos | m_bDormant / m_iHealth. |
| Access denied | Ejecutar como administrador. |
| No apunta/dispara | Interruptores, activacion, menu cerrado, radio, equipo, vida local y foco. |
| No envia entrada | Comprobar permisos; la aplicacion receptora puede no aceptar SendInput. |
| Instalock no centra exactamente | El movimiento relativo depende de sensibilidad; cabeza estimada sin huesos. |
| No se guarda | Mensaje Guardar y permisos de la carpeta. |

## Validacion

0 errores, 0 warnings y PE32+ x64 confirmado. 54 comprobaciones automaticas
superadas; capturas reales de la interfaz con datos ficticios revisadas.
No se verifico el resultado de apuntado/disparo en una partida real.

Ajuste actual: centro de cabeza/cuello a 64 unidades sobre los pies (antes 72).
Afecta al autoapuntado y a Instalock; el punto de torso y las cajas no cambian.



## Clonar el proyecto

ImGui se conserva como submodulo fijado al commit verificado durante el build.

```powershell
git clone --recurse-submodules https://github.com/k0alita/cs2-esp.git
cd cs2-esp
.\build-msvc.ps1
```

Para una copia clonada sin los submodulos:

```powershell
git submodule update --init --recursive
```

Los archivos de codigo, pruebas y documentacion se versionan. Los binarios,
ZIP de distribucion, objetos, logs y preferencias locales se excluyen de Git.
