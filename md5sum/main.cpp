#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <wincrypt.h>
#include "resource.h"
#include <string>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "advapi32.lib")

#define IDC_FILE_EDIT     1001
#define IDC_BROWSE_BTN    1002
#define IDC_CALC_BTN      1003
#define IDC_MD5_EDIT      1004
#define IDC_STATUS_TEXT   1005
#define IDC_CLEAR_BTN     1006
#define IDC_RECORD_LIST   1007
#define IDM_COPY_PATH     2001

HINSTANCE g_hInst;
HWND g_hFileEdit, g_hMd5Edit, g_hStatusText, g_hCalcBtn, g_hClearBtn, g_hRecordList;
HBRUSH g_hMd5BkBrush = nullptr;
WNDPROC g_pfnOldListBoxProc = nullptr;

// 复制选中记录到剪贴板
void CopySelectedRecord() {
    LRESULT idx = SendMessageW(g_hRecordList, LB_GETCURSEL, 0, 0);
    if (idx == LB_ERR) return;

    LRESULT len = SendMessageW(g_hRecordList, LB_GETTEXTLEN, idx, 0);
    if (len <= 0) return;

    std::vector<WCHAR> buf(len + 1);
    SendMessageW(g_hRecordList, LB_GETTEXT, idx, (LPARAM)buf.data());

    if (OpenClipboard(GetParent(g_hRecordList))) {
        EmptyClipboard();
        size_t size = (wcslen(buf.data()) + 1) * sizeof(WCHAR);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
        if (hMem) {
            memcpy(GlobalLock(hMem), buf.data(), size);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        }
        CloseClipboard();
    }
}

// ListBox 子类化窗口过程（处理 Ctrl+C）
LRESULT CALLBACK ListBoxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_CHAR) {
        if (wParam == 3) {  // Ctrl+C
            CopySelectedRecord();
            return 0;
        }
    }
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN) {
            // 回车也复制
            CopySelectedRecord();
            return 0;
        }
    }
    if (msg == WM_RBUTTONUP) {
        // 右键选中该项并显示菜单
        POINT pt;
        pt.x = LOWORD(lParam);
        pt.y = HIWORD(lParam);
        if (pt.x == -1 && pt.y == -1) {
            // 键盘触发的上下文菜单
            LRESULT idx = SendMessageW(hWnd, LB_GETCURSEL, 0, 0);
            if (idx != LB_ERR) {
                RECT rc;
                SendMessageW(hWnd, LB_GETITEMRECT, idx, (LPARAM)&rc);
                pt.x = rc.left + (rc.right - rc.left) / 2;
                pt.y = rc.top + (rc.bottom - rc.top) / 2;
                ClientToScreen(hWnd, &pt);
            } else {
                pt.x = pt.y = 0;
                ClientToScreen(hWnd, &pt);
            }
        } else {
            ClientToScreen(hWnd, &pt);
            // 右键时选中该项
            POINT clientPt = { LOWORD(lParam), HIWORD(lParam) };
            LRESULT itemIdx = SendMessageW(hWnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(clientPt.x, clientPt.y));
            if (HIWORD(itemIdx) == 0) {  // 点在有效项上
                SendMessageW(hWnd, LB_SETCURSEL, LOWORD(itemIdx), 0);
            }
        }

        HMENU hMenu = CreatePopupMenu();
        AppendMenuW(hMenu, MF_STRING, IDM_COPY_PATH, L"复制");
        TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, GetParent(hWnd), nullptr);
        DestroyMenu(hMenu);
        return 0;
    }
    return CallWindowProcW(g_pfnOldListBoxProc, hWnd, msg, wParam, lParam);
}

// 计算文件的 MD5 哈希值
std::string CalculateFileMD5(const std::wstring& filePath) {
    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;
    BYTE rgbHash[16];
    DWORD cbHash = 16;

    if (!CryptAcquireContextW(&hProv, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        return "";
    }

    if (!CryptCreateHash(hProv, CALG_MD5, 0, 0, &hHash)) {
        CryptReleaseContext(hProv, 0);
        return "";
    }

    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        CryptDestroyHash(hHash);
        CryptReleaseContext(hProv, 0);
        return "";
    }

    const size_t BUFFER_SIZE = 8192;
    std::vector<BYTE> buffer(BUFFER_SIZE);

    while (file) {
        file.read(reinterpret_cast<char*>(buffer.data()), BUFFER_SIZE);
        std::streamsize bytesRead = file.gcount();
        if (bytesRead > 0) {
            if (!CryptHashData(hHash, buffer.data(), static_cast<DWORD>(bytesRead), 0)) {
                CryptDestroyHash(hHash);
                CryptReleaseContext(hProv, 0);
                return "";
            }
        }
    }

    if (!CryptGetHashParam(hHash, HP_HASHVAL, rgbHash, &cbHash, 0)) {
        CryptDestroyHash(hHash);
        CryptReleaseContext(hProv, 0);
        return "";
    }

    CryptDestroyHash(hHash);
    CryptReleaseContext(hProv, 0);

    std::ostringstream oss;
    for (int i = 0; i < 16; i++) {
        oss << std::hex << std::setfill('0') << std::setw(2) << static_cast<int>(rgbHash[i]);
    }
    return oss.str();
}

// 浏览选择文件
void BrowseFile(HWND hWnd) {
    OPENFILENAMEW ofn = {0};
    WCHAR szFile[MAX_PATH] = {0};

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hWnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"所有文件 (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrTitle = L"选择要计算 MD5 的文件";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;

    if (GetOpenFileNameW(&ofn)) {
        SetWindowTextW(g_hFileEdit, szFile);
        SetWindowTextW(g_hMd5Edit, L"");
        SetWindowTextW(g_hStatusText, L"已选择文件，点击 [计算 MD5] 按钮");
    }
}

// 计算 MD5 并显示，同时添加到记录列表
void CalcAndShowMD5(HWND hWnd) {
    WCHAR szFile[MAX_PATH];
    GetWindowTextW(g_hFileEdit, szFile, MAX_PATH);

    if (wcslen(szFile) == 0) {
        SetWindowTextW(g_hStatusText, L"请先选择一个文件！");
        return;
    }

    DWORD attr = GetFileAttributesW(szFile);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        SetWindowTextW(g_hStatusText, L"文件不存在或路径无效！");
        return;
    }

    SetWindowTextW(g_hStatusText, L"正在计算 MD5...");
    EnableWindow(g_hCalcBtn, FALSE);
    SetWindowTextW(g_hMd5Edit, L"");

    std::string md5 = CalculateFileMD5(szFile);

    if (md5.empty()) {
        SetWindowTextW(g_hStatusText, L"计算失败，请检查文件是否可读！");
        EnableWindow(g_hCalcBtn, TRUE);
        return;
    }

    // 显示 MD5
    int len = MultiByteToWideChar(CP_UTF8, 0, md5.c_str(), -1, nullptr, 0);
    std::vector<WCHAR> wmd5(len);
    MultiByteToWideChar(CP_UTF8, 0, md5.c_str(), -1, wmd5.data(), len);
    SetWindowTextW(g_hMd5Edit, wmd5.data());

    // 添加到记录列表: "文件路径  =>  MD5"
    std::wstring record(szFile);
    record += L"  =>  ";
    record += wmd5.data();
    SendMessageW(g_hRecordList, LB_ADDSTRING, 0, (LPARAM)record.c_str());

    // 滚动到最新一条
    LRESULT count = SendMessageW(g_hRecordList, LB_GETCOUNT, 0, 0);
    SendMessageW(g_hRecordList, LB_SETTOPINDEX, (WPARAM)(count - 1), 0);

    SetWindowTextW(g_hStatusText, L"计算完成！已添加到记录列表。");
    EnableWindow(g_hCalcBtn, TRUE);
}

// 清理记录列表
void ClearRecords() {
    SendMessageW(g_hRecordList, LB_RESETCONTENT, 0, 0);
    SetWindowTextW(g_hStatusText, L"记录已清空。");
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = ((LPCREATESTRUCT)lParam)->hInstance;

        // 文件路径标签
        CreateWindowW(L"STATIC", L"文件路径:",
            WS_CHILD | WS_VISIBLE,
            15, 18, 65, 22, hWnd, nullptr, hInst, nullptr);

        // 文件路径输入框（只读，可选中复制）
        g_hFileEdit = CreateWindowW(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY,
            85, 15, 480, 24, hWnd, (HMENU)IDC_FILE_EDIT, hInst, nullptr);

        // 浏览按钮
        CreateWindowW(L"BUTTON", L"浏览...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            575, 14, 75, 26, hWnd, (HMENU)IDC_BROWSE_BTN, hInst, nullptr);

        // MD5 标签
        CreateWindowW(L"STATIC", L"MD5 哈希值:",
            WS_CHILD | WS_VISIBLE,
            15, 60, 90, 22, hWnd, nullptr, hInst, nullptr);

        // MD5 显示区域（只读），加宽加高
        g_hMd5Edit = CreateWindowW(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_READONLY | ES_CENTER,
            110, 57, 545, 32, hWnd, (HMENU)IDC_MD5_EDIT, hInst, nullptr);

        // 计算按钮
        g_hCalcBtn = CreateWindowW(L"BUTTON", L"计算 MD5",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            200, 108, 120, 34, hWnd, (HMENU)IDC_CALC_BTN, hInst, nullptr);

        // 清理按钮
        g_hClearBtn = CreateWindowW(L"BUTTON", L"清空记录",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            350, 108, 120, 34, hWnd, (HMENU)IDC_CLEAR_BTN, hInst, nullptr);

        // 记录标签
        CreateWindowW(L"STATIC", L"历史记录:",
            WS_CHILD | WS_VISIBLE,
            15, 162, 70, 22, hWnd, nullptr, hInst, nullptr);

        // 记录列表（ListBox，带水平滚动条）
        g_hRecordList = CreateWindowW(L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_HSCROLL |
            LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            15, 186, 640, 260, hWnd, (HMENU)IDC_RECORD_LIST, hInst, nullptr);

        // 子类化 ListBox 以支持 Ctrl+C 复制和右键菜单
        g_pfnOldListBoxProc = (WNDPROC)SetWindowLongPtrW(g_hRecordList, GWLP_WNDPROC, (LONG_PTR)ListBoxProc);

        // 状态栏
        g_hStatusText = CreateWindowW(L"STATIC", L"请选择一个文件，然后点击 [计算 MD5] 按钮",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            15, 458, 640, 22, hWnd, (HMENU)IDC_STATUS_TEXT, hInst, nullptr);

        // MD5 区域大字体
        HFONT hMd5Font = CreateFontW(20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
        SendMessageW(g_hMd5Edit, WM_SETFONT, (WPARAM)hMd5Font, TRUE);

        // 记录列表字体
        HFONT hListFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
        SendMessageW(g_hRecordList, WM_SETFONT, (WPARAM)hListFont, TRUE);

        // 创建 MD5 编辑框背景画刷
        g_hMd5BkBrush = CreateSolidBrush(RGB(240, 240, 245));

        break;
    }

    case WM_SIZE: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        // 文件路径输入框 — 随窗口宽度拉伸
        SetWindowPos(g_hFileEdit, nullptr, 0, 0,
            w - 175, 24, SWP_NOZORDER | SWP_NOMOVE);
        // 浏览按钮 — 固定在右侧
        SetWindowPos(GetDlgItem(hWnd, IDC_BROWSE_BTN), nullptr,
            w - 95, 14, 0, 0, SWP_NOZORDER | SWP_NOSIZE);

        // MD5 显示区域 — 随窗口宽度拉伸
        SetWindowPos(g_hMd5Edit, nullptr, 0, 0,
            w - 125, 32, SWP_NOZORDER | SWP_NOMOVE);

        // 记录列表 — 随窗口宽高拉伸
        SetWindowPos(g_hRecordList, nullptr, 0, 0,
            w - 30, h - 215, SWP_NOZORDER | SWP_NOMOVE);

        // 状态栏 — 固定在底部，随宽度拉伸
        SetWindowPos(g_hStatusText, nullptr, 0, h - 25,
            w - 30, 22, SWP_NOZORDER);
        break;
    }

    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case IDC_BROWSE_BTN:
            BrowseFile(hWnd);
            break;
        case IDC_CALC_BTN:
            CalcAndShowMD5(hWnd);
            break;
        case IDC_CLEAR_BTN:
            ClearRecords();
            break;
        case IDM_COPY_PATH:
            CopySelectedRecord();
            break;
        }
        break;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        HWND hStatic = (HWND)lParam;
        if (hStatic == g_hMd5Edit) {
            SetBkColor(hdc, RGB(240, 240, 245));
            return (LRESULT)g_hMd5BkBrush;
        }
        break;
    }

    case WM_DESTROY:
        if (g_pfnOldListBoxProc) {
            SetWindowLongPtrW(g_hRecordList, GWLP_WNDPROC, (LONG_PTR)g_pfnOldListBoxProc);
        }
        if (g_hMd5BkBrush) {
            DeleteObject(g_hMd5BkBrush);
            g_hMd5BkBrush = nullptr;
        }
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    g_hInst = hInstance;

    INITCOMMONCONTROLSEX icex = { sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icex);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"MD5SumWindow";
    wc.style = CS_HREDRAW | CS_VREDRAW;

    RegisterClassW(&wc);

    HWND hWnd = CreateWindowExW(0,
        L"MD5SumWindow",
        L"MD5 文件校验工具",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        690, 530,
        nullptr, nullptr, hInstance, nullptr);

    if (!hWnd) return 1;

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
