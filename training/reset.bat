@echo off
rem Reset the training copy to its initial state so the next class starts
rem from scratch: removes the saved checkpoint (which decides whether menu 2
rem crashes), all build outputs, and any analysis leftovers. Run it from this
rem folder (or via "reset.bat" - it switches to its own folder anyway).

cd /d "%~dp0"

if exist mlm_checkpoint.txt del mlm_checkpoint.txt
if exist bin rmdir /s /q bin
if exist bin-asan rmdir /s /q bin-asan
if exist em-test.bdf del em-test.bdf
if exist c++test_static_problems.txt del c++test_static_problems.txt
if exist src\.parasoft rmdir /s /q src\.parasoft

echo Reset complete: checkpoint and build outputs removed.
echo Next class: run build.bat, then start from menu option 1.
