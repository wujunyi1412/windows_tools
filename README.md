# C++ 工具集

基于纯 Win32 API 实现的 Windows 桌面工具集合，无第三方依赖。

## 环境要求

- Windows 10+
- Visual Studio 2022（含 C++ 桌面开发工作负载）
- CMake 3.10+

---

## DiskScanner - 磁盘空间扫描器

扫描指定磁盘目录，按文件大小降序排列，找出占用空间最大的文件。

### 功能

- 选择任意文件夹进行递归扫描
- 按文件大小降序排列，显示最大的 N 个文件
- 可自定义显示数量（默认前 100 个）
- 支持取消扫描

### 编译

```powershell
cd DiskScanner
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

编译产物位于 `DiskScanner\build\Release\DiskScanner.exe`。

### 使用

1. 点击 **浏览...** 选择要扫描的文件夹，或手动输入路径
2. 在 **显示前 N 个最大文件** 输入框中设置数量
3. 点击 **开始扫描**
4. 扫描过程中可点击 **取消扫描** 终止
5. 结果按大小降序显示在下方列表中

---

## DLL Reference - DLL 依赖分析工具

解析 PE 文件（EXE / DLL）的导入表，列出其依赖的所有 DLL。

### 功能

- 选择 EXE 或 DLL 文件，分析其导入的 DLL 列表
- 自动去重，按字母序排列
- 支持 32 位和 64 位 PE 格式

### 编译

```powershell
cd dll_reference
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

编译产物位于 `dll_reference\build\Release\dll_reference.exe`。

### 使用

1. 点击 **浏览...** 选择一个 EXE 或 DLL 文件
2. 点击 **分析依赖**
3. 下方列表显示该文件依赖的所有 DLL

---

## MD5Sum - MD5 文件校验工具

使用 Windows CryptoAPI 计算文件的 MD5 哈希值，支持历史记录。

### 功能

- 计算任意文件的 MD5 哈希值
- 显示为 32 位十六进制字符串
- 保留历史计算记录
- 支持清空记录

### 编译

```powershell
cd md5sum
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

编译产物位于 `md5sum\build\Release\md5sum.exe`。

### 使用

1. 点击 **浏览...** 选择要计算 MD5 的文件
2. 点击 **计算 MD5**
3. MD5 值显示在中间区域，历史记录追加到下方列表
4. 可点击 **清空记录** 清除历史
