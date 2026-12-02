@echo off
rem Test of wip/r3-native2: Bink motion-block kernels (job 421), geometry cull kernel (job 422) and the job 403/406 wait spin.
rem Runs THIS worktree's build with the game folder of the main install (D:\Games\Resistance3Port).
rem Play the intro / a cutscene movie and some gameplay, then look in D:\Games\Resistance3Port\logs\run.log for:
rem   [native-jobs] ... bink_mc_add / bink_res_add / geom_cull   (calls, native, declined, checked; MISMATCH = bad)
rem   [spu-waitstat] 10s img 403 / img 406           (time blocked, "lr-spin caught")
rem   [spu-sched] / SPU job timing lines              (403/406 run times, for A/B against a run without the spin)
setlocal
set "WT=%~dp0"
set "PORT_GAME_EXE=%WT%build\Resistance3.exe"
if not exist "%PORT_GAME_EXE%" (echo %PORT_GAME_EXE% not built & pause & exit /b 1)

rem task 1: Bink motion-block kernels 8/9 on, self-check the first 8 calls then 1 in 64, counters on
set "R3_NATIVE_JOBS_BINK_MC=1"
rem job 422 triangle cull kernel 10 on
set "R3_NATIVE_JOBS_CULL=1"
set "R3_NATIVE_JOBS_CHECK=64"
set "R3_NATIVE_JOBS_STATS=1"

rem task 2: SPURS lanes spin up to 50 us on a lost-reservation wait before sleeping; per-image wait stats
set "PORT_SPU_LR_SPIN_US=50"
set "PORT_SPU_WAIT_STATS=1"
set "PORT_SPU_SCHED_STATS=1"
set "SPU_JOB_TIMING=1"

rem for the A/B baseline run, set PORT_SPU_LR_SPIN_US=0 above (stats stay on)
call "D:\Games\Resistance3Port\run.bat"
