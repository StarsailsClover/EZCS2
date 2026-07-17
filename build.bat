@echo off
chcp 65001
setlocal

echo ==========================================
echo EZCS2 Build Script
echo ==========================================

:: 查找VS安装路径
set "VS_PATH=C:\Program Files\Microsoft Visual Studio\18\Community"

if not exist "%VS_PATH%" (
    echo Error: Visual Studio not found at %VS_PATH%
    echo Please update VS_PATH in this script
    exit /b 1
)

:: 设置VC环境
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" || (
    call "%VS_PATH%\Common7\Tools\VsDevCmd.bat" -arch=x64
)

:: 创建构建目录
if not exist "build" mkdir build
cd build

:: 清理旧缓存
del /f CMakeCache.txt 2>nul
rmdir /s /q CMakeFiles 2>nul

:: 运行CMake
echo.
echo Configuring with CMake...
cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release

if errorlevel 1 (
    echo.
    echo CMake configuration failed. Trying with MSBuild generator...
    cmake .. -G "Visual Studio 17 2022" -A x64
)

:: 编译
echo.
echo Building project...
cmake --build . --config Release

if errorlevel 1 (
    echo.
    echo Build failed!
    exit /b 1
)

echo.
echo ==========================================
echo Build successful!
echo Output: build\bin\Release\EZCS2.exe
echo ==========================================

cd ..

endlocal