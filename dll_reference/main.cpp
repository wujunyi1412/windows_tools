#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include "resource.h"
#include <string>
#include <vector>
#include <set>

#pragma comment(lib, "comctl32.lib")

#define IDC_FILE_EDIT   1001
#define IDC_BROWSE_BTN  1002
#define IDC_ANALYZE_BTN 1003
#define IDC_DLL_LIST    1004
#define IDC_STATUS_TEXT 1005

HWND g_hFileEdit, g_hDllList, g_hStatusText, g_hAnalyzeBtn;

// PE 解析：将 RVA 转换为文件偏移
DWORD RvaToOffset(PIMAGE_NT_HEADERS pNt, DWORD rva) {
    PIMAGE_SECTION_HEADER pSec = IMAGE_FIRST_SECTION(pNt);
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++, pSec++) {
        if (rva >= pSec->VirtualAddress && rva < pSec->VirtualAddress + pSec->Misc.VirtualSize) {
            return rva - pSec->VirtualAddress + pSec->PointerToRawData;
        }
    }
    return 0;
}

// 解析 PE 文件的导入表，返回依赖 DLL 列表
std::vector<std::wstring> GetImports(const std::wstring& filePath) {
    std::vector<std::wstring> result;

    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return result;

    HANDLE hMapping = CreateFileMappingW(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!hMapping) { CloseHandle(hFile); return result; }

    LPVOID pView = MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0);
    if (!pView) { CloseHandle(hMapping); CloseHandle(hFile); return result; }

    PIMAGE_DOS_HEADER pDos = (PIMAGE_DOS_HEADER)pView;
    if (pDos->e_magic != IMAGE_DOS_SIGNATURE) {
        UnmapViewOfFile(pView); CloseHandle(hMapping); CloseHandle(hFile);
        return result;
    }

    PIMAGE_NT_HEADERS pNt = (PIMAGE_NT_HEADERS)((BYTE*)pView + pDos->e_lfanew);
    if (pNt->Signature != IMAGE_NT_SIGNATURE) {
        UnmapViewOfFile(pView); CloseHandle(hMapping); CloseHandle(hFile);
        return result;
    }

    // 获取导入表目录
    DWORD importRVA = 0, importSize = 0;
    if (pNt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        PIMAGE_NT_HEADERS64 pNt64 = (PIMAGE_NT_HEADERS64)pNt;
        importRVA = pNt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        importSize = pNt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    } else {
        PIMAGE_NT_HEADERS32 pNt32 = (PIMAGE_NT_HEADERS32)pNt;
        importRVA = pNt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        importSize = pNt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    }

    if (importRVA == 0 || importSize == 0) {
        UnmapViewOfFile(pView); CloseHandle(hMapping); CloseHandle(hFile);
        return result;
    }

    DWORD importOffset = RvaToOffset(pNt, importRVA);
    if (importOffset == 0) {
        UnmapViewOfFile(pView); CloseHandle(hMapping); CloseHandle(hFile);
        return result;
    }

    PIMAGE_IMPORT_DESCRIPTOR pImport = (PIMAGE_IMPORT_DESCRIPTOR)((BYTE*)pView + importOffset);

    std::set<std::wstring> uniqueDlls; // 去重

    while (pImport->Name != 0) {
        DWORD nameOffset = RvaToOffset(pNt, pImport->Name);
        if (nameOffset != 0) {
            const char* dllName = (const char*)pView + nameOffset;
            int len = MultiByteToWideChar(CP_ACP, 0, dllName, -1, nullptr, 0);
            std::vector<WCHAR> wName(len);
            MultiByteToWideChar(CP_ACP, 0, dllName, -1, wName.data(), len);
            uniqueDlls.insert(wName.data());
        }
        pImport++;
    }

    UnmapViewOfFile(pView);
    CloseHandle(hMapping);
    CloseHandle(hFile);

    result.assign(uniqueDlls.begin(), uniqueDlls.end());
    return result;
}

// 浏览文件
void BrowseFile(HWND hWnd) {
    OPENFILENAMEW ofn = {0};
    WCHAR szFile[MAX_PATH] = {0};

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hWnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"可执行文件 (*.exe;*.dll;*.ocx)\0*.exe;*.dll;*.ocx\0所有文件 (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrTitle = L"选择要分析依赖的 DLL 或 EXE 文件";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;

    if (GetOpenFileNameW(&ofn)) {
        SetWindowTextW(g_hFileEdit, szFile);
        SendMessageW(g_hDllList, LB_RESETCONTENT, 0, 0);
        SetWindowTextW(g_hStatusText, L"已选择文件，点击 [分析依赖] 按钮");
    }
}

// 分析依赖
void AnalyzeDependencies(HWND hWnd) {
    WCHAR szFile[MAX_PATH];
    GetWindowTextW(g_hFileEdit, szFile, MAX_PATH);

    if (wcslen(szFile) == 0) {
        SetWindowTextW(g_hStatusText, L"请先选择一个 DLL 或 EXE 文件！");
        return;
    }

    DWORD attr = GetFileAttributesW(szFile);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        SetWindowTextW(g_hStatusText, L"文件不存在或路径无效！");
        return;
    }

    SetWindowTextW(g_hStatusText, L"正在分析依赖...");
    EnableWindow(g_hAnalyzeBtn, FALSE);
    SendMessageW(g_hDllList, LB_RESETCONTENT, 0, 0);

    auto imports = GetImports(szFile);

    if (imports.empty()) {
        SetWindowTextW(g_hStatusText, L"未找到导入的 DLL 依赖，或文件不是有效的 PE 格式。");
    } else {
        for (const auto& dll : imports) {
            SendMessageW(g_hDllList, LB_ADDSTRING, 0, (LPARAM)dll.c_str());
        }

        WCHAR buf[128];
        wsprintfW(buf, L"分析完成，共 %d 个依赖 DLL。", (int)imports.size());
        SetWindowTextW(g_hStatusText, buf);
    }

    EnableWindow(g_hAnalyzeBtn, TRUE);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = ((LPCREATESTRUCT)lParam)->hInstance;

        // 文件路径标签
        CreateWindowW(L"STATIC", L"文件路径:",
            WS_CHILD | WS_VISIBLE,
            15, 18, 65, 22, hWnd, nullptr, hInst, nullptr);

        // 文件路径输入框
        g_hFileEdit = CreateWindowW(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            85, 15, 400, 24, hWnd, (HMENU)IDC_FILE_EDIT, hInst, nullptr);

        // 浏览按钮
        CreateWindowW(L"BUTTON", L"浏览...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            495, 14, 75, 26, hWnd, (HMENU)IDC_BROWSE_BTN, hInst, nullptr);

        // 分析按钮
        g_hAnalyzeBtn = CreateWindowW(L"BUTTON", L"分析依赖",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            200, 55, 120, 34, hWnd, (HMENU)IDC_ANALYZE_BTN, hInst, nullptr);

        // 依赖列表标签
        CreateWindowW(L"STATIC", L"依赖 DLL 列表:",
            WS_CHILD | WS_VISIBLE,
            15, 108, 100, 22, hWnd, nullptr, hInst, nullptr);

        // 依赖列表
        g_hDllList = CreateWindowW(L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_HSCROLL |
            LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            15, 132, 555, 200, hWnd, (HMENU)IDC_DLL_LIST, hInst, nullptr);

        // 状态栏
        g_hStatusText = CreateWindowW(L"STATIC", L"请选择一个 DLL 或 EXE 文件，然后点击 [分析依赖] 按钮",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            15, 342, 555, 22, hWnd, (HMENU)IDC_STATUS_TEXT, hInst, nullptr);

        // 列表字体
        HFONT hFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
        SendMessageW(g_hDllList, WM_SETFONT, (WPARAM)hFont, TRUE);

        break;
    }

    case WM_SIZE: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        // 文件路径输入框拉伸
        SetWindowPos(g_hFileEdit, nullptr, 0, 0,
            w - 175, 24, SWP_NOZORDER | SWP_NOMOVE);
        // 浏览按钮靠右
        SetWindowPos(GetDlgItem(hWnd, IDC_BROWSE_BTN), nullptr,
            w - 95, 14, 0, 0, SWP_NOZORDER | SWP_NOSIZE);

        // 依赖列表拉伸
        SetWindowPos(g_hDllList, nullptr, 0, 0,
            w - 30, h - 160, SWP_NOZORDER | SWP_NOMOVE);

        // 状态栏靠底
        SetWindowPos(g_hStatusText, nullptr, 0, h - 28,
            w - 30, 22, SWP_NOZORDER);
        break;
    }

    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case IDC_BROWSE_BTN:
            BrowseFile(hWnd);
            break;
        case IDC_ANALYZE_BTN:
            AnalyzeDependencies(hWnd);
            break;
        }
        break;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    INITCOMMONCONTROLSEX icex = { sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icex);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"DllRefWindow";
    wc.style = CS_HREDRAW | CS_VREDRAW;

    RegisterClassW(&wc);

    HWND hWnd = CreateWindowExW(0,
        L"DllRefWindow",
        L"DLL 依赖分析工具",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        610, 420,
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
