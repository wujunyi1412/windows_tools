#define UNICODE
#define _UNICODE

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <algorithm>
#include <thread>
#include <mutex>
#include <atomic>

#include "resource.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

#define WM_SCAN_COMPLETE    (WM_USER + 100)
#define WM_SCAN_PROGRESS    (WM_USER + 101)

// 文件信息结构
struct FileInfo {
    std::wstring path;
    ULONGLONG size;
};

// 全局变量
HWND g_hWnd = nullptr;
HWND g_hEditPath = nullptr;
HWND g_hEditTopN = nullptr;
HWND g_hListView = nullptr;
HWND g_hBtnScan = nullptr;
HWND g_hBtnCancel = nullptr;
HWND g_hBtnBrowse = nullptr;
HWND g_hBtnCopy = nullptr;
HWND g_hProgress = nullptr;
HWND g_hStatus = nullptr;

WNDPROC g_origListViewProc = nullptr;

std::vector<FileInfo> g_files;
std::mutex g_mutex;
std::atomic<bool> g_scanning{false};
std::atomic<bool> g_cancel{false};
int g_totalDirs = 0;
int g_processedDirs = 0;

// 格式化文件大小
std::wstring FormatSize(ULONGLONG bytes) {
    if (bytes >= 1073741824ULL) {
        wchar_t buf[64];
        swprintf_s(buf, L"%.2f GB", bytes / 1073741824.0);
        return buf;
    } else if (bytes >= 1048576ULL) {
        wchar_t buf[64];
        swprintf_s(buf, L"%.2f MB", bytes / 1048576.0);
        return buf;
    } else if (bytes >= 1024ULL) {
        wchar_t buf[64];
        swprintf_s(buf, L"%.2f KB", bytes / 1024.0);
        return buf;
    } else {
        wchar_t buf[64];
        swprintf_s(buf, L"%llu B", bytes);
        return buf;
    }
}

// 递归扫描目录
void ScanDirectory(const std::wstring& dirPath) {
    if (g_cancel) return;

    WIN32_FIND_DATAW fd;
    HANDLE hFind;
    std::wstring searchPath = dirPath + L"\\*";

    hFind = FindFirstFileW(searchPath.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (g_cancel) break;

        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
            continue;

        std::wstring fullPath = dirPath + L"\\" + fd.cFileName;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            g_totalDirs++;
            ScanDirectory(fullPath);
            g_processedDirs++;
        } else {
            ULARGE_INTEGER size;
            size.LowPart = fd.nFileSizeLow;
            size.HighPart = fd.nFileSizeHigh;

            FileInfo info;
            info.path = fullPath;
            info.size = size.QuadPart;

            std::lock_guard<std::mutex> lock(g_mutex);
            g_files.push_back(info);
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

// 扫描线程
void ScanThread(const std::wstring& rootPath) {
    g_scanning = true;
    g_cancel = false;
    g_files.clear();
    g_totalDirs = 0;
    g_processedDirs = 0;

    ScanDirectory(rootPath);

    // 按文件大小降序排序
    std::sort(g_files.begin(), g_files.end(),
        [](const FileInfo& a, const FileInfo& b) { return a.size > b.size; });

    g_scanning = false;
    PostMessage(g_hWnd, WM_SCAN_COMPLETE, 0, 0);
}

// 更新列表显示
void UpdateListView(int topN) {
    ListView_DeleteAllItems(g_hListView);

    int count = min(topN, (int)g_files.size());
    for (int i = 0; i < count; i++) {
        wchar_t numBuf[32];
        swprintf_s(numBuf, L"%d", i + 1);

        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = i;
        lvi.iSubItem = 0;
        lvi.pszText = numBuf;
        SendMessageW(g_hListView, LVM_INSERTITEM, 0, (LPARAM)&lvi);

        std::wstring sizeStr = FormatSize(g_files[i].size);

        LVITEMW lviSub = {};
        lviSub.mask = LVIF_TEXT;
        lviSub.iSubItem = 1;
        lviSub.pszText = const_cast<LPWSTR>(sizeStr.c_str());
        SendMessageW(g_hListView, LVM_SETITEMTEXT, i, (LPARAM)&lviSub);

        lviSub.iSubItem = 2;
        lviSub.pszText = const_cast<LPWSTR>(g_files[i].path.c_str());
        SendMessageW(g_hListView, LVM_SETITEMTEXT, i, (LPARAM)&lviSub);
    }

    wchar_t buf[128];
    swprintf_s(buf, L"扫描完成，共找到 %zu 个文件，显示前 %d 个", g_files.size(), count);
    SetWindowTextW(g_hStatus, buf);
}

// 浏览文件夹
void BrowseFolder() {
    BROWSEINFOW bi = {};
    bi.hwndOwner = g_hWnd;
    bi.lpszTitle = L"选择要扫描的文件夹";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path)) {
            SetWindowTextW(g_hEditPath, path);
        }
        CoTaskMemFree(pidl);
    }
}

// 复制选中文件的路径到剪贴板
void CopySelectedPath() {
    int sel = ListView_GetNextItem(g_hListView, -1, LVNI_SELECTED);
    if (sel == -1) return;

    LVITEMW lvi = {};
    wchar_t buf[MAX_PATH];
    lvi.iSubItem = 2;
    lvi.pszText = buf;
    lvi.cchTextMax = MAX_PATH;
    SendMessageW(g_hListView, LVM_GETITEMTEXT, sel, (LPARAM)&lvi);

    if (OpenClipboard(g_hWnd)) {
        EmptyClipboard();
        size_t len = wcslen(buf) + 1;
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len * sizeof(wchar_t));
        if (hMem) {
            wchar_t* pMem = (wchar_t*)GlobalLock(hMem);
            if (pMem) {
                wcscpy_s(pMem, len, buf);
                GlobalUnlock(hMem);
            }
            SetClipboardData(CF_UNICODETEXT, hMem);
        }
        CloseClipboard();
    }
}

// ListView 子类化过程，拦截 Ctrl+C
LRESULT CALLBACK ListViewSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN && wParam == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        CopySelectedPath();
        return 0;
    }
    return CallWindowProcW(g_origListViewProc, hWnd, msg, wParam, lParam);
}

// 开始扫描
void StartScan() {
    if (g_scanning) return;
    wchar_t path[MAX_PATH];
    GetWindowTextW(g_hEditPath, path, MAX_PATH);

    if (wcslen(path) == 0) {
        MessageBoxW(g_hWnd, L"请先选择要扫描的文件夹！", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }

    DWORD attr = GetFileAttributesW(path);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        MessageBoxW(g_hWnd, L"指定的路径不存在或不是文件夹！", L"错误", MB_OK | MB_ICONERROR);
        return;
    }

    wchar_t topNBuf[32];
    GetWindowTextW(g_hEditTopN, topNBuf, 32);
    int topN = _wtoi(topNBuf);
    if (topN <= 0) topN = 100;

    EnableWindow(g_hBtnScan, FALSE);
    ShowWindow(g_hBtnScan, SW_HIDE);
    ShowWindow(g_hBtnCancel, SW_SHOW);
    EnableWindow(g_hBtnBrowse, FALSE);
    SetWindowTextW(g_hStatus, L"正在扫描...");
    SendMessage(g_hProgress, PBM_SETPOS, 0, 0);

    std::thread(ScanThread, std::wstring(path)).detach();
}

// 窗口过程
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = ((LPCREATESTRUCT)lParam)->hInstance;

        // 创建控件
        CreateWindowW(L"STATIC", L"扫描路径:", WS_CHILD | WS_VISIBLE,
            10, 15, 70, 23, hWnd, (HMENU)IDC_STATIC_PATH, hInst, nullptr);

        g_hEditPath = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            85, 12, 380, 23, hWnd, (HMENU)IDC_EDIT_PATH, hInst, nullptr);

        g_hBtnBrowse = CreateWindowW(L"BUTTON", L"浏览...", WS_CHILD | WS_VISIBLE,
            475, 10, 70, 26, hWnd, (HMENU)IDC_BTN_BROWSE, hInst, nullptr);

        CreateWindowW(L"STATIC", L"显示前", WS_CHILD | WS_VISIBLE,
            10, 50, 50, 23, hWnd, (HMENU)IDC_STATIC_TOP_N, hInst, nullptr);

        g_hEditTopN = CreateWindowW(L"EDIT", L"100", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER,
            65, 47, 60, 23, hWnd, (HMENU)IDC_EDIT_TOP_N, hInst, nullptr);

        CreateWindowW(L"STATIC", L"个最大文件", WS_CHILD | WS_VISIBLE,
            130, 50, 80, 23, hWnd, nullptr, hInst, nullptr);

        g_hBtnScan = CreateWindowW(L"BUTTON", L"开始扫描", WS_CHILD | WS_VISIBLE,
            220, 45, 100, 28, hWnd, (HMENU)IDC_BTN_SCAN, hInst, nullptr);

        g_hBtnCancel = CreateWindowW(L"BUTTON", L"取消扫描", WS_CHILD,  // 初始隐藏
            330, 45, 100, 28, hWnd, (HMENU)IDC_BTN_CANCEL, hInst, nullptr);

        g_hProgress = CreateWindowW(PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
            330, 48, 215, 22, hWnd, (HMENU)IDC_PROGRESS, hInst, nullptr);
        SendMessage(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

        g_hStatus = CreateWindowW(L"STATIC", L"就绪", WS_CHILD | WS_VISIBLE,
            10, 80, 540, 20, hWnd, (HMENU)IDC_STATIC_STATUS, hInst, nullptr);

        // 创建列表视图
        g_hListView = CreateWindowW(WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL,
            10, 105, 540, 350, hWnd, (HMENU)IDC_LIST_FILES, hInst, nullptr);

        ListView_SetExtendedListViewStyle(g_hListView,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

        // 添加列
        LVCOLUMNW lvc = {};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;

        lvc.pszText = (LPWSTR)L"序号";
        lvc.cx = 50;
        lvc.fmt = LVCFMT_CENTER;
        ListView_InsertColumn(g_hListView, 0, &lvc);

        lvc.pszText = (LPWSTR)L"大小";
        lvc.cx = 100;
        lvc.fmt = LVCFMT_RIGHT;
        ListView_InsertColumn(g_hListView, 1, &lvc);

        lvc.pszText = (LPWSTR)L"文件路径";
        lvc.cx = 386;
        lvc.fmt = LVCFMT_LEFT;
        ListView_InsertColumn(g_hListView, 2, &lvc);

        // 子类化 ListView 以拦截 Ctrl+C
        g_origListViewProc = (WNDPROC)SetWindowLongPtrW(g_hListView, GWLP_WNDPROC,
            (LONG_PTR)ListViewSubclassProc);

        // 创建"复制路径"按钮
        g_hBtnCopy = CreateWindowW(L"BUTTON", L"复制路径", WS_CHILD | WS_VISIBLE,
            460, 460, 90, 28, hWnd, (HMENU)IDC_BTN_COPY, hInst, nullptr);

        // 设置字体
        HFONT hFont = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessage(g_hWnd, WM_SETFONT, (WPARAM)hFont, TRUE);

        return 0;
    }

    case WM_SIZE: {
        int width = LOWORD(lParam);
        int height = HIWORD(lParam);

        SetWindowPos(g_hEditPath, nullptr, 0, 0, width - 165, 23, SWP_NOMOVE | SWP_NOZORDER);
        SetWindowPos(g_hBtnBrowse, nullptr, width - 90, 10, 75, 26, SWP_NOZORDER);
        SetWindowPos(g_hProgress, nullptr, 0, 0, width - 350, 22, SWP_NOMOVE | SWP_NOZORDER);
        SetWindowPos(g_hStatus, nullptr, 0, 0, width - 25, 20, SWP_NOMOVE | SWP_NOZORDER);
        SetWindowPos(g_hListView, nullptr, 10, 105, width - 25, height - 165, SWP_NOZORDER);

        // 调整列宽
        ListView_SetColumnWidth(g_hListView, 2, width - 185);

        // 调整"复制路径"按钮位置
        SetWindowPos(g_hBtnCopy, nullptr, width - 115, height - 55, 90, 28, SWP_NOZORDER);
        return 0;
    }

    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case IDC_BTN_BROWSE:
            BrowseFolder();
            break;
        case IDC_BTN_SCAN:
            StartScan();
            break;
        case IDC_BTN_CANCEL:
            g_cancel = true;
            break;
        case IDC_BTN_COPY:
        case IDM_COPY_PATH:
            CopySelectedPath();
            break;
        }
        return 0;
    }

    case WM_CONTEXTMENU: {
        if ((HWND)wParam == g_hListView) {
            POINT pt = {LOWORD(lParam), HIWORD(lParam)};
            // 先选中右键点击位置的项目
            LVHITTESTINFO ht = {};
            ht.pt = pt;
            ScreenToClient(g_hListView, &ht.pt);
            int hitItem = ListView_HitTest(g_hListView, &ht);
            if (hitItem != -1) {
                ListView_SetItemState(g_hListView, hitItem, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                HMENU hMenu = CreatePopupMenu();
                AppendMenuW(hMenu, MF_STRING, IDM_COPY_PATH, L"复制路径");
                TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, nullptr);
                DestroyMenu(hMenu);
            }
        }
        return 0;
    }

    case WM_NOTIFY: {
        NMHDR* nmhdr = (NMHDR*)lParam;
        if (nmhdr->idFrom == IDC_LIST_FILES && nmhdr->code == NM_DBLCLK) {
            CopySelectedPath();
            return 0;
        }
        return 0;
    }

    case WM_SCAN_PROGRESS: {
        int percent = (int)wParam;
        SendMessage(g_hProgress, PBM_SETPOS, percent, 0);
        return 0;
    }

    case WM_SCAN_COMPLETE: {
        ShowWindow(g_hBtnCancel, SW_HIDE);
        ShowWindow(g_hBtnScan, SW_SHOW);
        EnableWindow(g_hBtnScan, TRUE);
        EnableWindow(g_hBtnBrowse, TRUE);
        SendMessage(g_hProgress, PBM_SETPOS, 100, 0);

        if (g_cancel) {
            SetWindowTextW(g_hStatus, L"扫描已取消");
            g_cancel = false;
            return 0;
        }

        wchar_t topNBuf[32];
        GetWindowTextW(g_hEditTopN, topNBuf, 32);
        int topN = _wtoi(topNBuf);
        if (topN <= 0) topN = 100;

        UpdateListView(topN);
        return 0;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    // 初始化通用控件
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_PROGRESS_CLASS | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    // 注册窗口类
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_MAIN_ICON));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"DiskScannerWindow";
    RegisterClassW(&wc);

    g_hWnd = CreateWindowW(L"DiskScannerWindow", L"磁盘空间扫描器",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 580, 530,
        nullptr, nullptr, hInstance, nullptr);

    if (!g_hWnd) return 1;

    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
