@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul 2>&1
cd /d C:\Users\diogo\Claude\Skyrim\Mods\DialogueAutoTranslator\native\tests
cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src held_lang.cpp ..\src\LanguageGate.cpp /Fe:held_lang.exe || exit /b 1
.\held_lang.exe
cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src gate_test.cpp ..\src\LanguageGate.cpp /Fe:gate_test.exe >nul && .\gate_test.exe | tail -1
cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src option_test.cpp ..\src\LanguageGate.cpp /Fe:option_test.exe >nul && .\option_test.exe | findstr /c:"falha"
cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src postedit_test.cpp ..\src\PostEdit.cpp /Fe:postedit_test.exe >nul && .\postedit_test.exe
