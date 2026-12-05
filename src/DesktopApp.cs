// Built by Olivia — https://discord.gg/TuYdwURgMH
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Threading;
using System.Windows.Forms;

namespace Cs2External
{
    internal sealed class SettingsWindow : Form
    {
        private readonly Settings settings;
        private readonly Action changed;
        private readonly CheckBox enabled, boxes, names, health, distances, teammates, glow, colors, streamerMode;
        private readonly NumericUpDown range;
        private readonly Label status;
        private readonly AimControls aimControls;
        private bool syncing;
        internal bool AllowClose;

        internal SettingsWindow(Settings settings, Action changed, Action reload, bool internalMode = false,
            Action start = null, Action unload = null)
        {
            SuspendLayout();
            this.settings = settings;
            this.changed = changed;
            Text = internalMode ? "Matictf / Settings" : "Matictf / External";
            Name = internalMode ? "InternalControlPanel" : "ExternalControlPanel";
            ClientSize = new Size(920, 578);
            FormBorderStyle = FormBorderStyle.None;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = GuiTheme.Background;
            ForeColor = GuiTheme.Text;
            Font = GuiTheme.BodyFont;
            AutoScaleDimensions = new SizeF(96, 96);
            AutoScaleMode = AutoScaleMode.Dpi;
            Icon = SystemIcons.Application;
            DoubleBuffered = true;

            Panel sidebar = new Panel { Bounds = new Rectangle(0, 0, 224, 578), BackColor = BackColor,
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left };
            sidebar.Paint += delegate(object sender, PaintEventArgs e)
            {
                using (Pen line = new Pen(Color.FromArgb(31, 31, 31)))
                { e.Graphics.DrawLine(line, sidebar.Width - 1, 0, sidebar.Width - 1, sidebar.Height); e.Graphics.DrawLine(line, 0, 64, sidebar.Width, 64); }
            };
            BrandMark brand = new BrandMark { Bounds = new Rectangle(0, 0, 223, 64), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            brand.MouseDown += GuiTheme.DragWindow;
            sidebar.Controls.Add(brand);
            sidebar.Controls.Add(GuiTheme.Label("CONTROLS", new Rectangle(25, 81, 174, 21), true));
            NavigationButton visualNavigation = new NavigationButton { Name = "VisualsNavigation", Text = "Visuals", IconKind = "visuals",
                Bounds = new Rectangle(17, internalMode ? 160 : 112, 190, 42), Selected = !internalMode };
            sidebar.Controls.Add(visualNavigation);
            sidebar.Controls.Add(GuiTheme.Label(internalMode ? "Insert   /   show menu\nEnd      /   unload helper" : "Insert   /   show menu\nEnd      /   exit",
                new Rectangle(27, 499, 175, 46), true));
            Controls.Add(sidebar);

            Panel header = new Panel { Bounds = new Rectangle(224, 0, 696, 64), BackColor = BackColor,
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            header.Paint += delegate(object sender, PaintEventArgs e)
            {
                using (Pen line = new Pen(Color.FromArgb(31, 31, 31))) e.Graphics.DrawLine(line, 0, header.Height - 1, header.Width, header.Height - 1);
            };
            header.MouseDown += GuiTheme.DragWindow;
            Label pageTitle = GuiTheme.Label(internalMode ? "Aim helper" : "Visuals", new Rectangle(23, 19, 300, 26));
            pageTitle.Font = GuiTheme.HeadingFont; pageTitle.MouseDown += GuiTheme.DragWindow;
            Label context = GuiTheme.Label(internalMode ? "CS2 / INTERNAL" : "CS2 / EXTERNAL", new Rectangle(425, 21, 175, 22), true);
            context.TextAlign = ContentAlignment.MiddleRight; context.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            ThemeButton minimize = new ThemeButton { Name = "MinimizeWindow", Text = "−", Bounds = new Rectangle(619, 17, 28, 29),
                Anchor = AnchorStyles.Top | AnchorStyles.Right, AccessibleName = "Minimize window" };
            ThemeButton close = new ThemeButton { Name = "CloseWindow", Text = "×", Bounds = new Rectangle(655, 17, 28, 29),
                Anchor = AnchorStyles.Top | AnchorStyles.Right, AccessibleName = "Hide menu" };
            minimize.Click += delegate { WindowState = FormWindowState.Minimized; };
            close.Click += delegate { Close(); };
            header.Controls.AddRange(new Control[] { pageTitle, context, minimize, close });
            Controls.Add(header);

            Panel content = new Panel { Name = "SettingsContent", Bounds = new Rectangle(244, 81, 656, 390),
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right, BackColor = BackColor };
            Panel visualContent = new Panel { Size = new Size(656, 390), Dock = DockStyle.Fill, BackColor = BackColor };
            TableLayoutPanel visualLayout = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2,
                BackColor = BackColor, Margin = Padding.Empty, Padding = Padding.Empty };
            visualLayout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            visualLayout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            visualLayout.RowStyles.Add(new RowStyle(SizeType.Percent, 40));
            visualLayout.RowStyles.Add(new RowStyle(SizeType.Percent, 60));
            ThemeCard options = new ThemeCard("Visuals", "visuals") { Dock = DockStyle.Fill, Margin = new Padding(0, 0, 7, 0) };
            ThemeCard distanceCard = new ThemeCard("Display distance", "distance") { Dock = DockStyle.Fill, Margin = new Padding(7, 0, 0, 7) };
            ThemeCard colorCard = new ThemeCard(internalMode ? "Visibility colors" : "Spotting colors", "visuals") { Dock = DockStyle.Fill, Margin = new Padding(7, 7, 0, 0) };
            visualLayout.Controls.Add(options, 0, 0); visualLayout.SetRowSpan(options, 2);
            visualLayout.Controls.Add(distanceCard, 1, 0); visualLayout.Controls.Add(colorCard, 1, 1);
            visualContent.Controls.Add(visualLayout);
            enabled = Toggle(options, "Enable ESP", "VisualsEnabled", 5, true);
            boxes = Toggle(options, "Player boxes", "VisualsBoxes", 45);
            names = Toggle(options, "Player names", "VisualsNames", 80);
            health = Toggle(options, "Health bars", "VisualsHealth", 115);
            distances = Toggle(options, "Distance labels", "VisualsDistances", 150);
            teammates = Toggle(options, "Show teammates", "VisualsTeammates", 185);
            glow = Toggle(options, "Body glow (F10)", "VisualsGlow", 220);
            colors = Toggle(options, internalMode ? "Visibility colors" : "Spotting colors", "VisualsColors", 255);
            options.Controls.Add(GuiTheme.Label("F6  ESP     F7  teammates\nF8  names   F10  body glow", new Rectangle(15, 322, 290, 44), true));
            distanceCard.Controls.Add(GuiTheme.Label("Max distance / metres", new Rectangle(14, 45, 216, 24)));
            range = new ThemeNumber { Name = "VisualsRange", Bounds = new Rectangle(236, 49, 70, 22), Minimum = 0,
                Maximum = 1000, Increment = 25, Anchor = AnchorStyles.Top | AnchorStyles.Right };
            range.ValueChanged += delegate { Changed(); };
            distanceCard.Controls.Add(range);
            distanceCard.Controls.Add(new ThemeSlider(range) { Name = "VisualsRangeSlider", AccessibleName = "Max distance / metres",
                Bounds = new Rectangle(12, 82, 296, 20), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right });
            distanceCard.Controls.Add(GuiTheme.Label("0 = unlimited distance", new Rectangle(14, 111, 290, 24), true));
            Color[] indicators = internalMode ? new Color[] { Color.FromArgb(77, 235, 128), Color.FromArgb(255, 71, 77), Color.FromArgb(163, 173, 194) } :
                new Color[] { Color.FromArgb(86, 182, 116), Color.FromArgb(218, 137, 64), Color.FromArgb(120, 120, 120) };
            string[] descriptions = internalMode ? new string[] { "Visible on screen", "Behind cover", "Scene depth unavailable" } :
                new string[] { "Spotted by you", "Unspotted", "Spotting unavailable" };
            for (int i = 0; i < indicators.Length; i++)
            {
                colorCard.Controls.Add(new Label { Text = "●", ForeColor = indicators[i], Bounds = new Rectangle(14, 46 + i * 32, 18, 24) });
                colorCard.Controls.Add(GuiTheme.Label(descriptions[i], new Rectangle(36, 46 + i * 32, 265, 24)));
            }
            colorCard.Controls.Add(GuiTheme.Label(internalMode ? "Checks exposed body parts against depth." : "Network spotting can lag behind cover.",
                new Rectangle(14, 145, 290, 29), true));
            ThemeButton refresh = Button("Reload offsets", "ReloadOffsets", delegate { reload(); });
            refresh.Bounds = new Rectangle(14, 184, 292, 29); refresh.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            colorCard.Controls.Add(refresh);
            if (internalMode)
            {
                SidebarTabs tabs = new SidebarTabs { Name = "FeatureTabs", Size = content.Size, Dock = DockStyle.Fill };
                TabPage visuals = new TabPage("Visuals") { Name = "VisualsPage", BackColor = BackColor, ForeColor = ForeColor, Padding = Padding.Empty };
                TabPage aim = new TabPage("Aim helper") { Name = "AimPage", BackColor = BackColor, ForeColor = ForeColor, Padding = Padding.Empty };
                TabPage streamer = new TabPage("Streamer") { Name = "StreamerPage", BackColor = BackColor, ForeColor = ForeColor, Padding = Padding.Empty };
                visuals.Controls.Add(visualContent);
                aimControls = new AimControls(settings, delegate { if (!syncing) changed(); });
                aim.Controls.Add(aimControls);
                NavigationButton aimNavigation = new NavigationButton { Name = "AimNavigation", Text = "Aim helper", IconKind = "aim",
                    Bounds = new Rectangle(17, 112, 190, 42), Selected = true };
                sidebar.Controls.Add(aimNavigation);
                NavigationButton streamerNavigation = new NavigationButton { Name = "StreamerNavigation", Text = "Streamer", IconKind = "aim",
                    Bounds = new Rectangle(17, 208, 190, 42) };
                sidebar.Controls.Add(streamerNavigation);
                ThemeCard streamerCard = new ThemeCard("Streamer Mode", "aim") { Bounds = new Rectangle(0, 0, 320, 160) };
                streamerMode = Toggle(streamerCard, "Streamer Mode", "StreamerMode", 5, true);
                streamerCard.Controls.Add(GuiTheme.Label("ESP, body glow, boxes and aim preview\nmove to the excluded overlay window.",
                    new Rectangle(14, 45, 292, 52)));
                streamerCard.Controls.Add(GuiTheme.Label("Aim settings and input stay unchanged.", new Rectangle(14, 116, 292, 29), true));
                streamer.Controls.Add(streamerCard);
                ThemeCard captureCard = new ThemeCard("Capture routing", "aim") { Bounds = new Rectangle(336, 0, 320, 215) };
                captureCard.Controls.Add(GuiTheme.Label("Local overlay stays visible.\nUses Windows capture exclusion.", new Rectangle(14, 45, 292, 54)));
                captureCard.Controls.Add(GuiTheme.Label("Windowed / borderless required.\nVerify with a short Medal clip.\nRuntime failures appear in the game HUD.",
                    new Rectangle(14, 116, 292, 80), true));
                streamer.Controls.Add(captureCard);
                tabs.TabPages.AddRange(new TabPage[] { visuals, aim, streamer });
                Action updateNavigation = delegate
                {
                    bool aiming = tabs.SelectedTab == aim;
                    aimNavigation.Selected = aiming; visualNavigation.Selected = tabs.SelectedTab == visuals;
                    streamerNavigation.Selected = tabs.SelectedTab == streamer;
                    aimNavigation.Invalidate(); visualNavigation.Invalidate(); streamerNavigation.Invalidate();
                    pageTitle.Text = tabs.SelectedTab.Text;
                };
                aimNavigation.Click += delegate { tabs.SelectedTab = aim; };
                visualNavigation.Click += delegate { tabs.SelectedTab = visuals; };
                streamerNavigation.Click += delegate { tabs.SelectedTab = streamer; };
                tabs.SelectedIndexChanged += delegate { updateNavigation(); };
                tabs.SelectedTab = aim; updateNavigation();
                content.Controls.Add(tabs);
            }
            else content.Controls.Add(visualContent);
            Controls.Add(content);

            status = GuiTheme.Label("Waiting for CS2...", new Rectangle(264, 486, 630, 35), true);
            status.Name = "ConnectionStatus"; status.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(status);
            FlowLayoutPanel actions = new FlowLayoutPanel { Bounds = new Rectangle(244, 537, 656, 35), WrapContents = false,
                Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right, BackColor = Color.Transparent };
            if (internalMode)
            {
                ThemeButton launch = Button("Start helper", "StartHelper", delegate { if (start != null) start(); });
                launch.Accent = true;
                actions.Controls.Add(launch);
                actions.Controls.Add(Button("Unload helper", "UnloadHelper", delegate { if (unload != null) unload(); }));
            }
            actions.Controls.Add(Button("Hide menu", "HideMenu", delegate { Hide(); }));
            actions.Controls.Add(GuiTheme.Label("Changes apply immediately", new Rectangle(0, 0, 184, 34), true));
            Controls.Add(actions);
            Sync();
            ResumeLayout(true);
        }

        private CheckBox Toggle(Control parent, string text, string name, int y, bool switchStyle = false)
        {
            CheckBox control = new ThemeCheckBox { Text = switchStyle ? "" : text, AccessibleName = text, Name = name, SwitchStyle = switchStyle,
                Bounds = switchStyle ? new Rectangle(268, y, 38, 22) : new Rectangle(14, y, 292, 29),
                Anchor = switchStyle ? AnchorStyles.Top | AnchorStyles.Right : AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            control.CheckedChanged += delegate { Changed(); };
            parent.Controls.Add(control);
            return control;
        }

        private static ThemeButton Button(string text, string name, EventHandler click)
        {
            ThemeButton button = new ThemeButton { Text = text, Name = name, Size = new Size(140, 34), Margin = new Padding(0, 0, 12, 0) };
            button.Click += click;
            return button;
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            base.OnPaintBackground(e);
            Rectangle glow = new Rectangle(Width - 400, Height - 260, 580, 440);
            using (GraphicsPath path = new GraphicsPath())
            {
                path.AddEllipse(glow);
                using (PathGradientBrush brush = new PathGradientBrush(path))
                {
                    brush.CenterColor = Color.FromArgb(28, 130, 12, 7);
                    brush.SurroundColors = new Color[] { Color.FromArgb(0, 130, 12, 7) };
                    e.Graphics.FillPath(brush, path);
                }
            }
            using (Pen outline = new Pen(GuiTheme.Border)) e.Graphics.DrawRectangle(outline, 0, 0, Width - 1, Height - 1);
            using (SolidBrush accent = new SolidBrush(GuiTheme.Accent))
                e.Graphics.FillEllipse(accent, GuiTheme.Px(this, 247), GuiTheme.Px(this, 496), GuiTheme.Px(this, 5), GuiTheme.Px(this, 5));
        }

        private void Changed()
        {
            if (syncing) return;
            settings.Enabled = enabled.Checked;
            settings.Boxes = boxes.Checked;
            settings.Names = names.Checked;
            settings.Health = health.Checked;
            settings.Distances = distances.Checked;
            settings.Teammates = teammates.Checked;
            settings.Glow = glow.Checked;
            settings.VisibilityColors = colors.Checked;
            if (streamerMode != null) settings.StreamerMode = streamerMode.Checked;
            settings.MaxDistance = (int)range.Value;
            changed();
        }

        internal void Sync()
        {
            syncing = true;
            enabled.Checked = settings.Enabled; boxes.Checked = settings.Boxes;
            names.Checked = settings.Names; health.Checked = settings.Health;
            distances.Checked = settings.Distances; teammates.Checked = settings.Teammates;
            glow.Checked = settings.Glow; colors.Checked = settings.VisibilityColors;
            if (streamerMode != null) streamerMode.Checked = settings.StreamerMode;
            range.Value = settings.MaxDistance;
            if (aimControls != null) aimControls.Sync();
            syncing = false;
        }

        internal void SetStatus(string text)
        {
            if (status.Text != text) status.Text = text;
        }
        internal void SetAimStatus(string text) { if (aimControls != null) aimControls.SetStatus(text); }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (!AllowClose && e.CloseReason == CloseReason.UserClosing) { e.Cancel = true; Hide(); }
            base.OnFormClosing(e);
        }
    }

    internal sealed class OverlayWindow : Form
    {
        private readonly Settings settings;
        private readonly OverlayRenderer renderer = new OverlayRenderer();
        private LayeredSurface surface;

        internal OverlayWindow(Settings settings)
        {
            this.settings = settings;
            FormBorderStyle = FormBorderStyle.None;
            ShowInTaskbar = false;
            TopMost = true;
            AutoScaleMode = AutoScaleMode.None;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint, true);
        }

        protected override bool ShowWithoutActivation { get { return true; } }
        protected override CreateParams CreateParams
        {
            get
            {
                CreateParams parameters = base.CreateParams;
                // Layered, click-through, tool window, never activate.
                parameters.ExStyle |= 0x80000 | 0x20 | 0x80 | 0x08000000;
                return parameters;
            }
        }

        protected override void WndProc(ref Message message)
        {
            if (message.Msg == 0x84) { message.Result = new IntPtr(-1); return; }
            if (message.Msg == 0x21) { message.Result = new IntPtr(3); return; }
            base.WndProc(ref message);
        }

        internal bool Prepare(Rectangle bounds, out string error)
        {
            error = null;
            if (surface == null || surface.Size != bounds.Size)
            {
                LayeredSurface replacement;
                if (!LayeredSurface.TryCreate(bounds.Size, out replacement, out error)) return false;
                if (surface != null) surface.Dispose();
                surface = replacement;
            }
            if (Bounds != bounds) Bounds = bounds;
            return true;
        }

        internal bool Present(Frame frame, out string error)
        {
            error = null;
            if (surface == null) { error = "Overlay surface is unavailable."; return false; }
            renderer.Draw(surface.Canvas, surface.Size, frame, settings);
            // Present synchronously instead of queuing an additional WM_PAINT frame.
            if (!surface.Present(Handle, Location, out error)) return false;
            if (!Visible) Show();
            return true;
        }

        protected override void OnPaintBackground(PaintEventArgs e) { }
        protected override void OnPaint(PaintEventArgs e) { }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                if (surface != null) { surface.Dispose(); surface = null; }
                renderer.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    // The timer only posts a single UI callback. Memory and GDI resources stay on the UI thread.
    internal sealed class UiPulse : IDisposable
    {
        private readonly Control dispatcher;
        private readonly Action tick;
        private readonly System.Threading.Timer timer;
        private readonly bool highResolution;
        private int pending, stopped;

        internal UiPulse(Control dispatcher, Action tick)
        {
            this.dispatcher = dispatcher;
            this.tick = tick;
            highResolution = Native.timeBeginPeriod(1) == 0;
            timer = new System.Threading.Timer(Queue, null, 0, 4);
        }

        private void Queue(object state)
        {
            if (Thread.VolatileRead(ref stopped) != 0 || Interlocked.CompareExchange(ref pending, 1, 0) != 0) return;
            try
            {
                dispatcher.BeginInvoke((MethodInvoker)delegate
                {
                    try { if (Thread.VolatileRead(ref stopped) == 0) tick(); }
                    finally { Interlocked.Exchange(ref pending, 0); }
                });
            }
            catch (InvalidOperationException) { Interlocked.Exchange(ref pending, 0); }
        }

        public void Dispose()
        {
            if (Interlocked.Exchange(ref stopped, 1) != 0) return;
            using (ManualResetEvent finished = new ManualResetEvent(false))
                if (timer.Dispose(finished)) finished.WaitOne(2000);
            if (highResolution) Native.timeEndPeriod(1);
        }
    }

    internal sealed class DesktopApp : ApplicationContext
    {
        private readonly string root = AppDomain.CurrentDomain.BaseDirectory;
        private readonly Settings settings;
        private readonly SettingsWindow menu;
        private readonly OverlayWindow overlay;
        private readonly NotifyIcon tray;
        private readonly UiPulse timer;
        private readonly Stopwatch clock = Stopwatch.StartNew();
        private readonly int[] keyCodes = { 0x2D, 0x75, 0x76, 0x77, 0x78, 0x23, 0x79 };
        private readonly bool[] keyDown = new bool[7];
        private Process game;
        private ProcessMemory memory;
        private GameReader reader;
        private ulong client;
        private uint gameId;
        private long nextAttach;
        private bool closing;
        private string configError, saveError;
        private string connectionStatus = "Waiting for CS2...";

        internal DesktopApp()
        {
            settings = Settings.Load(Path.Combine(root, "settings.ini"));
            overlay = new OverlayWindow(settings);
            menu = new SettingsWindow(settings, SettingsChanged, ReloadOffsets);
            ContextMenuStrip trayMenu = new ContextMenuStrip();
            trayMenu.Items.Add("Open menu (Insert)", null, delegate { ShowMenu(); });
            trayMenu.Items.Add("Toggle ESP (F6)", null, delegate { settings.Enabled = !settings.Enabled; SettingsChanged(); });
            trayMenu.Items.Add(new ToolStripSeparator());
            trayMenu.Items.Add("Exit", null, delegate { ExitThread(); });
            tray = new NotifyIcon { Text = "CS2 External", Icon = SystemIcons.Application,
                ContextMenuStrip = trayMenu, Visible = true };
            tray.DoubleClick += delegate { ShowMenu(); };
            ReloadOffsets();
            menu.Show();
            timer = new UiPulse(menu, Tick);
        }

        private void ShowMenu()
        {
            menu.Show();
            if (menu.WindowState == FormWindowState.Minimized) menu.WindowState = FormWindowState.Normal;
            menu.Activate();
        }

        private void SettingsChanged()
        {
            settings.Save(Path.Combine(root, "settings.ini"), out saveError);
            menu.Sync();
        }

        private void ReloadOffsets()
        {
            Offsets offsets;
            reader = Offsets.TryLoad(Path.Combine(root, "offsets.ini"), out offsets, out configError)
                ? new GameReader(offsets) : null;
            overlay.Hide();
        }

        private void Attach()
        {
            nextAttach = clock.ElapsedMilliseconds + 2000;
            connectionStatus = "Waiting for CS2...";
            Process[] candidates;
            try { candidates = Process.GetProcessesByName("cs2"); }
            catch (Win32Exception ex) { connectionStatus = ex.Message; return; }
            try
            {
                foreach (Process candidate in candidates)
                {
                    ProcessMemory opened = null;
                    try
                    {
                        ProcessModule clientModule = null;
                        foreach (ProcessModule module in candidate.Modules)
                            if (String.Equals(module.ModuleName, "client.dll", StringComparison.OrdinalIgnoreCase))
                            { clientModule = module; break; }
                        if (clientModule == null) { connectionStatus = "Waiting for CS2 to finish loading..."; continue; }
                        int error;
                        if (!ProcessMemory.TryOpen((uint)candidate.Id, out opened, out error))
                        { connectionStatus = "Process access failed (Win32 " + error + ")."; continue; }
                        ulong address = (ulong)clientModule.BaseAddress.ToInt64();
                        if (!ProcessMemory.IsPointer(address)) continue;
                        client = address;
                        gameId = (uint)candidate.Id;
                        memory = opened;
                        opened = null;
                        game = candidate;
                        connectionStatus = "CS2 connected.";
                        break;
                    }
                    catch (Win32Exception ex) { connectionStatus = "Process access: " + ex.Message; }
                    catch (InvalidOperationException) { connectionStatus = "Waiting for CS2..."; }
                    finally { if (opened != null) opened.Dispose(); }
                }
            }
            finally { foreach (Process candidate in candidates) if (candidate != game) candidate.Dispose(); }
        }

        private void Detach()
        {
            overlay.Hide();
            if (memory != null) { memory.Dispose(); memory = null; }
            if (game != null) { game.Dispose(); game = null; }
            gameId = 0;
            client = 0;
            nextAttach = 0;
        }

        private void Keys(bool active)
        {
            for (int i = 0; i < keyCodes.Length; i++)
            {
                bool down = (Native.GetAsyncKeyState(keyCodes[i]) & 0x8000) != 0;
                bool pressed = down && !keyDown[i];
                keyDown[i] = down;
                if (!pressed || !active) continue;
                switch (i)
                {
                    case 0: if (menu.Visible) menu.Hide(); else ShowMenu(); break;
                    case 1: settings.Enabled = !settings.Enabled; SettingsChanged(); break;
                    case 2: settings.Teammates = !settings.Teammates; SettingsChanged(); break;
                    case 3: settings.Names = !settings.Names; SettingsChanged(); break;
                    case 4: ReloadOffsets(); break;
                    case 5: ExitThread(); return;
                    case 6: settings.Glow = !settings.Glow; SettingsChanged(); break;
                }
            }
        }

        private void Status(string text)
        {
            menu.SetStatus(saveError == null ? text : "Settings not saved: " + saveError);
        }

        private void Clear(string status)
        {
            overlay.Hide();
            Status(status);
        }

        private void Tick()
        {
            if (closing) return;
            if (memory != null && !memory.IsAlive) Detach();
            if (memory == null && clock.ElapsedMilliseconds >= nextAttach) Attach();
            IntPtr foreground = Native.GetForegroundWindow();
            uint foregroundId;
            Native.GetWindowThreadProcessId(foreground, out foregroundId);
            bool gameActive = gameId != 0 && foregroundId == gameId;
            Keys(gameActive || menu.ContainsFocus);
            if (closing) return;
            if (reader == null) { Clear("Offsets: " + configError); return; }
            if (memory == null) { Clear(connectionStatus); return; }
            if (!settings.Enabled) { Clear("ESP paused. F6 resumes it."); return; }
            if (!gameActive) { Clear("CS2 connected. Focus the game to display ESP."); return; }
            Native.Rect rect;
            Native.Point origin = new Native.Point();
            if (Native.IsIconic(foreground) || !Native.GetClientRect(foreground, out rect) ||
                !Native.ClientToScreen(foreground, ref origin)) { Clear("Waiting for the game window..."); return; }
            int width = rect.Right - rect.Left, height = rect.Bottom - rect.Top;
            if (width <= 0 || height <= 0 || width > 32768 || height > 32768)
            { Clear("Waiting for the game window..."); return; }
            Frame frame;
            string status;
            if (!reader.Capture(memory, client, out frame, out status)) { Clear(status); return; }
            Rectangle bounds = new Rectangle(origin.X, origin.Y, width, height);
            if (!overlay.Prepare(bounds, out status)) { Clear(status); return; }
            // Surface preparation can resize or allocate. Sample the camera again after it.
            if (!reader.RefreshCamera(memory, client, frame)) { Clear("Camera data unavailable."); return; }
            string presentationError;
            if (!overlay.Present(frame, out presentationError)) { Clear(presentationError); return; }
            // SetStatus avoids repainting the menu when the connection label is unchanged.
            int poses = 0;
            foreach (PlayerSample player in frame.Players) if (player.Pose != null) poses++;
            status = "Connected | " + frame.Players.Count + " players | " + poses + " poses ready";
            Status(status);
        }

        private void Cleanup()
        {
            if (closing) return;
            closing = true;
            // Stop the producer before disposing forms, native handles and UI resources.
            timer.Dispose();
            Detach();
            tray.Visible = false;
            ContextMenuStrip trayMenu = tray.ContextMenuStrip;
            tray.Dispose(); trayMenu.Dispose();
            overlay.Dispose();
            menu.AllowClose = true;
            menu.Close(); menu.Dispose();
        }

        protected override void ExitThreadCore() { Cleanup(); base.ExitThreadCore(); }
        protected override void Dispose(bool disposing) { if (disposing) Cleanup(); base.Dispose(disposing); }
    }

    internal static class Program
    {
        private static bool OlderCopyRunning()
        {
            string directory = AppDomain.CurrentDomain.BaseDirectory.TrimEnd(Path.DirectorySeparatorChar);
            using (Process self = Process.GetCurrentProcess())
            {
                Process[] copies = Process.GetProcessesByName("CS2External");
                try
                {
                    foreach (Process copy in copies)
                    {
                        if (copy.Id == self.Id) continue;
                        try
                        {
                            string path = copy.MainModule.FileName;
                            if (String.Equals(Path.GetDirectoryName(path), directory, StringComparison.OrdinalIgnoreCase)) return true;
                        }
                        catch (Win32Exception) { }
                        catch (InvalidOperationException) { }
                    }
                }
                finally { foreach (Process copy in copies) copy.Dispose(); }
            }
            return false;
        }

        [STAThread]
        private static void Main()
        {
            Native.EnableDpiAwareness();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            bool created;
            using (Mutex instance = new Mutex(true, @"Local\CS2External.Olivia", out created))
            {
                if (!created)
                {
                    MessageBox.Show("CS2 External is already running. Open its menu from the tray.", "CS2 External");
                    return;
                }
                try
                {
                    if (OlderCopyRunning())
                    {
                        MessageBox.Show("Exit the older CS2 External copies from their tray icons, then open this version.", "CS2 External");
                        return;
                    }
                    using (DesktopApp application = new DesktopApp()) Application.Run(application);
                }
                finally { instance.ReleaseMutex(); }
            }
        }
    }
}
