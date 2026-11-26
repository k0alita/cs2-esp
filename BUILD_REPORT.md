# Informe de entrega — Triggerbot

Fecha: 26 de noviembre de 2026. Raiz: D:\PruebaXD\cs2esp.
Binario final: build/x64/Release/cs2esp.exe.
SHA-256: 0816E27FA9A89447EC7023C10A89BF7E4012553F426BD7C1EC81DE0798252A47.
Distribucion: dist/cs2esp/cs2esp.exe.
ZIP unico: dist/cs2esp-x64-Release.zip.

## Implementacion

Pestana Triggerbot independiente, desactivada por defecto. Activacion inicial
automatica, con opcion de tecla mantenida. Retardo 0-250 ms, intervalo 50-1000 ms.
El modo tiene prioridad sobre el autoapuntado y el autodisparo existentes.
No calcula ni envia movimiento: solo puede generar LEFTDOWN/LEFTUP.
Las preferencias anteriores se conservan y vuelven a actuar al desactivar
Triggerbot si el usuario las tenia activadas.

Lee m_iIDEntIndex del pawn local, valida indice 1..32767 y resuelve el pawn
con la tabla ya corregida (0x70). Exige coincidencia con un jugador conocido,
enemigo y vivo del snapshot. Reinicia el retardo al perder/cambiar objetivo.
Relee indice, entidad, salud local, salud y equipo del enemigo antes de disparar.
Mantiene comprobaciones de foco, menu, vida, antiguedad y boton manual.
No depende de matriz de proyeccion, radio ni altura cabeza/torso para decidir
el objetivo de Triggerbot. Las cajas siguen utilizando su render habitual.

Campo nuevo: kCrosshairEntityOffset=0x370C, src/trigger.hpp.
Fuente primaria consultada: a2x/cs2-dumper output/client_dll.hpp generado
2026-11-24. Los campos existentes m_hPlayerPawn, m_iHealth, m_iTeamNum y
m_pGameSceneNode coinciden con ese esquema. No se ejecuto el dumper ni se
validaron offsets en partida. La compatibilidad del campo nuevo con la sesion
real del usuario todavia requiere prueba.
https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/client_dll.hpp

No se cambio offsets.hpp. SHA-256 intacto:
28FA8E130B936E41DCE4F503B4C341FBC917D724382ED4FE524050A193E52DC5.
El punto de cabeza/cuello de los otros modos permanece en 64 unidades.

## Build y pruebas

Ejecutado ./test-msvc.ps1 -OutputName cs2esp-trigger.exe, salida 0.
MSVC 14.53.36930 Preview Hostx64/x64, C++17 Release /O2 /MD /W4 /WX,
NDEBUG definido y DIAG sin definir. 0 errores y 0 warnings observados.
CMake sigue pendiente de una instalacion reconocida; se utilizo MSVC directamente.

Cabeceras finales de dumpbin:

    8664 machine (x64)
    20B magic # (PE32+)
    2 subsystem (Windows GUI)

54 PASS: se mantienen regresiones anteriores y se prueban lectura/resolucion del
identificador en memoria simulada, limites de indice, aliados/muertos/self,
objetivo desconocido, lectura fallida, retardo/cambio/perdida, cero retardo,
persistencia, valores invalidos y render del modo exclusivo sin entrada real.
Se inspecciono la captura real del menu con datos ficticios.
Las pruebas no abren CS2 ni emiten clics/movimientos al usuario.

Registros: build/logs/x64/Release/build.log y dumpbin-headers.txt;
build/tests/features-build.log y features-result.log.

## Publicacion y limites

Se sustituye la version publicada conservando un unico exe de producto en
build/x64/Release y un unico ZIP de distribucion. Los objetos e imagenes
intermedias permanecen en build/obj; las preferencias/logs personales se conservan.
Se comprueba que el exe del ZIP coincide con el hash del publicado.

No se probo con una partida real. No se garantiza el resultado de SendInput,
la actualizacion inmediata del identificador ni la visibilidad por una traza
independiente. No hay comprobacion propia de humo/paredes. No se escribio
memoria del juego ni se descargaron dependencias.
