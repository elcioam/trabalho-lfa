@echo off
setlocal
rem Usa a pasta do lancador mesmo quando ele e aberto pelo Explorador.
cd /d "%~dp0"
where cmake >nul 2>&1
if errorlevel 1 goto setup_error
where gcc >nul 2>&1
if errorlevel 1 goto setup_error
echo Preparando a versao de terminal em C...
rem Compila apenas o terminal, sem o servidor web e sem instrumentacao de memoria.
cmake -S . -B build-cli -G "MinGW Makefiles" -DLFA_BUILD_WEB=OFF -DLFA_MEMORY_TESTS=OFF
if errorlevel 1 goto build_error
cmake --build build-cli --target automatos-cli -j 4
if errorlevel 1 goto build_error
cls
"build-cli\automatos-cli.exe" %*
set "LFA_EXIT=%errorlevel%"
if not "%LFA_EXIT%"=="0" pause
exit /b %LFA_EXIT%
:setup_error
echo.
echo Instale GCC/MinGW e CMake e adicione-os ao PATH.
echo As instrucoes estao em README.md.
pause
exit /b 1
:build_error
echo.
echo Nao foi possivel compilar. Confira a mensagem acima.
pause
exit /b 1
