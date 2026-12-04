using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;

namespace Cs2External
{
    // This is the local player's network spotting state, not a ray trace through the map.
    internal enum Visibility { Unknown, Unspotted, Spotted }

    internal static class Skeleton
    {
        internal const int Count = 16;
        internal static readonly int[,] Links = {
            {0, 1}, {1, 2}, {2, 3}, {2, 4}, {4, 5}, {5, 6},
            {2, 7}, {7, 8}, {8, 9}, {3, 10}, {10, 11}, {11, 12},
            {3, 13}, {13, 14}, {14, 15}
        };

        internal static bool IsPlausible(Vec3[] points)
        {
            if (points == null || points.Length != Count) return false;
            foreach (Vec3 point in points) if (!point.IsFinite) return false;
            float height = points[0].Z - Math.Min(points[12].Z, points[15].Z);
            if (height < 16 || height > 110) return false;
            for (int i = 0; i < Links.GetLength(0); i++)
            {
                float length = points[Links[i, 0]].Distance(points[Links[i, 1]]);
                if (!Vec3.Finite(length) || length < 0.008f || length > 1.4f) return false;
            }
            return true;
        }

        internal static bool Project(Vec3[] pose, float[] matrix, Size viewport, out PointF[] points)
        {
            points = null;
            if (pose == null || pose.Length != Count) return false;
            PointF[] projected = new PointF[Count];
            for (int i = 0; i < Count; i++)
                if (!Projection.Point(pose[i], matrix, viewport.Width, viewport.Height, out projected[i])) return false;
            points = projected;
            return true;
        }
    }

    internal sealed class OverlayRenderer : IDisposable
    {
        internal static readonly Color SpottedColor = Color.FromArgb(101, 224, 161);
        internal static readonly Color UnspottedColor = Color.FromArgb(255, 132, 103);
        internal static readonly Color UnknownColor = Color.FromArgb(162, 174, 193);
        internal static readonly Color TeamColor = Color.FromArgb(100, 211, 210);
        private readonly Font labelFont = new Font("Segoe UI", 9f, FontStyle.Bold);
        private readonly SolidBrush textBrush = new SolidBrush(Color.White);
        private readonly SolidBrush shadowBrush = new SolidBrush(Color.FromArgb(230, Color.Black));
        private readonly Pen outline = new Pen(Color.FromArgb(230, Color.Black), 3f);

        internal static Color PlayerColor(PlayerSample player, Frame frame, Settings settings)
        {
            if (player.Team == frame.LocalTeam) return TeamColor;
            if (!settings.VisibilityColors) return UnspottedColor;
            if (player.Visibility == Visibility.Spotted) return SpottedColor;
            if (player.Visibility == Visibility.Unspotted) return UnspottedColor;
            return UnknownColor;
        }

        private void Label(Graphics graphics, Size viewport, string text, float x, float y, bool centered)
        {
            SizeF size = graphics.MeasureString(text, labelFont);
            if (centered) x -= size.Width / 2;
            x = Math.Max(0, Math.Min(viewport.Width - size.Width, x));
            y = Math.Max(0, Math.Min(viewport.Height - size.Height, y));
            graphics.DrawString(text, labelFont, shadowBrush, x + 1, y + 1);
            graphics.DrawString(text, labelFont, textBrush, x, y);
        }

        private static void Capsule(GraphicsPath path, PointF a, PointF b, float radius)
        {
            float dx = b.X - a.X, dy = b.Y - a.Y;
            float length = (float)Math.Sqrt(dx * dx + dy * dy);
            if (length > 0.01f)
            {
                float px = -dy / length * radius, py = dx / length * radius;
                path.AddPolygon(new PointF[] { new PointF(a.X - px, a.Y - py),
                    new PointF(b.X - px, b.Y - py), new PointF(b.X + px, b.Y + py),
                    new PointF(a.X + px, a.Y + py) });
            }
            path.AddEllipse(a.X - radius, a.Y - radius, radius * 2, radius * 2);
            path.AddEllipse(b.X - radius, b.Y - radius, radius * 2, radius * 2);
        }

        private static void Torso(GraphicsPath path, PointF[] points)
        {
            PointF[] polygon = { points[4], points[7], points[13], points[10] };
            float area = 0;
            for (int i = 0; i < polygon.Length; i++)
            {
                PointF a = polygon[i], b = polygon[(i + 1) % polygon.Length];
                area += a.X * b.Y - b.X * a.Y;
            }
            if (Math.Abs(area) < 0.1f) return;
            if (area < 0) Array.Reverse(polygon);
            path.AddPolygon(polygon);
        }

        private static void Glow(Graphics graphics, Size viewport, PlayerSample player, Frame frame, Color color)
        {
            PointF[] points;
            if (!Skeleton.Project(player.Pose, frame.Matrix, viewport, out points)) return;
            float radius = 1;
            Vec3 head = player.Pose[0];
            Vec3[] offsets = { new Vec3(4.5f, 0, 0), new Vec3(0, 4.5f, 0), new Vec3(0, 0, 4.5f) };
            foreach (Vec3 offset in offsets)
            {
                PointF edge;
                if (!Projection.Point(head + offset, frame.Matrix, viewport.Width, viewport.Height, out edge)) return;
                float dx = edge.X - points[0].X, dy = edge.Y - points[0].Y;
                radius = Math.Max(radius, (float)Math.Sqrt(dx * dx + dy * dy));
            }
            radius = Math.Min(radius, viewport.Height * 0.12f);
            using (GraphicsPath body = new GraphicsPath(FillMode.Winding))
            {
                body.AddEllipse(points[0].X - radius, points[0].Y - radius, radius * 2, radius * 2);
                Torso(body, points);
                for (int link = 0; link < Skeleton.Links.GetLength(0); link++)
                {
                    float thickness = link == 2 ? 1.3f : (link < 3 ? 0.6f : (link >= 9 ? 0.78f : 0.57f));
                    Capsule(body, points[Skeleton.Links[link, 0]], points[Skeleton.Links[link, 1]], radius * thickness);
                }
                using (Pen halo = new Pen(Color.FromArgb(48, color), 6f))
                using (SolidBrush fill = new SolidBrush(Color.FromArgb(180, color)))
                {
                    halo.LineJoin = LineJoin.Round;
                    graphics.DrawPath(halo, body);
                    graphics.FillPath(fill, body);
                }
            }
        }

        internal void Draw(Graphics graphics, Size viewport, Frame frame, Settings settings)
        {
            graphics.CompositingMode = CompositingMode.SourceCopy;
            graphics.Clear(Color.Transparent);
            graphics.CompositingMode = CompositingMode.SourceOver;
            if (frame == null || !settings.Enabled) return;
            graphics.SmoothingMode = SmoothingMode.AntiAlias;
            graphics.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            foreach (PlayerSample player in frame.Players)
            {
                bool sameTeam = player.Team == frame.LocalTeam;
                if ((!settings.Teammates && sameTeam) ||
                    (settings.MaxDistance > 0 && player.Distance > settings.MaxDistance)) continue;
                RectangleF box;
                if (!Projection.Box(player, frame.Matrix, viewport.Width, viewport.Height, out box)) continue;
                Color color = PlayerColor(player, frame, settings);
                if (settings.Glow && player.Pose != null) Glow(graphics, viewport, player, frame, color);
                if (settings.Boxes)
                {
                    using (Pen border = new Pen(color, 1.1f))
                    {
                        graphics.DrawRectangle(outline, box.X, box.Y, box.Width, box.Height);
                        graphics.DrawRectangle(border, box.X, box.Y, box.Width, box.Height);
                    }
                }
                if (settings.Health)
                {
                    float fraction = Math.Min(1f, (float)player.Health / player.MaxHealth);
                    graphics.FillRectangle(shadowBrush, box.Left - 7, box.Top - 1, 5, box.Height + 2);
                    using (SolidBrush fill = new SolidBrush(Color.FromArgb(
                        (int)(235 * (1 - fraction)), (int)(190 * fraction + 40), 85)))
                        graphics.FillRectangle(fill, box.Left - 6, box.Bottom - box.Height * fraction, 3, box.Height * fraction);
                }
                if (settings.Names && !String.IsNullOrEmpty(player.Name))
                    Label(graphics, viewport, player.Name, box.Left + box.Width / 2, box.Top - 19, true);
                if (settings.Distances || settings.Health)
                {
                    string text = settings.Health ? player.Health.ToString(CultureInfo.InvariantCulture) + " HP" : "";
                    if (settings.Distances) text += (text.Length > 0 ? " / " : "") +
                        player.Distance.ToString("0", CultureInfo.InvariantCulture) + " m";
                    Label(graphics, viewport, text, box.Left + box.Width / 2, box.Bottom + 3, true);
                }
            }
            Label(graphics, viewport, "F6 ESP  /  F10 body glow  /  Insert menu  /  End exit", 12, 12, false);
            Label(graphics, viewport, "Built by Olivia — https://discord.gg/TuYdwURgMH", 12, viewport.Height - 26, false);
        }

        public void Dispose()
        {
            labelFont.Dispose(); textBrush.Dispose(); shadowBrush.Dispose(); outline.Dispose();
        }
    }
}
