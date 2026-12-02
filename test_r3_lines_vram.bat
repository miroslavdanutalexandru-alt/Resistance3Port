@echo off
rem R3 test (branch wip/r3-lines-vram): black lines on the ground above 1x, and video memory that keeps growing.
rem Uses this folder's build with your normal settings, saves and game files from D:\Games\Resistance3Port.
rem Set Render resolution to 2x or higher in the launcher first (this test only matters above 1x).
rem   test_r3_lines_vram.bat       new (both fixes on, VRAM line in logs\run.log every 5 s)
rem   test_r3_lines_vram.bat old   old behaviour, for comparison (same VRAM line)
rem Check: play 10+ minutes in Haven: no black lines on the ground, no noisy rows at the bottom / right edge while
rem turning; shadows and lens flares look as before. Afterwards the "[rsx] VRAM" lines in logs\run.log should level off.
setlocal
set "MAIN=D:\Games\Resistance3Port"
cd /d "%~dp0"
if not exist build\Resistance3.exe (echo build\Resistance3.exe missing - build this worktree first. & pause & exit /b 1)
if not exist game mkdir game
if not exist game\EBOOT.elf copy /y "%MAIN%\game\EBOOT.elf" game\ >nul
if not exist settings.bat if exist "%MAIN%\settings.bat" copy /y "%MAIN%\settings.bat" . >nul
if not exist shadercache if exist "%MAIN%\shadercache" robocopy "%MAIN%\shadercache" shadercache /E /R:0 /W:0 /NJH /NJS /NFL /NDL /NP >nul
if not defined PS3_VFS_ROOT set "PS3_VFS_ROOT=%MAIN%\gamefiles"
set "RSX_VRAM_LOG=1"
if /i "%~1"=="old" (
  set "RSX_SCALE_MIN_DIM=0"
  set "RSX_SCALE_MATCH=0"
  set "RSX_SURFACE_TRIM=0"
)
call run.bat
endlocal
