# C++ / WPF 工具集

三个 Windows 桌面工具，每个工具均提供 **C++（Win32 API）** 和 **WPF（.NET 8.0）** 两种实现版本，功能一致。

---

## 环境要求

### C++ 版本

- Windows 10+
- Visual Studio 2022（含"使用 C++ 的桌面开发"工作负载）
- CMake 3.10+

### WPF 版本

- Windows 10+
- [.NET 8.0 SDK](https://dotnet.microsoft.com/download)

---

## 1. DiskScanner — 磁盘空间扫描器

扫描指定文件夹，递归遍历所有子目录，找出占用空间最大的 N 个文件，按大小降序排列。

### 功能

- 选择任意文件夹进行递归扫描
- 按文件大小降序排列，显示前 N 个最大文件（默认 100）
- 进度条实时显示扫描进度
- 支持取消扫描
- 四种方式复制文件路径：右键菜单 / 双击 / Ctrl+C / 底部按钮
- 遇到无权限目录自动跳过，不影响整体扫描

### C++ 版本

| 项目 | 路径 |
|------|------|
| 源码 | `DiskScanner/` |
| 技术栈 | Win32 API + ListView + 多线程 |

```powershell
cd DiskScanner
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

输出：`DiskScanner\build\Release\DiskScanner.exe`

### WPF 版本

| 项目 | 路径 |
|------|------|
| 源码 | `DiskScannerWPF/` |
| 技术栈 | .NET 8.0 WPF + async/await + CancellationToken |

```powershell
cd DiskScannerWPF
dotnet build -c Release
# 或直接双击 build.bat
```

输出：`DiskScannerWPF\bin\Release\net8.0-windows\DiskScanner.exe`

---

## 2. DLLReference — DLL 依赖分析工具

解析 PE 文件（EXE / DLL / OCX）的导入表，列出其依赖的所有 DLL，支持 32 位和 64 位 PE 格式。

### 功能

- 选择 EXE、DLL 或 OCX 文件，分析其导入的 DLL 列表
- 自动去重，按字母序排列
- 支持 32 位（PE32）和 64 位（PE32+）格式
- 手动解析 PE 结构：DOS 头 → PE 签名 → COFF 头 → 可选头 → 节表 → 导入表
- 右键菜单 / Ctrl+C 复制 DLL 名称

### C++ 版本

| 项目 | 路径 |
|------|------|
| 源码 | `dll_reference/` |
| 技术栈 | Win32 API + 内存映射文件 + PE 手动解析 |

```powershell
cd dll_reference
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

输出：`dll_reference\build\Release\dll_reference.exe`

### WPF 版本

| 项目 | 路径 |
|------|------|
| 源码 | `DLLReferenceWPF/` |
| 技术栈 | .NET 8.0 WPF + BinaryReader + PE 手动解析 |

```powershell
cd DLLReferenceWPF
dotnet build -c Release
# 或直接双击 build.bat
```

输出：`DLLReferenceWPF\bin\Release\net8.0-windows\DLLReference.exe`

---

## 3. MD5Sum — MD5 文件校验工具

计算任意文件的 MD5 哈希值，显示为 32 位十六进制字符串，保留历史计算记录。

### 功能

- 计算任意文件的 MD5 哈希值
- 以大写十六进制显示（32 位）
- 历史记录列表，格式：`文件路径 => MD5值`
- 支持清空记录
- 右键菜单 / Ctrl+C 复制历史记录

### C++ 版本

| 项目 | 路径 |
|------|------|
| 源码 | `md5sum/` |
| 技术栈 | Win32 API + Windows CryptoAPI (CAPI) |

```powershell
cd md5sum
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

输出：`md5sum\build\Release\md5sum.exe`

### WPF 版本

| 项目 | 路径 |
|------|------|
| 源码 | `MD5SumWPF/` |
| 技术栈 | .NET 8.0 WPF + System.Security.Cryptography.MD5 |

```powershell
cd MD5SumWPF
dotnet build -c Release
# 或直接双击 build.bat
```

输出：`MD5SumWPF\bin\Release\net8.0-windows\MD5Sum.exe`

---

## 项目结构总览

```
e:\C++_code\
├── DiskScanner\              # C++ 磁盘空间扫描器
├── DiskScannerWPF\           # WPF 磁盘空间扫描器
├── dll_reference\            # C++ DLL 依赖分析
├── DLLReferenceWPF\          # WPF DLL 依赖分析
├── md5sum\                   # C++ MD5 文件校验
├── MD5SumWPF\                # WPF MD5 文件校验
├── .gitignore
└── README.md
```

## 两个版本对比

| 维度 | C++ 版 | WPF 版 |
|------|--------|--------|
| 语言 | C++17 | C# 12 |
| 框架 | Win32 API | .NET 8.0 WPF |
| 编译 | CMake + MSVC | dotnet build |
| 依赖 | 无第三方依赖 | 仅 .NET 运行时 |
| 界面 | 原生 Win32 控件 | XAML 布局，自适应窗口 |
| 异步 | std::thread | async/await + Task |
| 复制路径 | 剪贴板 API | Clipboard.SetText() |