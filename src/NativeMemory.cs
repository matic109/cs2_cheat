using System;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace Cs2External
{
    internal static class Native
    {
        [StructLayout(LayoutKind.Sequential)]
        internal struct Rect { public int Left, Top, Right, Bottom; }
        [StructLayout(LayoutKind.Sequential)]
        internal struct Point { public int X, Y; }
        [StructLayout(LayoutKind.Sequential)]
        internal struct Size { public int Width, Height; }
        [StructLayout(LayoutKind.Sequential, Pack = 1)]
        internal struct Blend { public byte Operation, Flags, Alpha, Format; }
        [StructLayout(LayoutKind.Sequential)]
        internal struct BitmapInfo
        {
            public uint Size;
            public int Width, Height;
            public ushort Planes, BitCount;
            public uint Compression, ImageSize;
            public int XPixelsPerMetre, YPixelsPerMetre;
            public uint ColorsUsed, ColorsImportant;
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        internal static extern ProcessHandle OpenProcess(uint access, bool inherit, uint processId);
        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool CloseHandle(IntPtr handle);
        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool ReadProcessMemory(ProcessHandle process, IntPtr address,
            [Out] byte[] buffer, UIntPtr size, out UIntPtr bytesRead);
        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetExitCodeProcess(ProcessHandle process, out uint exitCode);
        [DllImport("user32.dll")]
        internal static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")]
        internal static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetClientRect(IntPtr window, out Rect rect);
        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool ClientToScreen(IntPtr window, ref Point point);
        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool IsIconic(IntPtr window);
        [DllImport("user32.dll")]
        internal static extern short GetAsyncKeyState(int key);
        [DllImport("winmm.dll")]
        internal static extern uint timeBeginPeriod(uint period);
        [DllImport("winmm.dll")]
        internal static extern uint timeEndPeriod(uint period);
        [DllImport("gdi32.dll", SetLastError = true)]
        internal static extern IntPtr CreateCompatibleDC(IntPtr source);
        [DllImport("gdi32.dll", SetLastError = true)]
        internal static extern IntPtr CreateDIBSection(IntPtr dc, ref BitmapInfo info, uint usage,
            out IntPtr pixels, IntPtr section, uint offset);
        [DllImport("gdi32.dll", SetLastError = true)]
        internal static extern IntPtr SelectObject(IntPtr dc, IntPtr item);
        [DllImport("gdi32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool DeleteObject(IntPtr item);
        [DllImport("gdi32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool DeleteDC(IntPtr dc);
        [DllImport("user32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool UpdateLayeredWindow(IntPtr window, IntPtr screen,
            ref Point destination, ref Size size, IntPtr source, ref Point origin,
            uint key, ref Blend blend, uint flags);
        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SetProcessDpiAwarenessContext(IntPtr context);
        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SetProcessDPIAware();

        internal static void EnableDpiAwareness()
        {
            try { SetProcessDpiAwarenessContext(new IntPtr(-4)); }
            catch (EntryPointNotFoundException) { SetProcessDPIAware(); }
        }
    }

    internal sealed class ProcessHandle : SafeHandleZeroOrMinusOneIsInvalid
    {
        public ProcessHandle() : base(true) { }
        protected override bool ReleaseHandle() { return Native.CloseHandle(handle); }
    }

    // One UI thread owns both this handle and its reusable read buffer.
    internal sealed class ProcessMemory : IDisposable
    {
        private readonly ProcessHandle handle;
        private readonly byte[] scratch = new byte[128];
        private readonly byte[] boneBuffer = new byte[8192];
        private bool disposed;

        private ProcessMemory(ProcessHandle handle) { this.handle = handle; }

        internal static bool TryOpen(uint processId, out ProcessMemory memory, out int error)
        {
            memory = null;
            // VM_READ | QUERY_LIMITED_INFORMATION. No write, operation or thread rights.
            ProcessHandle opened = Native.OpenProcess(0x0010 | 0x1000, false, processId);
            error = Marshal.GetLastWin32Error();
            if (opened == null || opened.IsInvalid)
            {
                if (opened != null) opened.Dispose();
                return false;
            }
            memory = new ProcessMemory(opened);
            error = 0;
            return true;
        }

        internal bool IsAlive
        {
            get
            {
                uint code;
                return !disposed && Native.GetExitCodeProcess(handle, out code) && code == 259;
            }
        }

        internal static bool IsPointer(ulong address)
        {
            return address >= 0x10000 && address <= 0x00007FFFFFFFFFFF;
        }

        private bool Read(ulong address, uint offset, byte[] destination, int count)
        {
            if (disposed || !IsPointer(address) || count < 1 || count > destination.Length)
                return false;
            ulong target = address + offset;
            if (!IsPointer(target) || target > 0x00007FFFFFFFFFFF - (ulong)count) return false;
            UIntPtr received;
            return Native.ReadProcessMemory(handle, new IntPtr((long)target), destination,
                new UIntPtr((uint)count), out received) && received.ToUInt64() == (ulong)count;
        }

        internal bool Bytes(ulong address, uint offset, byte[] destination, int count)
        {
            return Read(address, offset, destination, count);
        }

        internal bool Pointer(ulong address, uint offset, out ulong value)
        {
            value = 0;
            if (!Read(address, offset, scratch, 8)) return false;
            value = BitConverter.ToUInt64(scratch, 0);
            return true;
        }

        internal bool UInt32(ulong address, uint offset, out uint value)
        {
            value = 0;
            if (!Read(address, offset, scratch, 4)) return false;
            value = BitConverter.ToUInt32(scratch, 0);
            return true;
        }

        internal bool Int32(ulong address, uint offset, out int value)
        {
            value = 0;
            if (!Read(address, offset, scratch, 4)) return false;
            value = BitConverter.ToInt32(scratch, 0);
            return true;
        }

        internal bool Byte(ulong address, uint offset, out byte value)
        {
            value = 0;
            if (!Read(address, offset, scratch, 1)) return false;
            value = scratch[0];
            return true;
        }

        internal bool Vector(ulong address, uint offset, out Vec3 value)
        {
            value = new Vec3();
            if (!Read(address, offset, scratch, 12)) return false;
            value = new Vec3(BitConverter.ToSingle(scratch, 0),
                BitConverter.ToSingle(scratch, 4), BitConverter.ToSingle(scratch, 8));
            return value.IsFinite;
        }

        internal bool Matrix(ulong address, uint offset, out float[] value)
        {
            value = null;
            if (!Read(address, offset, scratch, 64)) return false;
            float[] result = new float[16];
            for (int i = 0; i < result.Length; i++)
            {
                result[i] = BitConverter.ToSingle(scratch, i * 4);
                if (!Vec3.Finite(result[i])) return false;
            }
            value = result;
            return true;
        }

        internal bool Bones(ulong array, uint stride, int[] indices, Vec3 origin, out Vec3[] points)
        {
            points = null;
            if (indices == null || indices.Length != Skeleton.Count || stride < 12 || stride > 64) return false;
            int largest = 0;
            foreach (int index in indices)
            {
                if (index < 0 || index > 127) return false;
                largest = Math.Max(largest, index);
            }
            int bytes = largest * (int)stride + 12;
            if (!Read(array, 0, boneBuffer, bytes)) return false;
            Vec3[] result = new Vec3[indices.Length];
            for (int i = 0; i < indices.Length; i++)
            {
                int start = indices[i] * (int)stride;
                Vec3 point = new Vec3(BitConverter.ToSingle(boneBuffer, start),
                    BitConverter.ToSingle(boneBuffer, start + 4), BitConverter.ToSingle(boneBuffer, start + 8));
                // Bone positions are world coordinates. Reject layouts reading unrelated memory.
                if (!point.IsFinite || point.Distance(origin) > 5.08f) return false;
                result[i] = point;
            }
            if (!Skeleton.IsPlausible(result)) return false;
            points = result;
            return true;
        }

        internal string PlayerName(ulong address, uint offset)
        {
            if (!Read(address, offset, scratch, scratch.Length)) return String.Empty;
            int length = Array.IndexOf(scratch, (byte)0);
            // The schema declares a fixed, null-terminated char[128].
            if (length < 0) return String.Empty;
            string raw = Encoding.UTF8.GetString(scratch, 0, length);
            StringBuilder clean = new StringBuilder(32);
            for (int i = 0; i < raw.Length && clean.Length < 32; i++)
            {
                char character = raw[i];
                if (Char.IsSurrogate(character))
                {
                    if (Char.IsHighSurrogate(character) && i + 1 < raw.Length &&
                        Char.IsLowSurrogate(raw[i + 1]) && clean.Length <= 30)
                    {
                        clean.Append(character).Append(raw[++i]);
                    }
                    continue;
                }
                var category = Char.GetUnicodeCategory(character);
                if (Char.IsControl(character) || category == System.Globalization.UnicodeCategory.Format ||
                    category == System.Globalization.UnicodeCategory.LineSeparator ||
                    category == System.Globalization.UnicodeCategory.ParagraphSeparator) continue;
                clean.Append(character);
            }
            return clean.ToString().Trim();
        }

        public void Dispose()
        {
            if (disposed) return;
            disposed = true;
            handle.Dispose();
        }
    }
}
