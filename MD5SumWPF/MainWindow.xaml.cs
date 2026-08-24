using System;
using System.IO;
using System.Security.Cryptography;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Input;
using Microsoft.Win32;

namespace MD5SumWPF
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
                Title = "选择要计算 MD5 的文件",
                Filter = "所有文件 (*.*)|*.*"
            };

            if (dialog.ShowDialog() == true)
            {
                txtFilePath.Text = dialog.FileName;
                txtMD5.Text = "";
                txtStatus.Text = "已选择文件，点击 [计算 MD5] 按钮";
            }
        }

        // 计算 MD5
        private async void BtnCalc_Click(object sender, RoutedEventArgs e)
        {
            string filePath = txtFilePath.Text.Trim();
            if (string.IsNullOrEmpty(filePath))
            {
                txtStatus.Text = "请先选择一个文件！";
                return;
            }

            if (!File.Exists(filePath))
            {
                txtStatus.Text = "文件不存在或路径无效！";
                return;
            }

            btnCalc.IsEnabled = false;
            txtMD5.Text = "";
            txtStatus.Text = "正在计算 MD5...";

            try
            {
                string md5 = await Task.Run(() => CalculateFileMD5(filePath));

                if (string.IsNullOrEmpty(md5))
                {
                    txtStatus.Text = "计算失败，请检查文件是否可读！";
                    return;
                }

                txtMD5.Text = md5.ToUpper();

                // 添加到记录列表
                string record = $"{filePath}  =>  {md5.ToUpper()}";
                listBox.Items.Add(record);
                listBox.ScrollIntoView(listBox.Items[listBox.Items.Count - 1]);

                txtStatus.Text = "计算完成！已添加到历史记录。";
            }
            catch (Exception ex)
            {
                txtStatus.Text = $"计算出错：{ex.Message}";
            }
            finally
            {
                btnCalc.IsEnabled = true;
            }
        }

        // 计算文件 MD5
        private string CalculateFileMD5(string filePath)
        {
            using var md5 = MD5.Create();
            using var stream = File.OpenRead(filePath);
            byte[] hash = md5.ComputeHash(stream);
            return BitConverter.ToString(hash).Replace("-", "");
        }

        // 清空记录
        private void BtnClear_Click(object sender, RoutedEventArgs e)
        {
            listBox.Items.Clear();
            txtStatus.Text = "记录已清空。";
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