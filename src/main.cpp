// Entry points for the two build flavours.
//
//   GUI build (-DMLM_GUI, linked with -mwindows): WinMain runs a small Win32
//   window that drives the session pipeline.
//   Console build: main() runs the same pipeline against stdout so behaviour
//   can be checked from scripts and during static analysis runs.

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#include "report.h"
#include "session.h"

namespace {

#ifndef MLM_GUI
SessionOptions optionsFromArgs(int argc, char** argv, bool& console) {
    SessionOptions opt;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--console") {
            console = true;
        } else if (arg == "--resume") {
            opt.resume = true;
        } else if (arg == "--compare") {
            opt.compare = true;
        } else if (arg == "--diagnose") {
            opt.diagnose = true;
        } else if (arg == "--points" && i + 1 < argc) {
            opt.pointCount = std::atoi(argv[++i]);
        } else if (arg == "--start" && i + 1 < argc) {
            opt.startM = std::atof(argv[++i]);
        } else if (arg == "--end" && i + 1 < argc) {
            opt.endM = std::atof(argv[++i]);
        } else if (arg == "--power" && i + 1 < argc) {
            opt.powerW = std::atof(argv[++i]);
        }
    }
    return opt;
}
#endif  // !MLM_GUI

}  // namespace

#ifdef MLM_GUI

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

constexpr int kIdOpt1 = 2001;
constexpr int kIdOpt2 = 2002;
constexpr int kIdOpt3 = 2003;
constexpr int kIdDistance = 2004;
constexpr int kIdQuit = 2005;
constexpr int kIdOpt4 = 2006;

HWND g_window = nullptr;
HWND g_output = nullptr;
HFONT g_font = nullptr;

double distanceFromWindow(HWND hwnd) {
    char buf[32] = "";
    GetDlgItemTextA(hwnd, kIdDistance, buf, sizeof buf);
    const double d = std::atof(buf);
    return d > 20.0 ? d : 200.0;
}

void showReport(const SessionOptions& opt) {
    std::string report;
    const int rc = runSession(opt, report);
    if (rc != 0) {
        report = "APP ERROR: the session failed (code " + std::to_string(rc) +
                 ")\r\n" + report;
    }
    std::string text;
    for (size_t i = 0; i < report.size(); ++i) {
        if (report[i] == '\n') {
            text += "\r\n";
        } else {
            text += report[i];
        }
    }
    SetWindowTextA(g_output, text.c_str());
    // Scroll the report pane to the end so the newest content is visible.
    const int len = GetWindowTextLengthA(g_output);
    SendMessageA(g_output, EM_SETSEL, static_cast<WPARAM>(len),
                 static_cast<LPARAM>(len));
    SendMessageA(g_output, EM_SCROLLCARET, 0, 0);
}

void createControls(HWND hwnd, HINSTANCE inst) {
    g_font = CreateFontA(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");

    HWND b1 = CreateWindowA("BUTTON", "1) Fresh survey",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 12, 12, 150,
                            30, hwnd, reinterpret_cast<HMENU>(kIdOpt1), inst,
                            nullptr);
    HWND b2 = CreateWindowA("BUTTON", "2) Resume saved",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 170, 12, 150,
                            30, hwnd, reinterpret_cast<HMENU>(kIdOpt2), inst,
                            nullptr);
    HWND b3 = CreateWindowA("BUTTON", "3) Compare previous",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 328, 12, 170,
                            30, hwnd, reinterpret_cast<HMENU>(kIdOpt3), inst,
                            nullptr);
    HWND b4 = CreateWindowA("BUTTON", "4) Diagnose the comparison",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 12, 48,
                            250, 30, hwnd,
                            reinterpret_cast<HMENU>(kIdOpt4), inst, nullptr);
    HWND quit = CreateWindowA("BUTTON", "Quit",
                              WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 506, 12,
                              80, 30, hwnd,
                              reinterpret_cast<HMENU>(kIdQuit), inst, nullptr);
    HWND label = CreateWindowA("STATIC", "Far distance (m):",
                               WS_CHILD | WS_VISIBLE, 594, 18, 172, 24, hwnd,
                               nullptr, inst, nullptr);
    HWND dist = CreateWindowA("EDIT", "200",
                              WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER,
                              770, 14, 90, 26, hwnd,
                              reinterpret_cast<HMENU>(kIdDistance), inst,
                              nullptr);
    g_output =
        CreateWindowA("EDIT", "Ready.\n",
                      WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                          ES_MULTILINE | ES_READONLY | ES_AUTOHSCROLL,
                      12, 86, 824, 486, hwnd, reinterpret_cast<HMENU>(1), inst,
                      nullptr);

    HWND* controls[] = {&b1, &b2, &b3, &b4, &quit, &dist};
    for (HWND* ctrl : controls) {
        SendMessageA(*ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    }
    SendMessageA(label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    SendMessageA(g_output, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            const CREATESTRUCTA* cs = reinterpret_cast<const CREATESTRUCTA*>(lp);
            createControls(hwnd, cs->hInstance);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case kIdOpt1: {
                    SessionOptions opt;
                    opt.endM = distanceFromWindow(hwnd);
                    showReport(opt);
                    return 0;
                }
                case kIdOpt2: {
                    SessionOptions opt;
                    opt.resume = true;
                    showReport(opt);
                    return 0;
                }
                case kIdOpt3: {
                    SessionOptions opt;
                    opt.compare = true;
                    opt.endM = distanceFromWindow(hwnd);
                    showReport(opt);
                    return 0;
                }
                case kIdOpt4: {
                    SessionOptions opt;
                    opt.diagnose = true;
                    opt.endM = distanceFromWindow(hwnd);
                    showReport(opt);
                    return 0;
                }
                case kIdQuit:
                    DestroyWindow(hwnd);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    WNDCLASSA wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = "MLMTrainingWindow";
    RegisterClassA(&wc);

    g_window = CreateWindowA(
        wc.lpszClassName, "MLM EM exposure - Parasoft training project",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 880, 640, nullptr,
        nullptr, instance, nullptr);
    ShowWindow(g_window, show);
    UpdateWindow(g_window);

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    shutdownRecoveredSets();
    if (g_font) DeleteObject(g_font);
    return static_cast<int>(msg.wParam);
}

#else

namespace {

int runAndReport(const SessionOptions& opt) {
    std::string report;
    const int rc = runSession(opt, report);
    std::fputs(report.c_str(), stdout);
    std::fflush(stdout);
    if (rc != 0) {
        std::fputs("the session ended with an error (see the report above)\n",
                   stderr);
    }
    shutdownRecoveredSets();
    return rc;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        bool console = false;
        const SessionOptions opt = optionsFromArgs(argc, argv, console);
        if (!console) {
            std::fputs("usage: mlm-console            (menu with options 1..4)\n"
                       "       mlm-console --console [--points N] [--start M] "
                       "[--end M] [--power W] [--resume] [--compare] [--diagnose]\n",
                       stdout);
            return 2;
        }
        return runAndReport(opt);
    }

    std::puts("MLM EM exposure - Parasoft training project");
    std::puts("  1) Fresh survey from the transmitter");
    std::puts("  2) Resume the saved survey");
    std::puts("  3) Compare with the previous session");
    std::puts("  4) Show why the comparison was refused");
    std::fputs("choose 1 to 4: ", stdout);

    std::string line;
    if (!std::getline(std::cin, line)) {
        return 2;
    }

    SessionOptions opt;
    if (!line.empty() && line[0] == '1') {
        std::fputs("far distance from the transmitter in metres [default 200]: ",
                   stdout);
        std::string distLine;
        if (std::getline(std::cin, distLine)) {
            const double d = std::atof(distLine.c_str());
            if (d > 20.0) opt.endM = d;
        }
    } else if (!line.empty() && line[0] == '2') {
        opt.resume = true;
    } else if (!line.empty() && line[0] == '3') {
        opt.compare = true;
    } else if (!line.empty() && line[0] == '4') {
        opt.diagnose = true;
    } else {
        std::puts("unknown option - nothing to do");
        return 2;
    }
    return runAndReport(opt);
}

#endif
