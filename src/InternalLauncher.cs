using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

namespace Cs2External
{
    internal static class InternalProgram
    {
        [STAThread]
        private static int Main(string[] args)
        {
            Native.EnableDpiAwareness();
            string option = "";
            if (args.Length > 1 || (args.Length == 1 && args[0] != "--show" && args[0] != "--start" && args[0] != "--unload"))
            {
                MessageBox.Show("Open Matictf.exe to start. Insert opens the menu inside CS2.", "Matictf");
                return 1;
            }
            if (args.Length == 1 && args[0] == "--unload") option = " --unload";
            try
            {
                string root = AppDomain.CurrentDomain.BaseDirectory;
                string loaderPath = Path.Combine(root, "CS2Internal.Loader.exe");
                if (!File.Exists(loaderPath))
                {
                    MessageBox.Show("Keep the complete Matictf folder together. CS2Internal.Loader.exe is missing.", "Matictf");
                    return 1;
                }
                ProcessStartInfo info = new ProcessStartInfo(loaderPath, "--quiet" + option)
                {
                    UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = root,
                    RedirectStandardOutput = true, RedirectStandardError = true
                };
                using (Process loader = Process.Start(info))
                {
                    if (loader == null) return 1;
                    // Loader diagnostics are bounded; both streams drain before waiting for exit.
                    System.Threading.Tasks.Task<string> output = loader.StandardOutput.ReadToEndAsync();
                    System.Threading.Tasks.Task<string> errors = loader.StandardError.ReadToEndAsync();
                    if (!loader.WaitForExit(45000))
                    {
                        MessageBox.Show("Startup has not finished. Check internal.log before retrying.", "Matictf");
                        return 1;
                    }
                    if (loader.ExitCode != 0)
                    {
                        string diagnostic = (output.Result + "\n" + errors.Result).Trim();
                        MessageBox.Show(diagnostic.Length > 0 ? diagnostic : "Startup failed. Check internal.log.", "Matictf");
                    }
                    return loader.ExitCode;
                }
            }
            catch (Win32Exception ex) { MessageBox.Show(ex.Message, "Matictf"); return 1; }
            catch (IOException ex) { MessageBox.Show(ex.Message, "Matictf"); return 1; }
        }
    }
}
