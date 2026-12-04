using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

namespace Cs2External
{
    // One persistent premultiplied-alpha DIB avoids allocating a full-screen HBITMAP every frame.
    internal sealed class LayeredSurface : IDisposable
    {
        private IntPtr dc, bitmap, previous;
        private Bitmap image;
        internal Graphics Canvas { get; private set; }
        internal Size Size { get; private set; }

        private LayeredSurface() { }

        internal static bool TryCreate(Size size, out LayeredSurface surface, out string error)
        {
            surface = null;
            error = null;
            if (size.Width < 1 || size.Height < 1 || (long)size.Width * size.Height > 16777216)
            { error = "Unsupported overlay size."; return false; }
            LayeredSurface candidate = new LayeredSurface();
            bool success = false;
            try
            {
                candidate.Size = size;
                candidate.dc = Native.CreateCompatibleDC(IntPtr.Zero);
                if (candidate.dc == IntPtr.Zero) { error = "Unable to create the overlay drawing context."; return false; }
                Native.BitmapInfo info = new Native.BitmapInfo { Size = (uint)Marshal.SizeOf(typeof(Native.BitmapInfo)),
                    Width = size.Width, Height = -size.Height, Planes = 1, BitCount = 32 };
                IntPtr pixels;
                candidate.bitmap = Native.CreateDIBSection(candidate.dc, ref info, 0, out pixels, IntPtr.Zero, 0);
                if (candidate.bitmap == IntPtr.Zero || pixels == IntPtr.Zero)
                { error = "Unable to allocate the overlay surface."; return false; }
                candidate.previous = Native.SelectObject(candidate.dc, candidate.bitmap);
                if (candidate.previous == IntPtr.Zero || candidate.previous == new IntPtr(-1))
                { candidate.previous = IntPtr.Zero; error = "Unable to select the overlay surface."; return false; }
                candidate.image = new Bitmap(size.Width, size.Height, size.Width * 4, PixelFormat.Format32bppPArgb, pixels);
                candidate.Canvas = Graphics.FromImage(candidate.image);
                surface = candidate;
                success = true;
                return true;
            }
            catch (ArgumentException ex) { error = ex.Message; return false; }
            catch (ExternalException ex) { error = ex.Message; return false; }
            catch (OutOfMemoryException) { error = "Not enough memory for the overlay surface."; return false; }
            finally { if (!success) candidate.Dispose(); }
        }

        internal bool Present(IntPtr window, Point location, out string error)
        {
            error = null;
            if (dc == IntPtr.Zero || window == IntPtr.Zero) { error = "Overlay surface is unavailable."; return false; }
            Canvas.Flush(System.Drawing.Drawing2D.FlushIntention.Sync);
            Native.Point destination = new Native.Point { X = location.X, Y = location.Y };
            Native.Point source = new Native.Point();
            Native.Size dimensions = new Native.Size { Width = Size.Width, Height = Size.Height };
            Native.Blend blend = new Native.Blend { Alpha = 255, Format = 1 };
            if (Native.UpdateLayeredWindow(window, IntPtr.Zero, ref destination, ref dimensions,
                dc, ref source, 0, ref blend, 2)) return true;
            error = "Overlay presentation failed (Win32 " + Marshal.GetLastWin32Error() + ").";
            return false;
        }

        public void Dispose()
        {
            if (Canvas != null) { Canvas.Dispose(); Canvas = null; }
            if (image != null) { image.Dispose(); image = null; }
            if (dc != IntPtr.Zero && previous != IntPtr.Zero) Native.SelectObject(dc, previous);
            if (bitmap != IntPtr.Zero) Native.DeleteObject(bitmap);
            if (dc != IntPtr.Zero) Native.DeleteDC(dc);
            dc = bitmap = previous = IntPtr.Zero;
        }
    }
}
