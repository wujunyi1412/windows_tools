using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Forms;
using System.Windows.Input;

namespace DiskScannerWPF
{
    public partial class MainWindow : Window
    {
        private CancellationTokenSource? _cts;
        private ObservableCollection<FileItem> _fileItems = new();

        public MainWindow()
        {
            InitializeComponent();
            listView.ItemsSource = _fileItems;
        }

        // 浏览文件夹
        private void BtnBrowse_Click(object sender, RoutedEventArgs e)
        {
            using var dialog = new FolderBrowserDialog
            {
                Description = "选择要扫描的文件夹",
                UseDescriptionForTitle = true
            };

            if (dialog.ShowDialog() == System.Windows.Forms.DialogResult.OK)
            {
                txtPath.Text = dialog.SelectedPath;
            }
        }

        // 开始扫描
        private async void BtnScan_Click(object sender, RoutedEventArgs e)
        {
            string path = txtPath.Text.Trim();
            if (string.IsNullOrEmpty(path))
            {
                txtStatus.Text = "请先选择要扫描的文件夹！";
                return;
            }

            if (!Directory.Exists(path))
            {
                txtStatus.Text = "指定的路径不存在或不是文件夹！";
                return;
            }

            if (!int.TryParse(txtTopN.Text, out int topN) || topN <= 0)
                topN = 100;

            _cts = new CancellationTokenSource();
            var token = _cts.Token;

            btnScan.IsEnabled = false;
            btnCancel.IsEnabled = true;
            btnBrowse.IsEnabled = false;
            progressBar.Value = 0;
            txtStatus.Text = "正在扫描...";
            _fileItems.Clear();

            var progress = new Progress<int>(p => progressBar.Value = p);

            try
            {
                var allFiles = await Task.Run(() =>
                {
                    var files = new List<(string Path, long Size)>();
                    int totalDirs = 0;
                    int processedDirs = 0;

                    // 先统计总目录数
                    CountDirs(path, ref totalDirs, token);

                    // 递归扫描（与 C++ 版行为一致：逐目录递归，遇无权限跳过）
                    ScanDirRecursive(path, files, ref processedDirs, totalDirs,
                        (IProgress<int>)progress, token);

                    return files;
                }, token);

                if (token.IsCancellationRequested)
                {
                    txtStatus.Text = "扫描已取消";
                    return;
                }

                // 排序取 TopN
                var topFiles = allFiles
                    .OrderByDescending(f => f.Size)
                    .Take(topN)
                    .ToList();

                for (int i = 0; i < topFiles.Count; i++)
                {
                    _fileItems.Add(new FileItem
                    {
                        Index = i + 1,
                        Size = topFiles[i].Size,
                        Path = topFiles[i].Path
                    });
                }

                progressBar.Value = 100;
                txtStatus.Text = $"扫描完成，共找到 {allFiles.Count} 个文件，显示前 {topFiles.Count} 个";
            }
            catch (OperationCanceledException)
            {
                txtStatus.Text = "扫描已取消";
            }
            catch (Exception ex)
            {
                txtStatus.Text = $"扫描出错：{ex.Message}";
            }
            finally
            {
                btnScan.IsEnabled = true;
                btnCancel.IsEnabled = false;
                btnBrowse.IsEnabled = true;
                _cts?.Dispose();
                _cts = null;
            }
        }

        // 统计目录总数（用于进度条）
        private void CountDirs(string dirPath, ref int count, CancellationToken token)
        {
            try
            {
                foreach (var subDir in Directory.EnumerateDirectories(dirPath))
                {
                    if (token.IsCancellationRequested) return;
                    count++;
                    CountDirs(subDir, ref count, token);
                }
            }
            catch { /* 忽略无权限的目录 */ }
        }

        // 递归扫描目录（与 C++ 版行为一致）
        private void ScanDirRecursive(string dirPath, List<(string Path, long Size)> files,
            ref int processedDirs, int totalDirs, IProgress<int> progress, CancellationToken token)
        {
            if (token.IsCancellationRequested) return;

            // 扫描当前目录中的文件
            try
            {
                foreach (var filePath in Directory.EnumerateFiles(dirPath))
                {
                    if (token.IsCancellationRequested) return;
                    try
                    {
                        var info = new FileInfo(filePath);
                        files.Add((filePath, info.Length));
                    }
                    catch { /* 忽略单个文件错误 */ }
                }
            }
            catch { /* 忽略无权限的目录 */ }

            // 递归进入子目录
            try
            {
                foreach (var subDir in Directory.EnumerateDirectories(dirPath))
                {
                    if (token.IsCancellationRequested) return;
                    processedDirs++;
                    if (totalDirs > 0)
                        progress.Report(processedDirs * 100 / totalDirs);
                    ScanDirRecursive(subDir, files, ref processedDirs, totalDirs, progress, token);
                }
            }
            catch { /* 忽略无权限的目录 */ }
        }

        // 取消扫描
        private void BtnCancel_Click(object sender, RoutedEventArgs e)
        {
            _cts?.Cancel();
        }

        // 复制路径（按钮）
        private void BtnCopy_Click(object sender, RoutedEventArgs e)
        {
            CopySelectedPath();
        }

        // 右键菜单复制
        private void MenuItemCopy_Click(object sender, RoutedEventArgs e)
        {
            CopySelectedPath();
        }

        // 双击复制
        private void ListView_MouseDoubleClick(object sender, MouseButtonEventArgs e)
        {
            CopySelectedPath();
        }

        // Ctrl+C 复制
        private void ListView_KeyDown(object sender, System.Windows.Input.KeyEventArgs e)
        {
            if (e.Key == Key.C && Keyboard.Modifiers == ModifierKeys.Control)
            {
                CopySelectedPath();
                e.Handled = true;
            }
        }

        // 复制选中文件的路径
        private void CopySelectedPath()
        {
            if (listView.SelectedItem is FileItem item)
            {
                System.Windows.Clipboard.SetText(item.Path);
                txtStatus.Text = $"已复制：{item.Path}";
            }
        }
    }

    // 文件数据模型
    public class FileItem
    {
        public int Index { get; set; }
        public long Size { get; set; }
        public string Path { get; set; } = "";

        public string SizeDisplay
        {
            get
            {
                if (Size >= 1073741824L)
                    return $"{(Size / 1073741824.0):F2} GB";
                if (Size >= 1048576L)
                    return $"{(Size / 1048576.0):F2} MB";
                if (Size >= 1024L)
                    return $"{(Size / 1024.0):F2} KB";
                return $"{Size} B";
            }
        }
    }
}