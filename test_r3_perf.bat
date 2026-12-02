@echo off
rem R3 RSX per-draw CPU A/B (RSX_TEX_EXPIRY_FAST). Play the same spot (e.g. the Haven diner) for about a minute.
rem   test_r3_perf.bat      = new code (default)
rem   test_r3_perf.bat old  = old code (RSX_TEX_EXPIRY_FAST=0)
rem Compare the [r2rsx-prof] lines (us/draw, "resolve" / texture env) in the two logs\ files. The picture must be identical.
setlocal
set R2_RSX_PROF=1
set PORT_HITCH_LOG=1
if /i "%~1"=="old" (set RSX_TEX_EXPIRY_FAST=0) else (set RSX_TEX_EXPIRY_FAST=1)
echo RSX_TEX_EXPIRY_FAST=%RSX_TEX_EXPIRY_FAST%
call "%~dp0run.bat"
endlocal
