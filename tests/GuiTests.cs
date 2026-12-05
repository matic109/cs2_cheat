// Built by Olivia — https://discord.gg/TuYdwURgMH
using System;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace Cs2External.Tests
{
    internal static class GuiTests
    {
        private static int checks;
        private static void Check(bool value, string message)
        {
            if (!value) throw new InvalidOperationException(message);
            checks++;
        }
        private static T Find<T>(Control parent, string name) where T : Control
        {
            Control[] matches = parent.Controls.Find(name, true);
            Check(matches.Length == 1 && matches[0] is T, "Missing GUI control: " + name);
            return (T)matches[0];
        }
        private static int Count<T>(Control parent) where T : Control
        {
            int count = 0;
            foreach (Control child in parent.Controls) count += (child is T ? 1 : 0) + Count<T>(child);
            return count;
        }
        private static string ClippedControl(Control parent)
        {
            foreach (Control child in parent.Controls)
            {
                if ((child is Button || child is CheckBox || child is RadioButton || child is NumericUpDown || child is ThemeSlider) &&
                    !parent.ClientRectangle.Contains(child.Bounds)) return child.Name + " " + child.Bounds + " in " + parent.ClientRectangle;
                string nested = ClippedControl(child);
                if (nested != null) return nested;
            }
            return null;
        }
        private static void Preview(SettingsWindow panel, string path)
        {
            Application.DoEvents();
            using (Bitmap image = new Bitmap(panel.Width, panel.Height))
            {
                panel.DrawToBitmap(image, new Rectangle(Point.Empty, image.Size));
                image.Save(path);
            }
        }
        [STAThread]
        private static int Main(string[] args)
        {
            try
            {
                Native.EnableDpiAwareness(); Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
                string root = args[0], path = Path.Combine(root, "build", "internal", "gui-settings-test.ini");
                Settings settings = new Settings();
                int starts = 0, stops = 0, edits = 0;
                using (SettingsWindow panel = new SettingsWindow(settings, delegate {
                    string error; Check(settings.Save(path, out error), "GUI settings save failed: " + error); edits++;
                }, delegate { }, true, delegate { starts++; }, delegate { stops++; }))
                {
                    panel.Show(); Application.DoEvents();
                    Check(panel.Text == "Matictf / Settings" && panel.Controls.Find("AttributionLink",true).Length == 0,
                        "The client name or footer did not match the requested appearance.");
                    TabControl tabs = Find<TabControl>(panel, "FeatureTabs");
                    Check(tabs.TabPages.Count == 3 && tabs.TabPages[0].Name == "VisualsPage" && tabs.TabPages[1].Name == "AimPage" &&
                        tabs.TabPages[2].Name == "StreamerPage", "The Streamer page did not preserve the existing pages.");
                    Check(Count<CheckBox>(panel) == 19 && Count<NumericUpDown>(panel) == 3 && Count<RadioButton>(panel) == 2,
                        "The Streamer page changed unrelated settings controls.");
                    string clipped = ClippedControl(panel);
                    Check(clipped == null, "A settings control is clipped: " + clipped);
                    Check(tabs.SelectedTab.Name == "AimPage", "The aim helper was hidden on startup.");
                    Find<CheckBox>(panel, "AimEnabled").Checked = true;
                    Find<CheckBox>(panel, "AimPartHead").Checked = false;
                    Find<CheckBox>(panel, "AimPartChest").Checked = true;
                    Find<CheckBox>(panel, "AimWallCheck").Checked = false;
                    Find<CheckBox>(panel, "AimTeamCheck").Checked = false;
                    Find<RadioButton>(panel, "AimToggle").Checked = true;
                    Find<NumericUpDown>(panel, "AimRadius").Value = 230;
                    Find<NumericUpDown>(panel, "AimSmoothing").Value = 11;
                    Find<Button>(panel, "StreamerNavigation").PerformClick();
                    Check(tabs.SelectedTab.Name == "StreamerPage", "Streamer sidebar navigation did not open its page.");
                    Check(!Find<CheckBox>(panel, "StreamerMode").Checked, "Streamer mode was enabled by default.");
                    Find<CheckBox>(panel, "StreamerMode").Checked = true;
                    Preview(panel, Path.Combine(root, "build", "internal", "streamer-gui-preview.png"));
                    Find<Button>(panel, "StartHelper").PerformClick();
                    Find<Button>(panel, "UnloadHelper").PerformClick();
                    Settings loaded = Settings.Load(path);
                    Check(loaded.AimEnabled && loaded.AimParts == 4 && loaded.AimToggle && !loaded.AimWallCheck &&
                        !loaded.AimTeamCheck && loaded.AimFov == 230 && loaded.AimSmoothing == 11,
                        "GUI edits did not reach the saved runtime settings.");
                    Check(loaded.StreamerMode, "Streamer mode did not persist through the GUI settings writer.");
                    Settings copied = new Settings(); copied.CopyFrom(loaded);
                    Check(copied.StreamerMode, "Synchronizing settings discarded the Streamer selection.");
                    Check(starts == 1 && stops == 1 && edits >= 8, "GUI actions were not connected.");
                    settings.AimEnabled = false; settings.AimParts = 5; settings.AimKey = 5; settings.AimToggle = false;
                    settings.StreamerMode = false;
                    panel.Sync();
                    Check(!Find<CheckBox>(panel, "AimEnabled").Checked && Find<CheckBox>(panel, "AimPartHead").Checked &&
                        Find<CheckBox>(panel, "AimPartChest").Checked && Find<RadioButton>(panel, "AimHold").Checked &&
                         Find<Button>(panel, "AimKey").Text == "Mouse 4", "Runtime settings did not synchronize back into the GUI.");
                    Check(!Find<CheckBox>(panel, "StreamerMode").Checked, "Runtime Streamer mode did not synchronize back into the GUI.");
                    Find<Button>(panel, "AimNavigation").PerformClick();
                    panel.SetAimStatus("Ready / hold Mouse 4 to aim.");
                    Preview(panel, Path.Combine(root, "build", "internal", "aim-gui-preview.png"));
                    Find<Button>(panel, "VisualsNavigation").PerformClick();
                    Check(tabs.SelectedTab.Name == "VisualsPage", "The Visuals sidebar entry did not open its original page.");
                    Preview(panel, Path.Combine(root, "build", "internal", "visuals-gui-preview.png"));
                    Find<Button>(panel, "AimNavigation").PerformClick();
                    Check(tabs.SelectedTab.Name == "AimPage", "The aim sidebar entry did not reopen its original page.");
                    panel.AllowClose = true; panel.Close();
                }
                File.Delete(path);
                Console.WriteLine("PASS: " + checks + " GUI checks; visible aim tab, control bindings, persistence, start/unload actions and synchronization.");
                return 0;
            }
            catch (Exception ex) { Console.Error.WriteLine("FAIL: " + ex.Message); return 1; }
        }
    }
}
