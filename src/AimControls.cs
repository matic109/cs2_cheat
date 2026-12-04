// Built by Olivia — https://discord.gg/TuYdwURgMH
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace Cs2External
{
    internal sealed class AimControls : UserControl
    {
        private readonly Settings settings;
        private readonly Action changed;
        private readonly CheckBox enabled, walls, team, circle;
        private readonly CheckBox[] parts = new CheckBox[6];
        private readonly RadioButton hold, toggle;
        private readonly NumericUpDown radius, smoothing;
        private readonly Button key;
        private readonly Label state;
        private readonly Timer captureTimer;
        private readonly bool[] previous = new bool[255];
        private bool syncing, binding;

        [DllImport("user32.dll")]
        private static extern uint MapVirtualKey(uint code, uint kind);

        internal AimControls(Settings settings, Action changed)
        {
            this.settings = settings;
            this.changed = changed;
            Name = "AimSettings";
            Size = new Size(656, 390);
            Dock = DockStyle.Fill;
            BackColor = GuiTheme.Background;
            ForeColor = GuiTheme.Text;
            Font = GuiTheme.BodyFont;
            TableLayoutPanel layout = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2,
                Margin = Padding.Empty, Padding = Padding.Empty, BackColor = BackColor };
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 57));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 43));
            ThemeCard activation = Card("Aim helper", "aim", new Padding(0, 0, 7, 7));
            ThemeCard body = Card("Target body parts", "body", new Padding(7, 0, 0, 7));
            ThemeCard tuning = Card("Aim settings", "tuning", new Padding(0, 7, 7, 0));
            ThemeCard live = Card("Aim status", "status", new Padding(7, 7, 0, 0));
            layout.Controls.Add(activation, 0, 0); layout.Controls.Add(body, 1, 0);
            layout.Controls.Add(tuning, 0, 1); layout.Controls.Add(live, 1, 1);
            Controls.Add(layout);
            enabled = new ThemeCheckBox { Name = "AimEnabled", AccessibleName = "Enable aim helper", SwitchStyle = true,
                Bounds = new Rectangle(268, 5, 38, 22), Anchor = AnchorStyles.Top | AnchorStyles.Right };
            enabled.CheckedChanged += delegate { Changed(); };
            activation.Controls.Add(enabled);
            activation.Controls.Add(GuiTheme.Label("Activation key", new Rectangle(14, 44, 128, 29)));
            key = new ThemeButton { Name = "AimKey", AccessibleName = "Activation key", Bounds = new Rectangle(144, 44, 162, 29),
                Anchor = AnchorStyles.Top | AnchorStyles.Right };
            key.Click += delegate { BeginBinding(); };
            activation.Controls.Add(key);
            activation.Controls.Add(GuiTheme.Label("Activation mode", new Rectangle(14, 84, 128, 27)));
            Panel modes = new Panel { Bounds = new Rectangle(144, 84, 162, 27), Anchor = AnchorStyles.Top | AnchorStyles.Right };
            hold = new ThemeRadioButton { Name = "AimHold", Text = "Hold", Bounds = new Rectangle(0, 0, 79, 27) };
            toggle = new ThemeRadioButton { Name = "AimToggle", Text = "Toggle", Bounds = new Rectangle(83, 0, 79, 27) };
            hold.CheckedChanged += delegate { if (hold.Checked) Changed(); };
            toggle.CheckedChanged += delegate { if (toggle.Checked) Changed(); };
            modes.Controls.AddRange(new Control[] { hold, toggle }); activation.Controls.Add(modes);
            walls = Check(activation, "Wall check", "AimWallCheck", 124);
            team = Check(activation, "Skip teammates", "AimTeamCheck", 160);
            string[] names = { "Head", "Neck", "Chest", "Pelvis", "Arms", "Legs" };
            for (int i = 0; i < parts.Length; i++)
            {
                parts[i] = Check(body, names[i], "AimPart" + names[i], 42 + i * 26);
            }
            tuning.Controls.Add(GuiTheme.Label("Aim radius / pixels", new Rectangle(14, 39, 218, 23)));
            radius = Number(tuning, "AimRadius", 10, 600, 10, 41);
            tuning.Controls.Add(new ThemeSlider(radius) { Name = "AimRadiusSlider", AccessibleName = "Aim radius / pixels",
                Bounds = new Rectangle(12, 61, 296, 18), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right });
            tuning.Controls.Add(GuiTheme.Label("Smoothing", new Rectangle(14, 81, 218, 23)));
            smoothing = Number(tuning, "AimSmoothing", 1, 30, 1, 83);
            tuning.Controls.Add(new ThemeSlider(smoothing) { Name = "AimSmoothingSlider", AccessibleName = "Smoothing",
                Bounds = new Rectangle(12, 103, 296, 18), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right });
            circle = Check(tuning, "Show aim circle", "AimDrawFov", 124);
            state = GuiTheme.Label("Start the helper to see aim status.", new Rectangle(15, 44, 290, 56));
            state.Name = "AimStatus"; state.TextAlign = ContentAlignment.TopLeft;
            state.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            live.Controls.Add(state);
            live.Controls.Add(GuiTheme.Label("Aim pauses while this menu has focus.", new Rectangle(15, 111, 290, 35), true));
            captureTimer = new Timer { Interval = 16 };
            captureTimer.Tick += delegate { CaptureKey(); };
            Sync();
        }

        private static ThemeCard Card(string title, string icon, Padding margin)
        {
            return new ThemeCard(title, icon) { Size = new Size(320, 216), Dock = DockStyle.Fill, Margin = margin };
        }
        private CheckBox Check(Control parent, string text, string name, int y)
        {
            CheckBox control = new ThemeCheckBox { Text = text, Name = name, AccessibleName = text,
                Bounds = new Rectangle(14, y, 292, 27), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            control.CheckedChanged += delegate { Changed(); };
            parent.Controls.Add(control);
            return control;
        }
        private NumericUpDown Number(Control parent, string name, int minimum, int maximum, int increment, int y)
        {
            NumericUpDown number = new ThemeNumber { Name = name, Bounds = new Rectangle(244, y, 62, 22),
                Minimum = minimum, Maximum = maximum, Increment = increment, Anchor = AnchorStyles.Top | AnchorStyles.Right };
            number.ValueChanged += delegate { Changed(); };
            parent.Controls.Add(number);
            return number;
        }
        internal static bool KeyAllowed(int value)
        {
            if (value < 1 || value > 254) return false;
            switch ((Keys)value)
            {
                case Keys.Insert: case Keys.End: case Keys.Escape: case Keys.Tab: case Keys.Up: case Keys.Down:
                case Keys.Left: case Keys.Right: case Keys.Enter: case Keys.F6: case Keys.F7: case Keys.F8: case Keys.F9: case Keys.F10:
                    return false;
            }
            return value == 1 || value == 2 || value == 4 || value == 5 || value == 6 || MapVirtualKey((uint)value, 0) != 0;
        }
        internal static string KeyName(int value)
        {
            switch (value)
            {
                case 1: return "Left mouse"; case 2: return "Right mouse"; case 4: return "Middle mouse";
                case 5: return "Mouse 4"; case 6: return "Mouse 5";
                default: return ((Keys)value).ToString();
            }
        }
        private void BeginBinding()
        {
            binding = true;
            for (int i = 1; i < previous.Length; i++) previous[i] = (Native.GetAsyncKeyState(i) & 0x8000) != 0;
            key.Text = "Press key / Esc cancels";
            key.Focus();
            captureTimer.Start();
        }
        private void CaptureKey()
        {
            Form form = FindForm();
            if (!binding || form == null || !form.ContainsFocus) { EndBinding(); return; }
            for (int i = 1; i < previous.Length; i++)
            {
                bool down = (Native.GetAsyncKeyState(i) & 0x8000) != 0;
                bool edge = down && !previous[i]; previous[i] = down;
                if (!edge) continue;
                if (i == (int)Keys.Escape) { EndBinding(); return; }
                if (!KeyAllowed(i)) continue;
                settings.AimKey = i;
                EndBinding(); changed(); return;
            }
        }
        private void EndBinding()
        {
            binding = false; captureTimer.Stop(); key.Text = KeyName(settings.AimKey);
        }
        private void Changed()
        {
            if (syncing || enabled == null || walls == null || team == null || toggle == null || circle == null || radius == null || smoothing == null) return;
            for (int i = 0; i < parts.Length; i++) if (parts[i] == null) return;
            settings.AimEnabled = enabled.Checked; settings.AimWallCheck = walls.Checked; settings.AimTeamCheck = team.Checked;
            settings.AimToggle = toggle.Checked; settings.AimDrawFov = circle.Checked;
            settings.AimFov = (int)radius.Value; settings.AimSmoothing = (int)smoothing.Value;
            settings.AimParts = 0;
            for (int i = 0; i < parts.Length; i++) if (parts[i].Checked) settings.AimParts |= 1 << i;
            changed();
        }
        internal void Sync()
        {
            syncing = true;
            enabled.Checked = settings.AimEnabled; walls.Checked = settings.AimWallCheck; team.Checked = settings.AimTeamCheck;
            toggle.Checked = settings.AimToggle; hold.Checked = !settings.AimToggle; circle.Checked = settings.AimDrawFov;
            radius.Value = settings.AimFov; smoothing.Value = settings.AimSmoothing;
            for (int i = 0; i < parts.Length; i++) parts[i].Checked = (settings.AimParts & (1 << i)) != 0;
            if (!binding) key.Text = KeyName(settings.AimKey);
            syncing = false;
        }
        internal void SetStatus(string text) { if (state.Text != text) state.Text = text; }
        protected override void Dispose(bool disposing)
        {
            if (disposing) captureTimer.Dispose();
            base.Dispose(disposing);
        }
    }
}
