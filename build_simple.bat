@echo off
chcp 65001 >nul
echo ==========================================
echo EZCS2 Build Script
echo ==========================================
echo.

:: 检查VS安装
set "VS_PATH=C:\Program Files\Microsoft Visual Studio\18\Community"
if not exist "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" (
    echo Error: Visual Studio not found at %VS_PATH%
    echo Please install Visual Studio 2022 with C++ workload
    pause
    exit /b 1
)

:: 设置环境
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
    echo Error: Failed to setup VS environment
    pause
    exit /b 1
)

echo VS Environment configured.
echo.

:: 创建构建目录
cd /d "%~dp0"
if not exist "build" mkdir build
cd build

:: 清理旧缓存
echo Cleaning old cache...
del /f CMakeCache.txt 2>nul
rmdir /s /q CMakeFiles 2>nul

:: 运行CMake
echo Running CMake...
cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 (
    echo.
    echo CMake configuration failed!
    echo Trying with Ninja...
    cmake .. -G "Ninja" -DCMAKE_BUILD_TYPE=Release
    if errorlevel 1 (
        echo CMake failed again. Please check dependencies.
        pause
        exit /b 1
    )
)

echo.
echo Building project...
cmake --build . --config Release --parallel
if errorlevel 1 (
    echo.
    echo Build failed!
    pause
    exit /b 1
)

echo.
echo ==========================================
echo Build successful!
echo.
echo Output: build\bin\EZCS2.exe
echo.
echo Next steps:
echo 1. Copy config\gamestate_integration_ezcs2.cfg to CS2 cfg folder
echo 2. Run EZCS2.exe as Administrator
echo 3. Open http://localhost:8081 in browser for dashboard
echo ==========================================

cd ..
pause