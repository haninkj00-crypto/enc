@echo off
rem Microsoft C 6.0a, 16-bit real-mode DOS, large memory model.
rem TBL files are external and must be present in the TBL subdirectory.
rem Build/test executable includes TEST.OBJ; production ENC.EXE does not.
rem Build under a staging name. Never delete the last known-good ENC.EXE.
if exist ENCNEW.EXE del ENCNEW.EXE
if exist ENCNEW.MAP del ENCNEW.MAP
if exist ENCNEW.LNK del ENCNEW.LNK
if exist ENCCHK.EXE del ENCCHK.EXE
if exist ENCCHK.MAP del ENCCHK.MAP
if exist ENCCHK.LNK del ENCCHK.LNK

echo Compiling ENC with Microsoft C 6.0a...
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoMAIN.OBJ MAIN.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /DENC_SELFTEST /FoMAINTEST.OBJ MAIN.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoFILEIO.OBJ FILEIO.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoERROR.OBJ ERROR.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoEOL.OBJ EOL.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoCONVERT.OBJ CONVERT.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoRECOVER.OBJ RECOVERY.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoREGISTRY.OBJ REGISTRY.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoCODECIO.OBJ CODECIO.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTBL.OBJ TBL.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTBLREG.OBJ TBLREG.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTEST.OBJ TEST.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoFROMU8.OBJ FROM\UTF8.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoFROMU16.OBJ FROM\UTF16.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTOU8.OBJ TO\UTF8.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTOU16.OBJ TO\UTF16.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoFROMASC.OBJ FROM\ASCII.C
if errorlevel 1 goto failed
CL /AL /G0 /Od /Ze /Lr /c /DET_DOS16 /FoTOASC.OBJ TO\ASCII.C
if errorlevel 1 goto failed

echo Linking self-test executable ENCCHK.EXE...
echo MAINTEST+FILEIO+ERROR+EOL+CONVERT+RECOVER+REGISTRY+CODECIO+TBL+TBLREG+TEST+>ENCCHK.LNK
echo FROMU8+FROMU16+TOU8+TOU16+FROMASC+TOASC>>ENCCHK.LNK
echo ENCCHK.EXE>>ENCCHK.LNK
echo ENCCHK.MAP>>ENCCHK.LNK
echo.>>ENCCHK.LNK
echo ;>>ENCCHK.LNK
LINK /CO /MAP @ENCCHK.LNK
if errorlevel 1 goto failed
if not exist ENCCHK.EXE goto failed

echo Running self-test...
ENCCHK.EXE /TEST
if errorlevel 1 goto failed

echo Linking production ENCNEW.EXE (without self-test code)...
echo MAIN+FILEIO+ERROR+EOL+CONVERT+RECOVER+REGISTRY+CODECIO+TBL+TBLREG+>ENCNEW.LNK
echo FROMU8+FROMU16+TOU8+TOU16+FROMASC+TOASC>>ENCNEW.LNK
echo ENCNEW.EXE>>ENCNEW.LNK
echo ENCNEW.MAP>>ENCNEW.LNK
echo.>>ENCNEW.LNK
echo ;>>ENCNEW.LNK
LINK /CO /MAP @ENCNEW.LNK
if errorlevel 1 goto failed
if not exist ENCNEW.EXE goto failed

rem Refuse to overwrite an existing backup. It may be the user's recovery copy.
if exist ENC.BAK goto backup_exists
if exist ENC.EXE goto backup_old
goto install_new

:backup_old
ren ENC.EXE ENC.BAK
if errorlevel 1 goto install_failed

:install_new
ren ENCNEW.EXE ENC.EXE
if errorlevel 1 goto install_failed
if exist ENC.BAK del ENC.BAK
echo Build, self-test and install completed.
goto end

:backup_exists
echo ENC.BAK already exists; refusing to overwrite it.
goto failed

:install_failed
echo Could not install staged executable; restoring previous ENC.EXE.
if exist ENC.BAK ren ENC.BAK ENC.EXE
goto failed

:failed
echo Build or self-test failed. Existing ENC.EXE was preserved where possible.
if exist ENCNEW.EXE del ENCNEW.EXE
if exist ENCNEW.MAP del ENCNEW.MAP
if exist ENCNEW.LNK del ENCNEW.LNK
if exist ENCCHK.EXE del ENCCHK.EXE
if exist ENCCHK.MAP del ENCCHK.MAP
if exist ENCCHK.LNK del ENCCHK.LNK
goto end

:end
if exist ENCNEW.LNK del ENCNEW.LNK
if exist ENCNEW.MAP del ENCNEW.MAP
if exist ENCCHK.LNK del ENCCHK.LNK
if exist ENCCHK.MAP del ENCCHK.MAP
