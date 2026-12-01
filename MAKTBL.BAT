@echo off
rem Generate all default external SBCS/DBCS mapping files.
python tools\gen_tbl.py --out TBL --sbcs all --dbcs all --max-code-len 4
if errorlevel 1 goto failed
python tools\gen_registry.py TBL\ENCODING.TXT TBLREG.C
if errorlevel 1 goto failed
python tools\test_tbl.py TBL
if errorlevel 1 goto failed
echo External TBL generation and Python validation completed.
goto end
:failed
echo External TBL generation or validation failed.
exit 1
:end
