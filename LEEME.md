# TEN TEAM – TEN DRAGON FIRE (etapa 1)

## Obtener el VST3 con GitHub (sin instalar nada)
1. Sube el CONTENIDO de esta carpeta a la raíz de un repositorio nuevo, incluida `.github`.
2. Abre Actions > "Compilar VST3 Windows" y espera a que termine en verde.
3. Descarga el artefacto TEN-DRAGON-FIRE-VST3 y descomprímelo.

## Compilar en tu PC
Instala Visual Studio 2022 (Desarrollo para escritorio con C++), CMake y Git. En la carpeta:

    cmake -B build -A x64
    cmake --build build --config Release

## Instalar en FL Studio
1. Copia la carpeta `TEN DRAGON FIRE.vst3` a `C:\Program Files\Common Files\VST3\`.
2. Options > Manage plugins > Find installed plugins.
3. Añádelo desde Channel rack > +.

## Uso
NUEVA MELODÍA crea las 4 pistas; GENERAR solo la de la pestaña activa.
En el piano roll: clic crea, arrastrar mueve, clic derecho borra.
ARRASTRAR MIDI lleva la pista activa al Piano Roll; EXPORTAR MIDI guarda las 4.
La salida MIDI en vivo requiere configurar puertos en el wrapper de FL; el arrastre es la vía fiable.

## Pendiente
Contrapunto, arpegios, edición de duración y velocidad por nota, sincronía con el transporte de FL,
dragones/llamas animados y perillas metálicas propias.
