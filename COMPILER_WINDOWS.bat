@echo off
REM Ring Think (NINE HANDS | DSP) - compilation locale du VST3 sous Windows
REM Prerequis : Visual Studio 2022 (charge "Developpement Desktop en C++"), CMake 3.22+ et Git dans le PATH.
REM Le premier lancement telecharge JUCE 8.0.15 (connexion Internet necessaire, ~5 min).
cd /d "%~dp0"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --target RingThingSSB_VST3 || goto :err
echo.
echo Termine. Le plugin est ici :
echo   %~dp0build\RingThingSSB_artefacts\Release\VST3\Ring Think.vst3
echo Copiez "Ring Think.vst3" dans C:\Program Files\Common Files\VST3\ puis relancez le scan des plugins de Reaper.
pause
exit /b 0
:err
echo.
echo ERREUR pendant la compilation (voir les messages ci-dessus).
pause
exit /b 1
