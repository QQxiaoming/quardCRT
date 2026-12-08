@echo off
setlocal

cd /d "%~dp0"
set "ROOT=%CD%"

if exist output rmdir /s /q output
if exist libssh2-1.11.0 rmdir /s /q libssh2-1.11.0
if exist openssl-3.1.4 rmdir /s /q openssl-3.1.4

tar -xzvf openssl-3.1.4.tar.gz
if errorlevel 1 exit /b 1
cd /d "%ROOT%\openssl-3.1.4"
perl Configure VC-WIN64A no-asm no-tests shared --prefix="%ROOT%\output" --openssldir="%ROOT%\output" --libdir=lib
if errorlevel 1 exit /b 1
nmake
if errorlevel 1 exit /b 1
nmake install_sw
if errorlevel 1 exit /b 1

cd /d "%ROOT%"
tar -xzvf libssh2-1.11.0.tar.gz
if errorlevel 1 exit /b 1
cd /d "%ROOT%\libssh2-1.11.0"

cmake -S . -B build-release -G "NMake Makefiles" ^
	-DCRYPTO_BACKEND=WinCNG ^
	-DBUILD_SHARED_LIBS=ON ^
	-DBUILD_STATIC_LIBS=ON ^
	-DBUILD_EXAMPLES=OFF ^
	-DBUILD_TESTING=OFF ^
	-DCMAKE_BUILD_TYPE=Release ^
	-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL ^
	-DCMAKE_INSTALL_PREFIX="%ROOT%\output"
if errorlevel 1 exit /b 1

cmake --build build-release --target install
if errorlevel 1 exit /b 1
