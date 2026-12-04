// Built by Olivia — https://discord.gg/TuYdwURgMH
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace Cs2External
{
    internal static class GuiTheme
    {
        internal static readonly Color Background = Color.FromArgb(15, 15, 15);
        internal static readonly Color Surface = Color.FromArgb(18, 18, 18);
        internal static readonly Color Border = Color.FromArgb(40, 40, 40);
        internal static readonly Color Accent = Color.FromArgb(255, 34, 25);
        internal static readonly Color Text = Color.FromArgb(192, 192, 192);
        internal static readonly Color Muted = Color.FromArgb(113, 113, 113);
        internal static readonly Font BodyFont = new Font("Segoe UI", 9f);
        internal static readonly Font HeadingFont = new Font("Segoe UI", 9f, FontStyle.Bold);

        [DllImport("user32.dll")]
        private static extern bool ReleaseCapture();
        [DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr parameter, IntPtr data);

        internal static void DragWindow(object sender, MouseEventArgs e)
        {
            Control source = sender as Control;
            Form form = source == null ? null : source.FindForm();
            if (e.Button != MouseButtons.Left || form == null) return;
            ReleaseCapture();
            SendMessage(form.Handle, 0xA1, new IntPtr(2), IntPtr.Zero);
        }

        internal static int Px(Control control, int value) { return (int)Math.Round(value * control.DeviceDpi / 96.0); }

        internal static GraphicsPath Round(RectangleF bounds, float radius)
        {
            GraphicsPath path = new GraphicsPath();
            float diameter = Math.Min(radius * 2, Math.Min(bounds.Width, bounds.Height));
            if (diameter <= 0) return path;
            path.AddArc(bounds.Left, bounds.Top, diameter, diameter, 180, 90);
            path.AddArc(bounds.Right - diameter, bounds.Top, diameter, diameter, 270, 90);
            path.AddArc(bounds.Right - diameter, bounds.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(bounds.Left, bounds.Bottom - diameter, diameter, diameter, 90, 90);
            path.CloseFigure();
            return path;
        }

        internal static Label Label(string text, Rectangle bounds, bool muted = false)
        {
            return new Label { Text = text, Bounds = bounds, ForeColor = muted ? Muted : Text,
                BackColor = Color.Transparent, TextAlign = ContentAlignment.MiddleLeft, AutoEllipsis = true };
        }

        internal static void Icon(Graphics graphics, string kind, Rectangle bounds, Color color)
        {
            GraphicsState saved = graphics.Save();
            graphics.TranslateTransform(bounds.Left, bounds.Top);
            graphics.ScaleTransform(bounds.Width / 18f, bounds.Height / 18f);
            using (Pen pen = new Pen(color, 1.6f))
            {
                pen.StartCap = pen.EndCap = LineCap.Round;
                if (kind == "body")
                {
                    graphics.DrawEllipse(pen, 6, 1, 6, 6);
                    graphics.DrawLine(pen, 9, 8, 9, 13);
                    graphics.DrawLine(pen, 4, 9, 14, 9);
                    graphics.DrawLine(pen, 9, 13, 5, 17);
                    graphics.DrawLine(pen, 9, 13, 13, 17);
                }
                else if (kind == "tuning" || kind == "distance")
                {
                    for (int i = 0; i < 3; i++)
                    {
                        int y = 4 + i * 5, x = i == 1 ? 12 : 6;
                        graphics.DrawLine(pen, 2, y, 16, y);
                        graphics.DrawLine(pen, x, y - 2, x, y + 2);
                    }
                }
                else if (kind == "visuals")
                {
                    graphics.DrawBezier(pen, 1, 9, 5, 1, 13, 1, 17, 9);
                    graphics.DrawBezier(pen, 1, 9, 5, 17, 13, 17, 17, 9);
                    graphics.DrawEllipse(pen, 6, 6, 6, 6);
                }
                else if (kind == "status")
                {
                    graphics.DrawLines(pen, new Point[] { new Point(1, 10), new Point(5, 10), new Point(7, 4),
                        new Point(10, 15), new Point(13, 8), new Point(17, 8) });
                }
                else
                {
                    graphics.DrawEllipse(pen, 4, 4, 10, 10);
                    graphics.DrawLine(pen, 9, 1, 9, 6); graphics.DrawLine(pen, 9, 12, 9, 17);
                    graphics.DrawLine(pen, 1, 9, 6, 9); graphics.DrawLine(pen, 12, 9, 17, 9);
                }
            }
            graphics.Restore(saved);
        }
    }

    internal sealed class ThemeCard : Panel
    {
        internal string IconKind = "aim";
        internal ThemeCard(string title, string icon)
        {
            Text = title; IconKind = icon;
            BackColor = GuiTheme.Surface; ForeColor = GuiTheme.Text;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            int header = GuiTheme.Px(this, 32);
            using (GraphicsPath path = GuiTheme.Round(new RectangleF(0.5f, 0.5f, Width - 1, Height - 1), GuiTheme.Px(this, 5)))
            using (Pen border = new Pen(GuiTheme.Border))
                e.Graphics.DrawPath(border, path);
            using (LinearGradientBrush shade = new LinearGradientBrush(new Rectangle(1, 1, Math.Max(1, Width - 2), header),
                Color.FromArgb(29, 29, 29), GuiTheme.Surface, LinearGradientMode.Vertical))
                e.Graphics.FillRectangle(shade, 2, 2, Math.Max(1, Width - 4), header - 2);
            using (Pen line = new Pen(GuiTheme.Border)) e.Graphics.DrawLine(line, 1, header, Width - 2, header);
            GuiTheme.Icon(e.Graphics, IconKind, new Rectangle(GuiTheme.Px(this, 13), GuiTheme.Px(this, 8),
                GuiTheme.Px(this, 17), GuiTheme.Px(this, 17)), GuiTheme.Accent);
            TextRenderer.DrawText(e.Graphics, Text, GuiTheme.HeadingFont,
                new Rectangle(GuiTheme.Px(this, 38), 0, Width - GuiTheme.Px(this, 94), header), Color.FromArgb(222, 222, 222),
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
        }
    }

    internal sealed class ThemeCheckBox : CheckBox
    {
        internal bool SwitchStyle;
        private bool hovered;
        internal ThemeCheckBox()
        {
            FlatStyle = FlatStyle.Flat; Cursor = Cursors.Hand;
            BackColor = GuiTheme.Surface; ForeColor = GuiTheme.Text;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        }
        protected override void OnCheckedChanged(EventArgs e) { base.OnCheckedChanged(e); Invalidate(); }
        protected override void OnMouseEnter(EventArgs e) { hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hovered = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(hovered ? Color.FromArgb(24, 24, 24) : BackColor);
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            int size = GuiTheme.Px(this, SwitchStyle ? 32 : 12), inset = GuiTheme.Px(this, 2);
            Rectangle box = new Rectangle(Width - size - inset, (Height - GuiTheme.Px(this, SwitchStyle ? 14 : 12)) / 2,
                size, GuiTheme.Px(this, SwitchStyle ? 14 : 12));
            using (GraphicsPath path = GuiTheme.Round(box, GuiTheme.Px(this, SwitchStyle ? 7 : 1)))
            using (SolidBrush fill = new SolidBrush(Checked ? GuiTheme.Accent : GuiTheme.Background))
            using (Pen border = new Pen(Checked ? GuiTheme.Accent : Color.FromArgb(65, 65, 65)))
            { e.Graphics.FillPath(fill, path); e.Graphics.DrawPath(border, path); }
            if (SwitchStyle)
            {
                int diameter = GuiTheme.Px(this, 10), gap = GuiTheme.Px(this, 2);
                using (SolidBrush knob = new SolidBrush(Checked ? Color.White : GuiTheme.Muted))
                    e.Graphics.FillEllipse(knob, Checked ? box.Right - gap - diameter : box.Left + gap,
                        box.Top + gap, diameter, diameter);
            }
            else if (Checked)
            {
                using (Pen tick = new Pen(Color.White, Math.Max(1, GuiTheme.Px(this, 1))))
                    e.Graphics.DrawLines(tick, new Point[] { new Point(box.Left + size / 5, box.Top + size / 2),
                        new Point(box.Left + size * 2 / 5, box.Bottom - size / 4), new Point(box.Right - size / 6, box.Top + size / 4) });
            }
            TextRenderer.DrawText(e.Graphics, Text, Font, new Rectangle(0, 0, Math.Max(0, box.Left - GuiTheme.Px(this, 10)), Height),
                Enabled ? (hovered ? Color.WhiteSmoke : ForeColor) : GuiTheme.Muted,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
            if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, Rectangle.Inflate(ClientRectangle, -1, -1), GuiTheme.Muted, BackColor);
        }
    }

    internal sealed class ThemeRadioButton : RadioButton
    {
        internal ThemeRadioButton()
        {
            Cursor = Cursors.Hand; BackColor = GuiTheme.Surface;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }
        protected override void OnCheckedChanged(EventArgs e) { base.OnCheckedChanged(e); Invalidate(); }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath path = GuiTheme.Round(new RectangleF(0.5f, 0.5f, Width - 1, Height - 1), GuiTheme.Px(this, 3)))
            using (SolidBrush fill = new SolidBrush(Checked ? Color.FromArgb(55, 22, 20) : GuiTheme.Background))
            using (Pen border = new Pen(Checked ? Color.FromArgb(126, 38, 32) : GuiTheme.Border))
            { e.Graphics.FillPath(fill, path); e.Graphics.DrawPath(border, path); }
            TextRenderer.DrawText(e.Graphics, Text, Font, ClientRectangle, Checked ? Color.WhiteSmoke : GuiTheme.Muted,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, Rectangle.Inflate(ClientRectangle, -3, -3));
        }
    }

    internal class ThemeButton : Button
    {
        internal bool Accent;
        protected bool Hovered;
        internal ThemeButton()
        {
            FlatStyle = FlatStyle.Flat; FlatAppearance.BorderSize = 0;
            Cursor = Cursors.Hand; BackColor = GuiTheme.Surface; ForeColor = GuiTheme.Text;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }
        protected override void OnMouseEnter(EventArgs e) { Hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { Hovered = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            Color fillColor = Accent ? (Hovered ? Color.FromArgb(255, 60, 48) : GuiTheme.Accent) :
                (Hovered ? Color.FromArgb(33, 33, 33) : Color.FromArgb(23, 23, 23));
            using (GraphicsPath path = GuiTheme.Round(new RectangleF(0.5f, 0.5f, Width - 1, Height - 1), GuiTheme.Px(this, 4)))
            using (SolidBrush fill = new SolidBrush(fillColor))
            using (Pen border = new Pen(Accent ? GuiTheme.Accent : Color.FromArgb(49, 49, 49)))
            { e.Graphics.FillPath(fill, path); e.Graphics.DrawPath(border, path); }
            TextRenderer.DrawText(e.Graphics, Text, Font, ClientRectangle, Enabled ? (Accent ? Color.White : ForeColor) : GuiTheme.Muted,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
            if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, Rectangle.Inflate(ClientRectangle, -4, -4));
        }
    }

    internal sealed class NavigationButton : ThemeButton
    {
        internal bool Selected;
        internal string IconKind = "aim";
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(BackColor);
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            if (Selected || Hovered)
            {
                using (LinearGradientBrush fill = new LinearGradientBrush(ClientRectangle,
                    Selected ? Color.FromArgb(42, 22, 21) : Color.FromArgb(24, 24, 24), GuiTheme.Surface, LinearGradientMode.Horizontal))
                    e.Graphics.FillRectangle(fill, ClientRectangle);
            }
            if (Selected) using (SolidBrush accent = new SolidBrush(GuiTheme.Accent)) e.Graphics.FillRectangle(accent, 0, 7, GuiTheme.Px(this, 2), Height - 14);
            GuiTheme.Icon(e.Graphics, IconKind, new Rectangle(GuiTheme.Px(this, 20), (Height - GuiTheme.Px(this, 18)) / 2,
                GuiTheme.Px(this, 18), GuiTheme.Px(this, 18)), Selected ? GuiTheme.Accent : GuiTheme.Muted);
            TextRenderer.DrawText(e.Graphics, Text, Font, new Rectangle(GuiTheme.Px(this, 53), 0, Width - GuiTheme.Px(this, 60), Height),
                Selected ? Color.FromArgb(219, 219, 219) : GuiTheme.Muted, TextFormatFlags.Left | TextFormatFlags.VerticalCenter);
            if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, Rectangle.Inflate(ClientRectangle, -4, -4));
        }
    }

    internal sealed class ThemeNumber : NumericUpDown
    {
        internal ThemeNumber()
        {
            BackColor = GuiTheme.Surface; ForeColor = GuiTheme.Text; BorderStyle = BorderStyle.None;
            TextAlign = HorizontalAlignment.Right;
        }
        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            foreach (Control child in Controls)
            {
                if (child is TextBox) child.Bounds = new Rectangle(0, 1, Math.Max(1, Width - 2), Math.Max(1, Height - 2));
                else child.Visible = false;
            }
        }
    }

    internal sealed class ThemeSlider : Control
    {
        private readonly NumericUpDown number;
        private bool dragging;
        internal ThemeSlider(NumericUpDown number)
        {
            this.number = number; Cursor = Cursors.Hand; TabStop = true; AccessibleRole = AccessibleRole.Slider;
            BackColor = GuiTheme.Surface;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.Selectable, true);
            number.ValueChanged += delegate { Invalidate(); };
        }
        private void MoveTo(int x)
        {
            int padding = GuiTheme.Px(this, 4);
            double fraction = Math.Max(0, Math.Min(1, (x - padding) / (double)Math.Max(1, Width - padding * 2)));
            decimal value = number.Minimum + (decimal)fraction * (number.Maximum - number.Minimum);
            decimal steps = Decimal.Round((value - number.Minimum) / number.Increment, 0, MidpointRounding.AwayFromZero);
            number.Value = Math.Max(number.Minimum, Math.Min(number.Maximum, number.Minimum + steps * number.Increment));
        }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (e.Button != MouseButtons.Left) return;
            Focus(); Capture = true; dragging = true; MoveTo(e.X);
        }
        protected override void OnMouseMove(MouseEventArgs e) { base.OnMouseMove(e); if (dragging) MoveTo(e.X); }
        protected override void OnMouseUp(MouseEventArgs e) { base.OnMouseUp(e); if (e.Button == MouseButtons.Left) { dragging = false; Capture = false; } }
        protected override void OnMouseCaptureChanged(EventArgs e) { base.OnMouseCaptureChanged(e); if (!Capture) dragging = false; }
        protected override bool IsInputKey(Keys keyData)
        {
            Keys key = keyData & Keys.KeyCode;
            return key == Keys.Left || key == Keys.Right || key == Keys.Home || key == Keys.End || base.IsInputKey(keyData);
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Left || e.KeyCode == Keys.Right)
                number.Value = Math.Max(number.Minimum, Math.Min(number.Maximum, number.Value + (e.KeyCode == Keys.Left ? -number.Increment : number.Increment)));
            else if (e.KeyCode == Keys.Home) number.Value = number.Minimum;
            else if (e.KeyCode == Keys.End) number.Value = number.Maximum;
            else { base.OnKeyDown(e); return; }
            e.Handled = true; e.SuppressKeyPress = true;
        }
        protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            int inset = GuiTheme.Px(this, 4), thickness = GuiTheme.Px(this, 5);
            Rectangle track = new Rectangle(inset, (Height - thickness) / 2, Math.Max(1, Width - inset * 2), thickness);
            using (GraphicsPath path = GuiTheme.Round(track, thickness / 2f))
            using (SolidBrush fill = new SolidBrush(Color.FromArgb(14, 14, 14)))
            using (Pen border = new Pen(Color.FromArgb(66, 66, 66)))
            { e.Graphics.FillPath(fill, path); e.Graphics.DrawPath(border, path); }
            decimal span = number.Maximum - number.Minimum;
            int amount = span <= 0 ? 0 : (int)Math.Round((double)((number.Value - number.Minimum) / span) * track.Width);
            if (amount > 0)
            {
                using (GraphicsPath path = GuiTheme.Round(new Rectangle(track.Left, track.Top, Math.Max(thickness, amount), track.Height), thickness / 2f))
                using (SolidBrush fill = new SolidBrush(GuiTheme.Accent)) e.Graphics.FillPath(fill, path);
            }
            int knob = GuiTheme.Px(this, Focused ? 9 : 7);
            using (SolidBrush fill = new SolidBrush(GuiTheme.Accent))
                e.Graphics.FillEllipse(fill, track.Left + amount - knob / 2, (Height - knob) / 2, knob, knob);
        }
    }

    internal sealed class SidebarTabs : TabControl
    {
        internal SidebarTabs()
        {
            Appearance = TabAppearance.FlatButtons; ItemSize = new Size(0, 1); SizeMode = TabSizeMode.Fixed;
            Margin = System.Windows.Forms.Padding.Empty; Padding = Point.Empty;
        }
        public override Rectangle DisplayRectangle { get { return ClientRectangle; } }
        protected override void WndProc(ref Message message)
        {
            if (message.Msg == 0x1328 && !DesignMode) { message.Result = new IntPtr(1); return; }
            base.WndProc(ref message);
        }
    }

    internal sealed class BrandMark : Control
    {
        internal BrandMark() { SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true); }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            using (LinearGradientBrush glow = new LinearGradientBrush(ClientRectangle, Color.FromArgb(34, 15, 14), GuiTheme.Background, LinearGradientMode.Horizontal))
                e.Graphics.FillRectangle(glow, ClientRectangle);
            using (GraphicsPath letters = new GraphicsPath())
            using (SolidBrush fill = new SolidBrush(Color.FromArgb(55, 22, 20)))
            using (Pen outline = new Pen(Color.FromArgb(96, 31, 25), 0.7f))
            {
                letters.AddString("Matictf", GuiTheme.BodyFont.FontFamily, (int)FontStyle.Bold, GuiTheme.Px(this, 34),
                    new Point(GuiTheme.Px(this, 21), GuiTheme.Px(this, 9)), StringFormat.GenericDefault);
                e.Graphics.FillPath(fill, letters); e.Graphics.DrawPath(outline, letters);
            }
            using (Pen halo = new Pen(Color.FromArgb(35, GuiTheme.Accent), GuiTheme.Px(this, 7)))
            using (Pen slash = new Pen(GuiTheme.Accent, GuiTheme.Px(this, 2)))
            {
                Point a = new Point(GuiTheme.Px(this, 107), GuiTheme.Px(this, 13));
                Point b = new Point(GuiTheme.Px(this, 164), GuiTheme.Px(this, 52));
                e.Graphics.DrawLine(halo, a, b); e.Graphics.DrawLine(slash, a, b);
                e.Graphics.DrawBezier(slash, a, new Point(GuiTheme.Px(this, 116), GuiTheme.Px(this, 7)),
                    new Point(GuiTheme.Px(this, 137), GuiTheme.Px(this, 12)), new Point(GuiTheme.Px(this, 143), GuiTheme.Px(this, 17)));
            }
        }
    }
}
