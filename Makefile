# MLM-training: EM exposure calculator used for Parasoft flow-analysis training.
#
# Targets:
#   all            build bin/mlm.exe (Win32 GUI) and bin/mlm-console.exe
#   run            start the GUI
#   demo           console fresh run, then a resumed run (the resumed run may crash;
#                  that is intentional, see README.md)
#   sanitized      build bin-asan/mlm-asan{,-console}.exe with AddressSanitizer +
#                  UndefinedBehaviorSanitizer so trainees can also catch the
#                  seeded defects at runtime
#   demo-sanitized run the sanitized console binary over the four scenarios
#   bdf            regenerate em-test.bdf, the Parasoft C/C++test build data
#                  file (trace the normal build with cpptesttrace; set
#                  CPPTESTTRACE to your C++test install if it differs)
#   clean          remove bin/ and bin-asan/
#
# Built with MinGW g++ on Windows (C:\MinGW\bin\make or mingw32-make).
# The sanitized target uses the clang64 toolchain from the same MSYS2
# installation, because the MinGW gcc has no AddressSanitizer runtime.

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc

GUI_LIBS     := -lgdi32 -luser32 -lshell32
CONSOLE_LIBS :=

BIN  := bin
SRCS := src/physics.cpp src/session.cpp src/report.cpp
OBJS := $(patsubst src/%.cpp,$(BIN)/%.o,$(SRCS))

# Sanitizer build: same sources, built with the clang64 toolchain (the MinGW
# gcc in ucrt64 has no AddressSanitizer runtime in MSYS2; clang64's
# compiler-rt package ships it). The ASan runtime DLL is copied next to the
# executables so they run without changing PATH.
SAN_BIN        := bin-asan
SAN_OBJS       := $(patsubst src/%.cpp,$(SAN_BIN)/%.o,$(SRCS))
SAN_CXX        ?= C:/msys64/clang64/bin/clang++
SAN_FLAGS      := -fsanitize=address,undefined -fno-omit-frame-pointer -stdlib=libc++
SAN_RUNTIMEDLLS := libclang_rt.asan_dynamic-x86_64.dll libc++.dll
SAN_BIN_WIN    := $(subst /,\,$(SAN_BIN))
SAN_CXXDIR_WIN := $(subst /,\,$(patsubst %/,%,$(dir $(SAN_CXX))))

.PHONY: all run menu demo sanitized demo-sanitized bdf clean

# Parasoft C/C++test build-data generation. Override on the command line if
# C++test is installed elsewhere, e.g.:
#   make bdf CPPTESTTRACE=D:/tools/cpptest/bin/cpptesttrace.exe
CPPTESTTRACE ?= C:\parasoft-standalone-2026_2\cpptest\bin\cpptesttrace.exe
BDF          := em-test.bdf

all: $(BIN)/mlm.exe $(BIN)/mlm-console.exe

$(BIN)/mlm.exe: $(OBJS) $(BIN)/main-gui.o
	$(CXX) $^ -o $@ -mwindows $(GUI_LIBS)

$(BIN)/mlm-console.exe: $(OBJS) $(BIN)/main-cli.o
	$(CXX) $^ -o $@ $(CONSOLE_LIBS)

$(BIN)/main-gui.o: src/main.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -DMLM_GUI -c $< -o $@

$(BIN)/main-cli.o: src/main.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN)/%.o: src/%.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN):
	@if not exist $(BIN) mkdir $(BIN)

run: $(BIN)/mlm.exe
	$(BIN)\mlm.exe

menu: $(BIN)/mlm-console.exe
	$(BIN)\mlm-console.exe

demo: $(BIN)/mlm-console.exe
	$(BIN)\mlm-console.exe --console
	-$(BIN)\mlm-console.exe --console --resume --compare
	@echo demo finished - the resumed run crashed on purpose, see README.md

sanitized: $(SAN_BIN)/mlm-asan.exe $(SAN_BIN)/mlm-asan-console.exe

$(SAN_BIN)/mlm-asan.exe: $(SAN_OBJS) $(SAN_BIN)/main-gui.o | $(SAN_BIN)
	$(SAN_CXX) $(SAN_FLAGS) $^ -o $@ -mwindows $(GUI_LIBS)
	@for %%D in ($(SAN_RUNTIMEDLLS)) do @if exist "$(SAN_CXXDIR_WIN)\%%D" copy /y "$(SAN_CXXDIR_WIN)\%%D" "$(SAN_BIN_WIN)" >nul

$(SAN_BIN)/mlm-asan-console.exe: $(SAN_OBJS) $(SAN_BIN)/main-cli.o | $(SAN_BIN)
	$(SAN_CXX) $(SAN_FLAGS) $^ -o $@ $(CONSOLE_LIBS)
	@for %%D in ($(SAN_RUNTIMEDLLS)) do @if exist "$(SAN_CXXDIR_WIN)\%%D" copy /y "$(SAN_CXXDIR_WIN)\%%D" "$(SAN_BIN_WIN)" >nul

$(SAN_BIN)/main-gui.o: src/main.cpp | $(SAN_BIN)
	$(SAN_CXX) $(CXXFLAGS) $(SAN_FLAGS) -DMLM_GUI -c $< -o $@

$(SAN_BIN)/main-cli.o: src/main.cpp | $(SAN_BIN)
	$(SAN_CXX) $(CXXFLAGS) $(SAN_FLAGS) -c $< -o $@

$(SAN_BIN)/%.o: src/%.cpp | $(SAN_BIN)
	$(SAN_CXX) $(CXXFLAGS) $(SAN_FLAGS) -c $< -o $@

$(SAN_BIN):
	@if not exist $(SAN_BIN) mkdir $(SAN_BIN)

demo-sanitized: $(SAN_BIN)/mlm-asan-console.exe
	-$(SAN_BIN_WIN)\mlm-asan-console.exe --console
	-$(SAN_BIN_WIN)\mlm-asan-console.exe --console --resume
	-$(SAN_BIN_WIN)\mlm-asan-console.exe --console --compare
	-$(SAN_BIN_WIN)\mlm-asan-console.exe --console --diagnose
	@echo sanitized demo finished - the sanitizer reports above are intentional, see README.md

bdf:
	-@if exist $(BDF) del $(BDF)
	"$(CPPTESTTRACE)" --cpptesttraceOutputFile=$(BDF) --cpptesttraceProjectName=EM-test $(MAKE) clean all
	@echo $(BDF) written - import it into C/C++test (see README.md)

clean:
	@if exist $(BIN) rmdir /s /q $(BIN)
	@if exist $(SAN_BIN) rmdir /s /q $(SAN_BIN)
