@echo off
setlocal
call "D:\visual studio community\community\VC\Auxiliary\Build\vcvars64.bat" >nul
set CMAKE_EXE=D:\visual studio community\community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
set NINJA_EXE=D:\visual studio community\community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe
if not exist "F:\GalStudio\Editor\build\CMakeCache.txt" (
  "%CMAKE_EXE%" -S "F:\GalStudio\Editor" -B "F:\GalStudio\Editor\build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM="%NINJA_EXE%" -DCMAKE_PREFIX_PATH=F:/Qt/6.8.3/msvc2022_64
  if errorlevel 1 exit /b 1
)
"%CMAKE_EXE%" --build "F:\GalStudio\Editor\build" --config Release
