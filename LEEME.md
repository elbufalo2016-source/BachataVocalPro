# Bachata Vocal Pro (versión 0.1)

## Compilar sin instalar nada (GitHub)
1. Crea un repositorio en github.com y sube TODO el contenido de esta carpeta, incluida `.github`
   (es una carpeta oculta: en Mac se muestra con Cmd+Shift+punto).
2. Entra en la pestaña Actions y espera a que termine "Compilar plugin".
3. Descarga el archivo de Windows o macOS.

## Compilar en tu computadora
Necesitas CMake, Git y Visual Studio 2022 (Windows) o Xcode (Mac):

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## Instalar
- Windows VST3: C:\Program Files\Common Files\VST3
- Mac VST3: /Library/Audio/Plug-Ins/VST3
- Mac AU: /Library/Audio/Plug-Ins/Components

La versión de Mac no está firmada ni notarizada: macOS puede bloquearla.
Para distribuirla o venderla necesitas una cuenta de Apple Developer y revisar la licencia de JUCE.
