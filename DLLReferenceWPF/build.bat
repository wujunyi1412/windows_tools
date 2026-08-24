@echo off
chcp 65001 >nul
echo ========================================
echo   DLL 依赖分析工具 - 编译脚本
echo ========================================
echo.

where dotnet >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo [错误] 未找到 .NET SDK，请先安装 .NET 8.0 SDK
    echo 下载地址: https://dotnet.microsoft.com/download
    pause
    exit /b 1
)

echo 正在编译 Release 版本...
dotnet build -c Release

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo [失败] 编译出错！
    pause
    exit /b 1
)

echo.
echo [成功] 编译完成！
echo 输出路径: .\bin\Release\net8.0-windows\DLLReference.exe
pause