using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows;
using System.Windows.Input;
using Microsoft.Win32;

namespace DLLReferenceWPF
{
    public partial class MainWindow : Window
    {
        public MainWindow()
        {
            InitializeComponent();
        }

        // 浏览文件
        private void BtnBrowse_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFileDialog
            {
                Title = "选择要分析依赖的 DLL 或 EXE 文件",
                Filter = "可执行文件 (*.exe;*.dll;*.ocx)|*.exe;*.dll;*.ocx|所有文件 (*.*)|*.*"
            };

            if (dialog.ShowDialog() == true)
            {
                txtFilePath.Text = dialog.FileName;
                listBox.Items.Clear();
                txtStatus.Text = "已选择文件，点击 [分析依赖] 按钮";
            }
        }

        // 分析依赖
        private void BtnAnalyze_Click(object sender, RoutedEventArgs e)
        {
            string filePath = txtFilePath.Text.Trim();
            if (string.IsNullOrEmpty(filePath))
            {
                txtStatus.Text = "请先选择一个 DLL 或 EXE 文件！";
                return;
            }

            if (!File.Exists(filePath))
            {
                txtStatus.Text = "文件不存在或路径无效！";
                return;
            }

            btnAnalyze.IsEnabled = false;
            listBox.Items.Clear();
            txtStatus.Text = "正在分析依赖...";

            try
            {
                var imports = GetImports(filePath);
                if (imports.Count == 0)
                {
                    txtStatus.Text = "未找到导入的 DLL 依赖，或文件不是有效的 PE 格式。";
                }
                else
                {
                    foreach (var dll in imports)
                        listBox.Items.Add(dll);

                    txtStatus.Text = $"分析完成，共 {imports.Count} 个依赖 DLL。";
                }
            }
            catch (Exception ex)
            {
                txtStatus.Text = $"分析出错：{ex.Message}";
            }
            finally
            {
                btnAnalyze.IsEnabled = true;
            }
        }

        // 解析 PE 导入表
        private List<string> GetImports(string filePath)
        {
            var result = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

            using var fs = new FileStream(filePath, FileMode.Open, FileAccess.Read);
            using var reader = new BinaryReader(fs);

            // 读取 DOS 头
            if (reader.ReadUInt16() != 0x5A4D) // MZ
                return result.ToList();

            // 定位 PE 签名
            fs.Seek(0x3C, SeekOrigin.Begin);
            int peOffset = reader.ReadInt32();
            fs.Seek(peOffset, SeekOrigin.Begin);

            if (reader.ReadUInt32() != 0x00004550) // PE\0\0
                return result.ToList();

            // 读取 COFF 头
            reader.ReadUInt16(); // Machine
            ushort numSections = reader.ReadUInt16();
            reader.ReadBytes(12); // 跳过时间戳等
            ushort sizeOfOptionalHeader = reader.ReadUInt16();
            reader.ReadUInt16(); // Characteristics

            // 读取可选头中的 DataDirectory
            long optionalHeaderStart = fs.Position;
            ushort magic = reader.ReadUInt16();
            fs.Seek(optionalHeaderStart, SeekOrigin.Begin);

            // PE32: 96 字节可选头, PE32+: 112 字节可选头
            int dataDirOffset = magic == 0x20B ? 112 : 96;
            fs.Seek(optionalHeaderStart + dataDirOffset, SeekOrigin.Begin); // 到 DataDirectory 起始

            // IMAGE_DIRECTORY_ENTRY_IMPORT = 1
            // 先跳过第 0 项 (Export)
            reader.ReadBytes(8);
            // 读取第 1 项 (Import)
            int importRVA = reader.ReadInt32();
            int importSize = reader.ReadInt32();

            if (importRVA == 0 || importSize == 0)
                return result.ToList();

            // 获取节表 — 节表在可选头之后
            fs.Seek(optionalHeaderStart + sizeOfOptionalHeader, SeekOrigin.Begin);
            var sections = new List<(string Name, int VirtualSize, int VirtualAddress, int PointerToRawData)>();
            for (int i = 0; i < numSections; i++)
            {
                byte[] nameBytes = reader.ReadBytes(8);
                string name = Encoding.ASCII.GetString(nameBytes).TrimEnd('\0');
                int virtualSize = reader.ReadInt32();
                int virtualAddress = reader.ReadInt32();
                int sizeOfRawData = reader.ReadInt32();
                int pointerToRawData = reader.ReadInt32();
                reader.ReadBytes(16); // 跳过剩余字段
                sections.Add((name, virtualSize, virtualAddress, pointerToRawData));
            }

            // RVA -> 文件偏移
            int RvaToOffset(int rva)
            {
                foreach (var sec in sections)
                {
                    if (rva >= sec.VirtualAddress &&
                        rva < sec.VirtualAddress + sec.VirtualSize)
                    {
                        return rva - sec.VirtualAddress + sec.PointerToRawData;
                    }
                }
                return -1;
            }

            int importOffset = RvaToOffset(importRVA);
            if (importOffset < 0) return result.ToList();

            fs.Seek(importOffset, SeekOrigin.Begin);

            // 读取导入描述符
            while (true)
            {
                int rvaOriginalFirstThunk = reader.ReadInt32();
                reader.ReadInt32(); // TimeDateStamp
                reader.ReadInt32(); // ForwarderChain
                int rvaName = reader.ReadInt32();
                int rvaFirstThunk = reader.ReadInt32();

                if (rvaName == 0) break;

                int nameOffset = RvaToOffset(rvaName);
                if (nameOffset >= 0)
                {
                    long savedPos = fs.Position;
                    fs.Seek(nameOffset, SeekOrigin.Begin);
                    var nameBytes = new List<byte>();
                    byte b;
                    while ((b = reader.ReadByte()) != 0) nameBytes.Add(b);
                    string dllName = Encoding.ASCII.GetString(nameBytes.ToArray());
                    result.Add(dllName);
                    fs.Seek(savedPos, SeekOrigin.Begin);
                }
            }

            return result.ToList();
        }

        // 右键菜单复制
        private void MenuItemCopy_Click(object sender, RoutedEventArgs e)
        {
            CopySelected();
        }

        // Ctrl+C 复制
        private void ListBox_KeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.C && Keyboard.Modifiers == ModifierKeys.Control)
            {
                CopySelected();
                e.Handled = true;
            }
        }

        private void CopySelected()
        {
            if (listBox.SelectedItem is string item)
            {
                Clipboard.SetText(item);
                txtStatus.Text = $"已复制：{item}";
            }
        }
    }
}