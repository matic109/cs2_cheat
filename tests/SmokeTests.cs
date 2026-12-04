using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace Cs2External.Tests
{
    internal sealed class Fixture : IDisposable
    {
        private readonly List<IntPtr> allocations = new List<IntPtr>();
        internal readonly Offsets Offsets;
        internal readonly ulong Client, List, LocalPawn, EnemyPawn, FriendPawn, EnemyController, EnemyScene;
        internal readonly ulong EnemyCollision, EnemyBones, FriendBones, ControllerChunk;

        internal Fixture(uint stride, uint localIndex = 1)
        {
            Offsets = new Offsets { EntityList = 0x40, LocalPawn = 0x48, LocalController = 0x50,
                ViewMatrix = 0x80, PlayerPawn = 0x10, Controller = 0x10, Health = 0x20, MaxHealth = 0x24,
                Team = 0x28, LifeState = 0x29, SceneNode = 0x30, Collision = 0x38, Name = 0x80,
                Origin = 0x20, Dormant = 0x2C, Mins = 0x10, Maxs = 0x20, ChunkOffset = 0x10,
                MaxPlayers = 64, Strides = new uint[] { 0x70, 0x78 }, Source = "fixture",
                ModelState = 0x40, BoneArray = 0x10, BoneStride = 32, SpottedState = 0x50, SpottedByMask = 4,
                BoneIndices = new int[] { 7, 6, 4, 1, 9, 10, 11, 13, 14, 15, 17, 18, 19, 20, 21, 22 } };
            Client = Allocate(512);
            List = Allocate(256);
            ulong controllers = Allocate((int)(stride * 512));
            ControllerChunk = controllers;
            ulong pawns = Allocate((int)(stride * 512));
            ulong localController = Allocate(256);
            EnemyController = Allocate(256);
            ulong friendController = Allocate(256);
            LocalPawn = Allocate(256);
            EnemyPawn = Allocate(256);
            FriendPawn = Allocate(256);
            ulong localScene = Allocate(128);
            EnemyScene = Allocate(128);
            ulong friendScene = Allocate(128);
            EnemyCollision = Allocate(128);
            ulong friendCollision = Allocate(128);

            Pointer(Client, Offsets.EntityList, List);
            Pointer(Client, Offsets.LocalPawn, LocalPawn);
            Pointer(Client, Offsets.LocalController, localController);
            Pointer(List, 0x10, controllers);
            Pointer(List, 0x18, pawns);
            Pointer(controllers, stride * localIndex, localController);
            Pointer(controllers, stride * 2, EnemyController);
            Pointer(controllers, stride * 3, friendController);
            Pointer(pawns, stride, LocalPawn);
            Pointer(pawns, stride * 2, EnemyPawn);
            Pointer(pawns, stride * 3, FriendPawn);
            Integer(localController, Offsets.PlayerPawn, 0x18000 | 513);
            Integer(EnemyController, Offsets.PlayerPawn, 0x20000 | 514);
            Integer(friendController, Offsets.PlayerPawn, 0x28000 | 515);
            Integer(LocalPawn, Offsets.Controller, (int)(0x8000 | localIndex));
            Integer(EnemyPawn, Offsets.Controller, 0x10000 | 2);
            Integer(FriendPawn, Offsets.Controller, 0x18000 | 3);
            Byte(LocalPawn, Offsets.Team, 2);
            Pointer(LocalPawn, Offsets.SceneNode, localScene);
            Vector(localScene, Offsets.Origin, new Vec3(0, 0, 0));
            EnemyBones = SetupPawn(EnemyPawn, EnemyScene, EnemyCollision, 3, new Vec3(50, 0, 0));
            FriendBones = SetupPawn(FriendPawn, friendScene, friendCollision, 2, new Vec3(-60, 10, 0));
            Write(EnemyPawn, Offsets.SpottedState + Offsets.SpottedByMask + 4 * ((localIndex - 1) >> 5),
                BitConverter.GetBytes(1U << (int)((localIndex - 1) & 31)));
            Integer(EnemyPawn, Offsets.Health, 77);
            Write(EnemyController, Offsets.Name, Encoding.UTF8.GetBytes("enemy\t\u202E clean\0"));
            Write(friendController, Offsets.Name, Encoding.UTF8.GetBytes("friend\0"));
            float[] matrix = { 0.005f, 0, 0, 0, 0, 0, 0.01f, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
            for (int i = 0; i < matrix.Length; i++) Write(Client, Offsets.ViewMatrix + (uint)i * 4, BitConverter.GetBytes(matrix[i]));
        }

        private ulong Allocate(int size)
        {
            IntPtr allocation = Marshal.AllocHGlobal(size);
            allocations.Add(allocation);
            Marshal.Copy(new byte[size], 0, allocation, size);
            return (ulong)allocation.ToInt64();
        }

        private ulong SetupPawn(ulong pawn, ulong scene, ulong collision, byte team, Vec3 origin)
        {
            Integer(pawn, Offsets.Health, 100);
            Integer(pawn, Offsets.MaxHealth, 100);
            Byte(pawn, Offsets.Team, team);
            Pointer(pawn, Offsets.SceneNode, scene);
            Pointer(pawn, Offsets.Collision, collision);
            Vector(scene, Offsets.Origin, origin);
            Vector(collision, Offsets.Mins, new Vec3(-16, -16, 0));
            Vector(collision, Offsets.Maxs, new Vec3(16, 16, 72));
            ulong bones = Allocate(28 * (int)Offsets.BoneStride);
            Pointer(scene, Offsets.ModelState + Offsets.BoneArray, bones);
            Pose(bones, origin, false);
            return bones;
        }

        internal void Pose(ulong array, Vec3 origin, bool crouched)
        {
            Vec3[] points = { new Vec3(0, 0, 66), new Vec3(0, 0, 60), new Vec3(0, 0, 52),
                new Vec3(0, 0, 36), new Vec3(-8, 0, 55), new Vec3(-14, 0, 44), new Vec3(-12, 0, 34),
                new Vec3(8, 0, 55), new Vec3(14, 0, 44), new Vec3(12, 0, 34),
                new Vec3(-5, 0, 34), new Vec3(-5, 0, 18), new Vec3(-5, 0, 2),
                new Vec3(5, 0, 34), new Vec3(5, 0, 18), new Vec3(5, 0, 2) };
            if (crouched)
            {
                points = new Vec3[] { new Vec3(0, 3, 46), new Vec3(0, 2, 40), new Vec3(0, 1, 34),
                    new Vec3(0, -4, 23), new Vec3(-8, 2, 37), new Vec3(-14, 4, 28), new Vec3(-12, 10, 26),
                    new Vec3(8, 2, 37), new Vec3(14, 4, 28), new Vec3(12, 10, 26),
                    new Vec3(-5, -4, 22), new Vec3(-9, 9, 14), new Vec3(-5, 0, 2),
                    new Vec3(5, -4, 22), new Vec3(9, 9, 14), new Vec3(5, 0, 2) };
            }
            for (int i = 0; i < points.Length; i++)
            {
                Vec3 point = points[i];
                Vector(array, (uint)Offsets.BoneIndices[i] * Offsets.BoneStride, point + origin);
            }
        }

        internal void Write(ulong address, uint offset, byte[] bytes)
        {
            Marshal.Copy(bytes, 0, new IntPtr((long)(address + offset)), bytes.Length);
        }
        internal void Pointer(ulong address, uint offset, ulong value) { Write(address, offset, BitConverter.GetBytes(value)); }
        internal void Integer(ulong address, uint offset, int value) { Write(address, offset, BitConverter.GetBytes(value)); }
        internal void Byte(ulong address, uint offset, byte value) { Write(address, offset, new byte[] { value }); }
        internal void Vector(ulong address, uint offset, Vec3 value)
        {
            Write(address, offset, BitConverter.GetBytes(value.X));
            Write(address, offset + 4, BitConverter.GetBytes(value.Y));
            Write(address, offset + 8, BitConverter.GetBytes(value.Z));
        }
        public void Dispose()
        {
            for (int i = allocations.Count - 1; i >= 0; i--) Marshal.FreeHGlobal(allocations[i]);
            allocations.Clear();
        }
    }

    internal static class SmokeTests
    {
        private static int LiveCheck(string root)
        {
            Offsets offsets;
            string error;
            if (!Offsets.TryLoad(Path.Combine(root, "offsets.ini"), out offsets, out error))
                throw new InvalidOperationException(error);
            Process[] games = Process.GetProcessesByName("cs2");
            try
            {
                if (games.Length == 0) { Console.WriteLine("CS2 is not running."); return 1; }
                Process game = games[0];
                ulong client = 0;
                foreach (ProcessModule module in game.Modules)
                    if (String.Equals(module.ModuleName, "client.dll", StringComparison.OrdinalIgnoreCase))
                    { client = (ulong)module.BaseAddress.ToInt64(); break; }
                ProcessMemory memory;
                int nativeError;
                if (!ProcessMemory.TryOpen((uint)game.Id, out memory, out nativeError))
                    throw new InvalidOperationException("Process read failed: " + nativeError);
                using (memory)
                {
                    Frame frame;
                    string status;
                    GameReader reader = new GameReader(offsets);
                    if (!reader.Capture(memory, client, out frame, out status))
                    { Console.WriteLine(status); return 1; }
                    int poses = 0;
                    foreach (PlayerSample player in frame.Players) if (player.Pose != null) poses++;
                    Console.WriteLine("Live read: " + frame.Players.Count + " players; " + poses + " valid poses.");
                    if (poses > 0)
                    {
                        Settings settings = new Settings { Teammates = true, MaxDistance = 0 };
                        long captureTicks = 0, drawTicks = 0;
                        int samples = 0;
                        using (OverlayRenderer renderer = new OverlayRenderer())
                        using (Bitmap image = new Bitmap(1920, 1080, PixelFormat.Format32bppPArgb))
                        using (Graphics canvas = Graphics.FromImage(image))
                        {
                            for (int i = 0; i < 9; i++)
                            {
                                long start = Stopwatch.GetTimestamp();
                                if (!reader.Capture(memory, client, out frame, out status)) continue;
                                long captured = Stopwatch.GetTimestamp();
                                renderer.Draw(canvas, image.Size, frame, settings);
                                long rendered = Stopwatch.GetTimestamp();
                                if (i == 0) continue;
                                samples++;
                                captureTicks += captured - start;
                                drawTicks += rendered - captured;
                            }
                        }
                        if (samples > 0) Console.WriteLine("Warm sample mean (" + samples + ", 1920x1080): capture " +
                            (captureTicks * 1000.0 / Stopwatch.Frequency / samples).ToString("F2") + " ms; draw " +
                            (drawTicks * 1000.0 / Stopwatch.Frequency / samples).ToString("F2") + " ms.");
                    }
                    if (poses == 0)
                    {
                        // Bounded diagnostics of the known scene-node block, never executable code or memory writes.
                        for (uint member = 0x100; member <= 0x300; member += 8)
                        {
                            foreach (uint stride in new uint[] { 32, 48, 64 })
                            {
                                int valid = 0;
                                foreach (PlayerSample player in frame.Players)
                                {
                                    ulong array;
                                    Vec3[] points;
                                    if (memory.Pointer(player.Scene, member, out array) &&
                                        memory.Bones(array, stride, offsets.BoneIndices, player.Origin, out points)) valid++;
                                }
                                if (valid > 0) Console.WriteLine("Pose candidate: scene+0x" + member.ToString("X") +
                                    ", stride " + stride + ", valid " + valid);
                            }
                        }
                    }
                    return poses > 0 ? 0 : 1;
                }
            }
            finally { foreach (Process game in games) game.Dispose(); }
        }

        private static int checks;
        private static void Check(bool condition, string message)
        {
            if (!condition) throw new InvalidOperationException(message);
            checks++;
        }

        private static void Configurations(string root)
        {
            Offsets offsets;
            string error;
            string original = File.ReadAllText(Path.Combine(root, "offsets.ini"));
            Check(Offsets.TryLoad(Path.Combine(root, "offsets.ini"), out offsets, out error), "Bundled offsets: " + error);
            string temporary = Path.Combine(root, "bin", "config-test-" + Guid.NewGuid().ToString("N") + ".ini");
            try
            {
                File.WriteAllText(temporary, original + "\ndwEntityList=1\n");
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Duplicate offset accepted.");
                File.WriteAllText(temporary, "dwEntityList=1\n");
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Incomplete offsets accepted.");
                File.WriteAllText(temporary, original.Replace("max_players=64", "max_players=100000"));
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Unbounded player count accepted.");
                File.WriteAllText(temporary, original.Replace("bone_stride=0x20", "bone_stride=1"));
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Invalid bone stride accepted.");
                File.WriteAllText(temporary, original.Replace("bone_indices=7,6", "bone_indices=128,6"));
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Out-of-bounds bone index accepted.");
                File.WriteAllText(temporary, new string('x', 65537));
                Check(!Offsets.TryLoad(temporary, out offsets, out error), "Oversized config accepted.");
                Settings settings = new Settings { Teammates = true, MaxDistance = 250, Names = false,
                    Glow = false, VisibilityColors = false };
                Check(settings.Save(temporary, out error), "Settings save failed: " + error);
                Settings loaded = Settings.Load(temporary);
                Check(loaded.Teammates && !loaded.Names && loaded.MaxDistance == 250 &&
                    !loaded.Glow && !loaded.VisibilityColors, "Settings did not round-trip.");
                File.WriteAllText(temporary, "max_distance_m=-1\nnames=invalid\n");
                loaded = Settings.Load(temporary);
                Check(loaded.MaxDistance == 300 && loaded.Names, "Malformed settings did not use defaults.");
            }
            finally
            {
                if (File.Exists(temporary)) File.Delete(temporary);
                if (File.Exists(temporary + ".tmp")) File.Delete(temporary + ".tmp");
            }
        }

        private static Frame Capture(GameReader reader, Fixture fixture, ProcessMemory memory)
        {
            Frame frame;
            string status;
            Check(reader.Capture(memory, fixture.Client, out frame, out status), "Fixture capture: " + status);
            return frame;
        }

        private static void MemoryAndLayouts(ProcessMemory memory, uint stride)
        {
            using (Fixture fixture = new Fixture(stride))
            {
                GameReader reader = new GameReader(fixture.Offsets);
                Frame frame = Capture(reader, fixture, memory);
                Check(frame.Players.Count == 2, "Wrong player count for stride " + stride);
                Check(frame.Players[0].Health == 77 && frame.Players[0].Name == "enemy clean", "Player fields/name sanitization failed.");
                Check(Math.Abs(frame.Players[0].Distance - 1.27f) < 0.001f, "World distance conversion failed.");
                Check(frame.LocalTeam == 2 && frame.Players[1].Team == 2, "Team read failed.");
                Check(frame.Players[0].Pose != null && frame.Players[0].Pose.Length == Skeleton.Count,
                    "Animated body pose was not read.");
                fixture.Pointer(fixture.ControllerChunk, stride * 2, 0);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "A removed entity survived in the identity cache.");
                fixture.Pointer(fixture.ControllerChunk, stride * 2, fixture.EnemyController);
                Check(Capture(reader, fixture, memory).Players.Count == 2, "A restored entity was missing from the next frame.");
                uint zero;
                Check(memory.UInt32(fixture.Client, 0, out zero) && zero == 0, "A readable zero was treated as failure.");
                Check(!memory.UInt32(1, 0, out zero), "Invalid address accepted.");
                ulong pointer;
                Check(!memory.Pointer(UInt64.MaxValue, UInt32.MaxValue, out pointer), "Overflowing address accepted.");
                fixture.Integer(fixture.EnemyPawn, fixture.Offsets.Controller, 3);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Reused/stale pawn handle accepted.");
                fixture.Integer(fixture.EnemyPawn, fixture.Offsets.Controller, 2);
                fixture.Integer(fixture.EnemyPawn, fixture.Offsets.Health, 0);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Zero-health player displayed.");
                fixture.Integer(fixture.EnemyPawn, fixture.Offsets.Health, 77);
                fixture.Byte(fixture.EnemyPawn, fixture.Offsets.LifeState, 1);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Dead player displayed.");
                fixture.Byte(fixture.EnemyPawn, fixture.Offsets.LifeState, 0);
                fixture.Byte(fixture.EnemyScene, fixture.Offsets.Dormant, 1);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Dormant player displayed.");
                fixture.Byte(fixture.EnemyScene, fixture.Offsets.Dormant, 0);
                fixture.Vector(fixture.EnemyCollision, fixture.Offsets.Maxs, new Vec3(16, 16, -1));
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Invalid collision hull accepted.");
                fixture.Vector(fixture.EnemyCollision, fixture.Offsets.Maxs, new Vec3(16, 16, 72));
                fixture.Vector(fixture.EnemyScene, fixture.Offsets.Origin, new Vec3(Single.NaN, 0, 0));
                Check(Capture(reader, fixture, memory).Players.Count == 1, "NaN player origin accepted.");
                fixture.Vector(fixture.EnemyScene, fixture.Offsets.Origin, new Vec3(50, 0, 0));
                fixture.Pointer(fixture.EnemyPawn, fixture.Offsets.SceneNode, 1);
                Check(Capture(reader, fixture, memory).Players.Count == 1, "Unreadable player pointer accepted.");
                fixture.Pointer(fixture.EnemyPawn, fixture.Offsets.SceneNode, fixture.EnemyScene);
                fixture.Offsets.Strides = new uint[] { 0x80 };
                string status;
                Check(!new GameReader(fixture.Offsets).Capture(memory, fixture.Client, out frame, out status) && frame == null,
                    "Unknown entity layout did not clear the frame.");
                fixture.Offsets.Strides = new uint[] { 0x70, 0x78 };
                fixture.Write(fixture.Client, fixture.Offsets.ViewMatrix, BitConverter.GetBytes(Single.NaN));
                Check(!reader.Capture(memory, fixture.Client, out frame, out status) && frame == null,
                    "Invalid matrix did not clear the frame.");
                fixture.Pointer(fixture.Client, fixture.Offsets.LocalPawn, 0);
                Check(!reader.Capture(memory, fixture.Client, out frame, out status) && frame == null && status.Contains("spawn"),
                    "Map unload did not clear the frame.");
            }
        }

        private static void MovementAndSpotting(ProcessMemory memory)
        {
            foreach (uint index in new uint[] { 1, 32, 33, 64 })
            {
                using (Fixture fixture = new Fixture(0x70, index))
                {
                    GameReader reader = new GameReader(fixture.Offsets);
                    Frame frame = Capture(reader, fixture, memory);
                    Check(frame.Players[0].Visibility == Visibility.Spotted && frame.Players[1].Visibility == Visibility.Unspotted,
                        "Local spotting mask failed at controller slot " + index);
                    fixture.Write(fixture.EnemyPawn, fixture.Offsets.SpottedState + fixture.Offsets.SpottedByMask, new byte[8]);
                    uint other = index % 64;
                    fixture.Write(fixture.EnemyPawn, fixture.Offsets.SpottedState + fixture.Offsets.SpottedByMask + 4 * (other >> 5),
                        BitConverter.GetBytes(1U << (int)(other & 31)));
                    Check(Capture(reader, fixture, memory).Players[0].Visibility == Visibility.Unspotted,
                        "Another player's spotting was treated as the local player's.");
                }
            }
            using (Fixture fixture = new Fixture(0x78))
            {
                GameReader reader = new GameReader(fixture.Offsets);
                Frame frame = Capture(reader, fixture, memory);
                RectangleF initial, translated, crouched;
                Check(Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out initial), "Initial animated box failed.");
                fixture.Write(fixture.Client, fixture.Offsets.ViewMatrix + 12, BitConverter.GetBytes(0.2f));
                Check(reader.RefreshCamera(memory, fixture.Client, frame), "Late camera refresh failed.");
                Check(Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out translated) &&
                    Math.Abs(translated.X - initial.X - 96) < 0.1f, "Box kept the old camera after camera movement.");
                fixture.Write(fixture.Client, fixture.Offsets.ViewMatrix + 12, BitConverter.GetBytes(0f));
                fixture.Vector(fixture.EnemyScene, fixture.Offsets.Origin, new Vec3(80, 0, 0));
                fixture.Pose(fixture.EnemyBones, new Vec3(80, 0, 0), false);
                frame = Capture(reader, fixture, memory);
                Check(Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out translated) &&
                    Math.Abs(translated.X - initial.X - 72) < 0.1f, "Box kept the old target position after movement.");
                fixture.Pose(fixture.EnemyBones, new Vec3(80, 0, 0), true);
                frame = Capture(reader, fixture, memory);
                Check(Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out crouched) &&
                    crouched.Height < initial.Height * 0.8f, "Crouching did not shrink the pose box.");
                fixture.Pointer(fixture.EnemyScene, fixture.Offsets.ModelState + fixture.Offsets.BoneArray, 1);
                frame = Capture(reader, fixture, memory);
                Check(frame.Players.Count == 2 && frame.Players[0].Pose == null &&
                    Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out translated),
                    "Unavailable bones did not fall back to the collision box.");
                fixture.Write(fixture.Client, fixture.Offsets.ViewMatrix, BitConverter.GetBytes(Single.NaN));
                Check(!reader.RefreshCamera(memory, fixture.Client, frame) && frame.Matrix == null,
                    "Failed late camera refresh retained a stale matrix.");
            }
        }

        private static void Pump(int milliseconds)
        {
            Stopwatch watch = Stopwatch.StartNew();
            while (watch.ElapsedMilliseconds < milliseconds)
            {
                Application.DoEvents();
                Thread.Sleep(1);
            }
        }

        private static void ProjectionAndUi(string root, ProcessMemory memory)
        {
            using (Fixture fixture = new Fixture(0x70))
            {
                fixture.Byte(fixture.FriendPawn, fixture.Offsets.Team, 3);
                fixture.Pose(fixture.FriendBones, new Vec3(-60, 10, 0), true);
                Frame frame = Capture(new GameReader(fixture.Offsets), fixture, memory);
                frame.Players[0].Name = "Spotted / standing";
                frame.Players[1].Name = "Unspotted / crouched";
                RectangleF box;
                Check(Projection.Box(frame.Players[0], frame.Matrix, 960, 600, out box) && box.Height > 100,
                    "Projected collision box failed.");
                PointF point;
                float[] behind = (float[])frame.Matrix.Clone();
                behind[15] = -1;
                Check(!Projection.Point(new Vec3(), behind, 960, 600, out point), "Behind-camera point accepted.");
                behind[15] = 0.001f;
                Check(!Projection.Point(new Vec3(), behind, 960, 600, out point), "Near-plane point accepted.");
                Check(!Projection.Point(new Vec3(), frame.Matrix, 0, 600, out point), "Zero-size viewport accepted.");
                Settings settings = new Settings { Teammates = true };
                using (SettingsWindow menu = new SettingsWindow(settings, delegate { }, delegate { }))
                using (Bitmap image = new Bitmap(menu.Width, menu.Height))
                {
                    menu.SetStatus("Connected | 2 players available");
                    // DrawToBitmap omits child controls before a form has been shown.
                    menu.StartPosition = FormStartPosition.Manual;
                    menu.Location = new Point(-16000, -16000);
                    menu.ShowInTaskbar = false;
                    menu.Show();
                    Application.DoEvents();
                    menu.DrawToBitmap(image, new Rectangle(0, 0, image.Width, image.Height));
                    image.Save(Path.Combine(root, "bin", "menu-preview.png"), ImageFormat.Png);
                    Control[] status = menu.Controls.Find("ConnectionStatus", true);
                    Check(status.Length == 1 && status[0].Text == "Connected | 2 players available", "Menu status failed to initialize.");
                    Control[] enabled = menu.Controls.Find("VisualsEnabled", true);
                    Check(enabled.Length == 1 && enabled[0] is CheckBox && ((CheckBox)enabled[0]).Checked, "The original ESP setting was not available.");
                    Point location = enabled[0].PointToScreen(new Point(GuiTheme.Px(enabled[0], 12), enabled[0].Height / 2));
                    Check(image.GetPixel(location.X - menu.Left, location.Y - menu.Top).ToArgb() ==
                        GuiTheme.Accent.ToArgb(), "The styled setting control was not rendered.");
                    menu.Hide();
                    int ticks = 0, owner = Thread.CurrentThread.ManagedThreadId;
                    bool wrongThread = false;
                    using (UiPulse pulse = new UiPulse(menu, delegate
                    {
                        ticks++;
                        wrongThread |= Thread.CurrentThread.ManagedThreadId != owner;
                    })) Pump(80);
                    Check(ticks > 0 && !wrongThread, "Refresh callbacks did not run on the UI thread.");
                    int afterStop = ticks;
                    Pump(30);
                    Check(ticks == afterStop, "Refresh callbacks survived disposal.");
                }
                Check(OverlayRenderer.PlayerColor(frame.Players[0], frame, settings) == OverlayRenderer.SpottedColor &&
                    OverlayRenderer.PlayerColor(frame.Players[1], frame, settings) == OverlayRenderer.UnspottedColor,
                    "Spotted and unspotted colors did not differ.");
                frame.Players[0].Visibility = Visibility.Unknown;
                Check(OverlayRenderer.PlayerColor(frame.Players[0], frame, settings) == OverlayRenderer.UnknownColor,
                    "Unknown spotting state did not get its own color.");
                frame.Players[0].Visibility = Visibility.Spotted;
                using (OverlayRenderer renderer = new OverlayRenderer())
                using (Bitmap image = new Bitmap(960, 600, PixelFormat.Format32bppPArgb))
                using (Graphics canvas = Graphics.FromImage(image))
                {
                    renderer.Draw(canvas, image.Size, frame, settings);
                    using (Bitmap preview = new Bitmap(960, 600))
                    using (Graphics background = Graphics.FromImage(preview))
                    {
                        background.Clear(Color.FromArgb(19, 23, 31));
                        background.DrawImageUnscaled(image, 0, 0);
                        preview.Save(Path.Combine(root, "bin", "overlay-preview.png"), ImageFormat.Png);
                    }
                    int drawn = 0;
                    for (int y = (int)box.Top; y < (int)box.Bottom; y++)
                        for (int x = (int)box.Left - 8; x < (int)box.Left + 2; x++)
                            if (image.GetPixel(x, y).A != 0) drawn++;
                    Check(drawn > 100, "Overlay did not draw the projected player.");
                    PointF chest;
                    Check(Projection.Point(frame.Players[0].Pose[2], frame.Matrix, 960, 600, out chest), "Chest projection failed.");
                    int alpha = image.GetPixel((int)chest.X, (int)chest.Y).A;
                    Check(alpha > 0 && alpha < 255, "Body glow was not translucent.");
                    Check(image.GetPixel(0, 0).A == 0, "Overlay background was not transparent.");
                    settings.Glow = false;
                    renderer.Draw(canvas, image.Size, frame, settings);
                    Check(image.GetPixel((int)chest.X, (int)chest.Y).A == 0, "Body glow toggle did not clear the silhouette.");
                    settings.Glow = true;
                    renderer.Draw(canvas, image.Size, null, settings);
                    Check(image.GetPixel((int)box.Left, (int)box.Top).A == 0,
                        "Stale overlay pixels survived a cleared frame.");
                }
                using (OverlayWindow overlay = new OverlayWindow(settings))
                {
                    string error;
                    Check(overlay.Prepare(new Rectangle(-16000, -16000, 640, 400), out error), "Native alpha surface: " + error);
                    Check(overlay.Present(frame, out error), "Native alpha presentation: " + error);
                    Check(overlay.Prepare(new Rectangle(-16000, -16000, 800, 450), out error) && overlay.Present(frame, out error),
                        "Native alpha surface resize: " + error);
                    overlay.Hide();
                }
                LayeredSurface invalid;
                string invalidError;
                Check(!LayeredSurface.TryCreate(new Size(0, 0), out invalid, out invalidError), "Zero-size drawing surface accepted.");
                Check(!LayeredSurface.TryCreate(new Size(32768, 32768), out invalid, out invalidError), "Oversized drawing surface accepted.");
            }
        }

        [STAThread]
        private static int Main(string[] args)
        {
            try
            {
                if (args.Length < 1 || args.Length > 2) throw new ArgumentException("Supply the project root and optional --live-check.");
                string root = Path.GetFullPath(args[0]);
                if (args.Length == 2 && args[1] == "--live-check") return LiveCheck(root);
                Native.EnableDpiAwareness();
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Configurations(root);
                ProcessMemory memory;
                int error;
                using (Process self = Process.GetCurrentProcess())
                    Check(ProcessMemory.TryOpen((uint)self.Id, out memory, out error), "Open current process: " + error);
                using (memory)
                {
                    Check(memory.IsAlive, "Current process did not report alive.");
                    MemoryAndLayouts(memory, 0x70);
                    MemoryAndLayouts(memory, 0x78);
                    MovementAndSpotting(memory);
                    ProjectionAndUi(root, memory);
                }
                uint ignored;
                Check(!memory.UInt32(0x10000, 0, out ignored), "Disposed reader remained active.");
                Console.WriteLine("PASS: " + checks + " checks; Windows memory fixtures, config, projection and UI rendering.");
                return 0;
            }
            catch (Exception ex) { Console.Error.WriteLine("FAIL: " + ex); return 1; }
        }
    }
}
