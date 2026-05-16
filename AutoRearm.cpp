#ifndef UNICODE
#define UNICODE
#endif

#ifndef _UNICODE
#define _UNICODE
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <dwmapi.h>
#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <random>
#include <string>
#include <thread>

#if defined(__has_include)
#if __has_include("resource.h")
#include "resource.h"
#define HAS_APP_ICON 1
#endif
#endif

#ifndef HAS_APP_ICON
#define HAS_APP_ICON 0
#endif

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")
#endif

#define ID_START        1001
#define ID_STOP         1002
#define ID_APPLY        1003
#define ID_BIND_START   1004
#define ID_BIND_STOP    1005

#define ID_MOUSE        1101
#define ID_CPS          1102
#define ID_JITTER       1103
#define ID_MODE         1104
#define ID_CLICKTYPE    1105

#define HK_START        2001
#define HK_STOP         2002
#define TIMER_MAIN      3001

enum CaptureMode {
    CAPTURE_NONE,
    CAPTURE_START,
    CAPTURE_STOP
};

struct Settings {
    int mouse = 0;       // 0 LMB, 1 RMB, 2 MMB
    int cps = 10;        // 0 = MAX
    int jitter = 0;      // ms
    int mode = 0;        // 0 toggle, 1 hold
    int clickType = 0;   // 0 single, 1 double
    UINT startKey = VK_F6;
    UINT stopKey = VK_F7;
};

static Settings g_settings;
static std::mutex g_mutex;

static std::atomic<bool> g_alive{ true };
static std::atomic<bool> g_clicking{ false };
static std::atomic<bool> g_holdBlocked{ false };

static std::thread g_clickThread;

static HWND g_mouseBox{}, g_cpsEdit{}, g_modeBox{}, g_clickBox{};
static HWND g_bindStartBtn{}, g_bindStopBtn{};
static HFONT g_titleFont{}, g_textFont{}, g_smallFont{};
static HBRUSH g_darkBrush{};

static bool g_hkStartOk = false;
static bool g_hkStopOk = false;

static int g_capture = CAPTURE_NONE;
static std::wstring g_note;

int Clamp(int value, int minValue, int maxValue) {
    return std::max(minValue, std::min(value, maxValue));
}

Settings GetSettings() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_settings;
}

void SetSettings(const Settings& s) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_settings = s;
}

std::wstring KeyName(UINT vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= L'A' && vk <= L'Z') return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= L'0' && vk <= L'9') return std::wstring(1, static_cast<wchar_t>(vk));

    switch (vk) {
    case VK_SPACE: return L"Space";
    case VK_TAB: return L"Tab";
    case VK_RETURN: return L"Enter";
    case VK_BACK: return L"Backspace";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PageUp";
    case VK_NEXT: return L"PageDown";
    case VK_LEFT: return L"Left";
    case VK_RIGHT: return L"Right";
    case VK_UP: return L"Up";
    case VK_DOWN: return L"Down";
    case VK_ESCAPE: return L"Esc";
    case VK_OEM_3: return L"`";
    case VK_OEM_MINUS: return L"-";
    case VK_OEM_PLUS: return L"=";
    case VK_OEM_4: return L"[";
    case VK_OEM_6: return L"]";
    case VK_OEM_5: return L"\\";
    case VK_OEM_1: return L";";
    case VK_OEM_7: return L"'";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_2: return L"/";
    default: return L"VK_" + std::to_wstring(vk);
    }
}

std::wstring MouseName(int value) {
    if (value == 1) return L"ПКМ";
    if (value == 2) return L"СКМ";
    return L"ЛКМ";
}

std::wstring ModeName(int value) {
    return value == 1 ? L"Удержание" : L"Переключатель";
}

std::wstring ClickName(int value) {
    return value == 1 ? L"Двойной" : L"Одинарный";
}

int ReadInt(HWND hwnd, int id, int fallback, int minValue, int maxValue) {
    BOOL ok = FALSE;
    int value = GetDlgItemInt(hwnd, id, &ok, FALSE);
    return Clamp(ok ? value : fallback, minValue, maxValue);
}

long long NowUs() {
    static LARGE_INTEGER freq{};
    static bool ready = false;

    if (!ready) {
        QueryPerformanceFrequency(&freq);
        ready = true;
    }

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);

    return static_cast<long long>((now.QuadPart * 1000000LL) / freq.QuadPart);
}

void Text(HDC hdc, int x, int y, int w, int h, const std::wstring& text, HFONT font, COLORREF color, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    RECT rc{ x, y, x + w, y + h };
    HGDIOBJ oldFont = SelectObject(hdc, font);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    DrawTextW(hdc, text.c_str(), -1, &rc, fmt);

    SelectObject(hdc, oldFont);
}

void Round(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);

    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);

    DeleteObject(brush);
    DeleteObject(pen);
}

void Gradient(HDC hdc, RECT rc, COLORREF top, COLORREF bottom) {
    int height = std::max(1, static_cast<int>(rc.bottom - rc.top));

    for (int y = rc.top; y < rc.bottom; ++y) {
        double t = static_cast<double>(y - rc.top) / height;

        int r = static_cast<int>(GetRValue(top) * (1.0 - t) + GetRValue(bottom) * t);
        int g = static_cast<int>(GetGValue(top) * (1.0 - t) + GetGValue(bottom) * t);
        int b = static_cast<int>(GetBValue(top) * (1.0 - t) + GetBValue(bottom) * t);

        HPEN pen = CreatePen(PS_SOLID, 1, RGB(r, g, b));
        HGDIOBJ oldPen = SelectObject(hdc, pen);

        MoveToEx(hdc, rc.left, y, nullptr);
        LineTo(hdc, rc.right, y);

        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }
}

bool IsForbiddenBind(UINT vk) {
    if (vk >= VK_LBUTTON && vk <= VK_XBUTTON2) return true;

    switch (vk) {
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_CAPITAL:
        return true;
    default:
        return false;
    }
}

void UpdateBindButtons() {
    Settings s = GetSettings();

    std::wstring startText = g_capture == CAPTURE_START ? L"Нажми клавишу..." : L"Старт: " + KeyName(s.startKey);
    std::wstring stopText = g_capture == CAPTURE_STOP ? L"Нажми клавишу..." : L"Стоп: " + KeyName(s.stopKey);

    SetWindowTextW(g_bindStartBtn, startText.c_str());
    SetWindowTextW(g_bindStopBtn, stopText.c_str());
}

void UnregisterHotkeys(HWND hwnd) {
    if (g_hkStartOk) UnregisterHotKey(hwnd, HK_START);
    if (g_hkStopOk) UnregisterHotKey(hwnd, HK_STOP);

    g_hkStartOk = false;
    g_hkStopOk = false;
}

void RegisterHotkeys(HWND hwnd) {
    UnregisterHotkeys(hwnd);

    Settings s = GetSettings();

    if (s.startKey == s.stopKey) {
        g_note = L"Старт и стоп не должны совпадать.";
        return;
    }

    g_hkStartOk = RegisterHotKey(hwnd, HK_START, MOD_NOREPEAT, s.startKey) != 0;
    g_hkStopOk = RegisterHotKey(hwnd, HK_STOP, MOD_NOREPEAT, s.stopKey) != 0;

    if (!g_hkStartOk && !g_hkStopOk) g_note = L"Оба бинда заняты.";
    else if (!g_hkStartOk) g_note = L"Бинд старта занят.";
    else if (!g_hkStopOk) g_note = L"Бинд стопа занят.";
    else g_note.clear();
}

void SetBind(HWND hwnd, UINT vk) {
    if (vk == VK_ESCAPE) {
        g_capture = CAPTURE_NONE;
        g_note = L"Назначение отменено.";
        UpdateBindButtons();
        return;
    }

    if (IsForbiddenBind(vk)) return;

    Settings s = GetSettings();

    if (g_capture == CAPTURE_START && vk == s.stopKey) {
        g_note = L"Эта клавиша уже стоит на стопе.";
        return;
    }

    if (g_capture == CAPTURE_STOP && vk == s.startKey) {
        g_note = L"Эта клавиша уже стоит на старте.";
        return;
    }

    if (g_capture == CAPTURE_START) s.startKey = vk;
    if (g_capture == CAPTURE_STOP) s.stopKey = vk;

    SetSettings(s);

    g_capture = CAPTURE_NONE;
    RegisterHotkeys(hwnd);
    UpdateBindButtons();
}

void ScanBindCapture(HWND hwnd) {
    if (g_capture == CAPTURE_NONE) return;

    for (UINT vk = 1; vk < 256; ++vk) {
        if (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) {
            SetBind(hwnd, vk);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
    }
}

void ApplyUi(HWND hwnd) {
    Settings s = GetSettings();

    s.mouse = Clamp(static_cast<int>(SendMessageW(g_mouseBox, CB_GETCURSEL, 0, 0)), 0, 2);
    s.mode = Clamp(static_cast<int>(SendMessageW(g_modeBox, CB_GETCURSEL, 0, 0)), 0, 1);
    s.clickType = Clamp(static_cast<int>(SendMessageW(g_clickBox, CB_GETCURSEL, 0, 0)), 0, 1);

    s.cps = ReadInt(hwnd, ID_CPS, s.cps, 0, 200000);
    s.jitter = 0;

    SetDlgItemInt(hwnd, ID_CPS, s.cps, FALSE);

    SetSettings(s);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void AddClick(INPUT* inputs, int& count, int mouse) {
    DWORD down = MOUSEEVENTF_LEFTDOWN;
    DWORD up = MOUSEEVENTF_LEFTUP;

    if (mouse == 1) {
        down = MOUSEEVENTF_RIGHTDOWN;
        up = MOUSEEVENTF_RIGHTUP;
    } else if (mouse == 2) {
        down = MOUSEEVENTF_MIDDLEDOWN;
        up = MOUSEEVENTF_MIDDLEUP;
    }

    inputs[count] = {};
    inputs[count].type = INPUT_MOUSE;
    inputs[count++].mi.dwFlags = down;

    inputs[count] = {};
    inputs[count].type = INPUT_MOUSE;
    inputs[count++].mi.dwFlags = up;
}

void SendClicks(const Settings& s, int clicks) {
    INPUT inputs[128]{};
    int count = 0;

    clicks = Clamp(clicks, 1, 32);

    for (int i = 0; i < clicks; ++i) {
        AddClick(inputs, count, s.mouse);
        if (s.clickType == 1) AddClick(inputs, count, s.mouse);
    }

    SendInput(static_cast<UINT>(count), inputs, sizeof(INPUT));
}

bool ShouldClick(const Settings& s) {
    if (s.mode == 0) return g_clicking.load();

    bool keyDown = (GetAsyncKeyState(static_cast<int>(s.startKey)) & 0x8000) != 0;

    if (!keyDown) g_holdBlocked.store(false);
    if (g_holdBlocked.load() && keyDown) return false;

    return g_clicking.load() || keyDown;
}

void ClickLoop() {
    timeBeginPeriod(1);

    std::random_device rd;
    std::mt19937 rng(rd());

    long long nextClick = NowUs();
    int yieldCounter = 0;

    while (g_alive.load()) {
        Settings s = GetSettings();

        if (!ShouldClick(s)) {
            nextClick = NowUs();
            Sleep(1);
            continue;
        }

        if (s.cps == 0) {
            SendClicks(s, s.clickType ? 8 : 16);

            if (++yieldCounter >= 8) {
                yieldCounter = 0;
                Sleep(0);
            }

            continue;
        }

        SendClicks(s, 1);

        int cps = Clamp(s.cps, 1, 200000);
        int interval = std::max(1, 1000000 / cps);

        if (s.jitter > 0) {
            std::uniform_int_distribution<int> dist(-s.jitter * 1000, s.jitter * 1000);
            interval = std::max(1, interval + dist(rng));
        }

        nextClick += interval;

        long long wait = nextClick - NowUs();

        if (wait > 2000) {
            Sleep(static_cast<DWORD>((wait / 1000) - 1));
        }

        while (g_alive.load() && ShouldClick(GetSettings()) && NowUs() < nextClick) {
            Sleep(0);
        }

        if (NowUs() - nextClick > 100000) {
            nextClick = NowUs();
        }
    }

    timeEndPeriod(1);
}

HWND MakeButton(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
    HWND hwnd = CreateWindowExW(
        0,
        L"BUTTON",
        text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x,
        y,
        w,
        h,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr),
        nullptr
    );

    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_textFont), TRUE);
    return hwnd;
}

HWND MakeEdit(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
    HWND hwnd = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"EDIT",
        text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
        x,
        y,
        w,
        h,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr),
        nullptr
    );

    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_textFont), TRUE);
    SendMessageW(hwnd, EM_LIMITTEXT, 6, 0);

    return hwnd;
}

HWND MakeCombo(HWND parent, int id, int x, int y, int w, int h) {
    HWND hwnd = CreateWindowExW(
        0,
        L"COMBOBOX",
        nullptr,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
        x,
        y,
        w,
        h,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr),
        nullptr
    );

    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_textFont), TRUE);
    return hwnd;
}

void AddComboItems(HWND combo, const wchar_t* a, const wchar_t* b, const wchar_t* c = nullptr) {
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(a));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(b));
    if (c) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c));
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
}

void CreateUi(HWND hwnd) {
    g_bindStartBtn = MakeButton(hwnd, ID_BIND_START, L"Старт: F6", 52, 204, 224, 38);
    g_bindStopBtn = MakeButton(hwnd, ID_BIND_STOP, L"Стоп: F7", 52, 252, 224, 38);

    MakeButton(hwnd, ID_START, L"Запуск", 52, 342, 106, 40);
    MakeButton(hwnd, ID_STOP, L"Стоп", 174, 342, 106, 40);
    MakeButton(hwnd, ID_APPLY, L"Применить", 590, 378, 110, 36);

    g_mouseBox = MakeCombo(hwnd, ID_MOUSE, 520, 160, 180, 130);
    g_cpsEdit = MakeEdit(hwnd, ID_CPS, L"10", 520, 216, 180, 30);
    g_modeBox = MakeCombo(hwnd, ID_MODE, 520, 272, 180, 120);
    g_clickBox = MakeCombo(hwnd, ID_CLICKTYPE, 520, 328, 180, 100);

    AddComboItems(g_mouseBox, L"Левая кнопка", L"Правая кнопка", L"Средняя кнопка");
    AddComboItems(g_modeBox, L"Переключатель", L"Удержание");
    AddComboItems(g_clickBox, L"Одинарный", L"Двойной");

    UpdateBindButtons();
}

void Paint(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);

    Gradient(hdc, rc, RGB(0, 0, 0), RGB(15, 15, 15));
    Round(hdc, RECT{ 32, 112, 310, 416 }, RGB(8, 8, 8), RGB(54, 54, 54), 26);
    Round(hdc, RECT{ 340, 112, 728, 416 }, RGB(8, 8, 8), RGB(54, 54, 54), 26);
    Round(hdc, RECT{ 602, 34, 720, 64 }, RGB(10, 10, 10), RGB(72, 72, 72), 15);

    Settings s = GetSettings();
    bool active = ShouldClick(s);
    COLORREF statusFill = active ? RGB(244, 244, 244) : RGB(14, 14, 14);
    COLORREF statusBorder = active ? RGB(244, 244, 244) : RGB(92, 92, 92);
    COLORREF statusText = active ? RGB(0, 0, 0) : RGB(210, 210, 210);

    Text(hdc, 36, 22, 320, 46, L"AutoRearm", g_titleFont, RGB(248, 248, 248));
    Text(hdc, 38, 66, 520, 24, L"минималистичный автокликер с быстрыми биндами", g_textFont, RGB(154, 154, 154));
    Text(hdc, 602, 34, 118, 30, L"F6  /  F7", g_smallFont, RGB(230, 230, 230), DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    Text(hdc, 52, 132, 220, 22, L"Состояние", g_smallFont, RGB(145, 145, 145));
    Round(hdc, RECT{ 52, 158, 276, 178 }, statusFill, statusBorder, 10);
    Text(hdc, 52, 158, 224, 20, active ? L"РАБОТАЕТ" : L"ОСТАНОВЛЕН", g_smallFont, statusText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    Text(hdc, 52, 184, 224, 20, L"Горячие клавиши", g_smallFont, RGB(145, 145, 145));
    Text(hdc, 52, 302, 224, 22, L"Esc отменяет назначение", g_smallFont, RGB(132, 132, 132));
    Text(hdc, 52, 324, 224, 22, L"CPS = 0 включает MAX MODE", g_smallFont, RGB(132, 132, 132));
    Text(hdc, 52, 386, 224, 22, g_note, g_smallFont, RGB(230, 230, 230));

    Text(hdc, 364, 130, 260, 28, L"Настройки", g_textFont, RGB(236, 236, 236));
    Text(hdc, 364, 160, 120, 28, L"Кнопка", g_textFont, RGB(205, 205, 205));
    Text(hdc, 364, 216, 120, 28, L"CPS", g_textFont, RGB(205, 205, 205));
    Text(hdc, 364, 272, 120, 28, L"Режим", g_textFont, RGB(205, 205, 205));
    Text(hdc, 364, 328, 120, 28, L"Клик", g_textFont, RGB(205, 205, 205));

    std::wstring cpsText = s.cps == 0 ? L"MAX" : std::to_wstring(s.cps) + L" CPS";
    std::wstring summary = MouseName(s.mouse) + L"  •  " + cpsText + L"  •  " + ModeName(s.mode) + L"  •  " + ClickName(s.clickType);

    Round(hdc, RECT{ 56, 430, 704, 456 }, RGB(6, 6, 6), RGB(48, 48, 48), 13);
    Text(hdc, 56, 430, 648, 26, summary, g_smallFont, RGB(172, 172, 172), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void PaintBuffered(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);

    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;

    if (width <= 0 || height <= 0) return;

    HDC buffer = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, width, height);

    if (!buffer || !bitmap) {
        if (bitmap) DeleteObject(bitmap);
        if (buffer) DeleteDC(buffer);
        Paint(hwnd, hdc);
        return;
    }

    HGDIOBJ oldBitmap = SelectObject(buffer, bitmap);
    Paint(hwnd, buffer);
    BitBlt(hdc, 0, 0, width, height, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, oldBitmap);

    DeleteObject(bitmap);
    DeleteDC(buffer);
}

void DrawButton(const DRAWITEMSTRUCT* item) {
    RECT rc = item->rcItem;
    bool pressed = item->itemState & ODS_SELECTED;
    bool primary = item->CtlID == ID_START || item->CtlID == ID_APPLY;

    COLORREF fill = primary ? RGB(242, 242, 242) : RGB(10, 10, 10);
    COLORREF border = primary ? RGB(242, 242, 242) : RGB(92, 92, 92);
    COLORREF textColor = primary ? RGB(0, 0, 0) : RGB(236, 236, 236);

    if (pressed) {
        fill = primary ? RGB(192, 192, 192) : RGB(28, 28, 28);
        border = RGB(220, 220, 220);
    }

    Round(item->hDC, rc, fill, border, 14);

    wchar_t text[128]{};
    GetWindowTextW(item->hwndItem, text, 128);

    HGDIOBJ oldFont = SelectObject(item->hDC, g_textFont);
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, textColor);
    DrawTextW(item->hDC, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(item->hDC, oldFont);
}

HICON LoadAppIcon(HINSTANCE instance) {
#if HAS_APP_ICON
    HICON icon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APPICON));
    if (icon) return icon;
#endif

    return LoadIconW(nullptr, IDI_APPLICATION);
}

void EnableDarkTitleBar(HWND hwnd) {
    BOOL enabled = TRUE;
    HRESULT result = DwmSetWindowAttribute(hwnd, 20, &enabled, sizeof(enabled));
    if (FAILED(result)) DwmSetWindowAttribute(hwnd, 19, &enabled, sizeof(enabled));
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_titleFont = CreateFontW(-38, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_textFont = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_smallFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_darkBrush = CreateSolidBrush(RGB(10, 10, 10));

        CreateUi(hwnd);
        RegisterHotkeys(hwnd);
        SetTimer(hwnd, TIMER_MAIN, 80, nullptr);

        g_clickThread = std::thread(ClickLoop);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_START:
            ApplyUi(hwnd);
            g_clicking.store(true);
            g_holdBlocked.store(false);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case ID_STOP:
            g_clicking.store(false);
            g_holdBlocked.store(true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case ID_APPLY:
            ApplyUi(hwnd);
            return 0;

        case ID_BIND_START:
            g_capture = CAPTURE_START;
            g_note = L"Нажми новую клавишу старта.";
            UpdateBindButtons();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case ID_BIND_STOP:
            g_capture = CAPTURE_STOP;
            g_note = L"Нажми новую клавишу стопа.";
            UpdateBindButtons();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return 0;

    case WM_HOTKEY:
        if (g_capture != CAPTURE_NONE) return 0;

        if (wp == HK_START) {
            ApplyUi(hwnd);

            Settings s = GetSettings();

            if (s.mode == 0) {
                g_clicking.store(!g_clicking.load());
            }

            g_holdBlocked.store(false);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (wp == HK_STOP) {
            g_clicking.store(false);
            g_holdBlocked.store(true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        return 0;

    case WM_TIMER:
    {
        bool wasCapturing = g_capture != CAPTURE_NONE;
        static bool lastActive = false;
        static int lastCapture = CAPTURE_NONE;

        ScanBindCapture(hwnd);

        bool active = ShouldClick(GetSettings());
        bool changed = active != lastActive || g_capture != lastCapture || wasCapturing;
        lastActive = active;
        lastCapture = g_capture;

        if (changed) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_DRAWITEM:
        DrawButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        SetTextColor(reinterpret_cast<HDC>(wp), RGB(238, 238, 238));
        SetBkColor(reinterpret_cast<HDC>(wp), RGB(10, 10, 10));
        return reinterpret_cast<LRESULT>(g_darkBrush);

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintBuffered(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_MAIN);
        UnregisterHotkeys(hwnd);

        g_alive.store(false);
        g_clicking.store(false);

        if (g_clickThread.joinable()) g_clickThread.join();

        if (g_titleFont) DeleteObject(g_titleFont);
        if (g_textFont) DeleteObject(g_textFont);
        if (g_smallFont) DeleteObject(g_smallFont);
        if (g_darkBrush) DeleteObject(g_darkBrush);

        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    SetProcessDPIAware();

    HICON icon = LoadAppIcon(instance);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"AutoRearmWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = icon;
    wc.hIconSm = icon;

    if (!RegisterClassExW(&wc)) {
        MessageBoxW(nullptr, L"Не удалось зарегистрировать окно.", L"AutoRearm", MB_ICONERROR);
        return 1;
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;

    RECT size{ 0, 0, 760, 470 };
    AdjustWindowRect(&size, style, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"AutoRearm",
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        size.right - size.left,
        size.bottom - size.top,
        nullptr,
        nullptr,
        instance,
        nullptr
    );

    if (!hwnd) {
        MessageBoxW(nullptr, L"Не удалось создать окно.", L"AutoRearm", MB_ICONERROR);
        return 1;
    }

    EnableDarkTitleBar(hwnd);
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg{};

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}
