@echo off
rem R3 perf A/B: RSX_TEX_EXPIRY_FAST (render thread) + job 411 native MT seed kernel (R3_NATIVE_JOBS_MTSEED)
rem   + job 408 physics solver row loop kernel (R3_NATIVE_JOBS_PGS) + job kernel LS clear (R3_NATIVE_JOBS_LSCLEAR, default on).
rem Play the same spot (e.g. the Haven diner) for about a minute.
rem   test_r3_perf.bat      = new code
rem   test_r3_perf.bat old  = old code (RSX_TEX_EXPIRY_FAST=0, R3_NATIVE_JOBS_MTSEED=0, R3_NATIVE_JOBS_PGS=0, R3_NATIVE_JOBS_LSCLEAR=0)
rem Check the log in logs\:
rem   - "[native-jobs] mt_seed (LS 0xD2B0) native ON" and "[native-jobs] pgs_rows (LS 0x1C90) native ON"
rem     and "[native-jobs] ls_clear (LS 0x3F8C0) native ON" (pgs_rows appears once physics runs), and NO "MISMATCH" / "DISABLED" line
rem     (the self-check compares every 64th call here; R3_NATIVE_JOBS_STATS=1 prints counters "check ok=N BAD=0").
rem   - [r2rsx-prof] us/draw and [thrcpu] SPU-thread CPU vs the "old" log. The picture must be identical.
setlocal
set R2_RSX_PROF=1
set PORT_HITCH_LOG=1
set R3_NATIVE_JOBS_CHECK=64
set R3_NATIVE_JOBS_STATS=1
if /i "%~1"=="old" (
  set RSX_TEX_EXPIRY_FAST=0
  set R3_NATIVE_JOBS_MTSEED=0
  set R3_NATIVE_JOBS_PGS=0
  set R3_NATIVE_JOBS_LSCLEAR=0
) else (
  set RSX_TEX_EXPIRY_FAST=1
  set R3_NATIVE_JOBS_MTSEED=1
  set R3_NATIVE_JOBS_PGS=1
  set R3_NATIVE_JOBS_LSCLEAR=1
)
echo RSX_TEX_EXPIRY_FAST=%RSX_TEX_EXPIRY_FAST% R3_NATIVE_JOBS_MTSEED=%R3_NATIVE_JOBS_MTSEED% R3_NATIVE_JOBS_PGS=%R3_NATIVE_JOBS_PGS% R3_NATIVE_JOBS_LSCLEAR=%R3_NATIVE_JOBS_LSCLEAR% R3_NATIVE_JOBS_CHECK=%R3_NATIVE_JOBS_CHECK%
call "%~dp0run.bat"
endlocal