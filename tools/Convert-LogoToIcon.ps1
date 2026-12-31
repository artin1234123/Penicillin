[CmdletBinding()]
param(
    [string]$SourcePath,
    [string]$IconPath,
    [string]$PreviewPath
)

# Format conversion only: retain all source artwork, preserve its aspect ratio,
# and center it on opaque white square canvases. The original PNG is not edited.
$ErrorActionPreference = 'Stop'
if (-not $SourcePath) { $SourcePath = Join-Path $PSScriptRoot '..\assets\logo.png' }
if (-not $IconPath) { $IconPath = Join-Path $PSScriptRoot '..\assets\app.ico' }
Add-Type -AssemblyName System.Drawing
$drawingReferences = @('System.Drawing')
if ($PSVersionTable.PSEdition -eq 'Core') {
    $drawingReferences = @([System.Drawing.Bitmap].Assembly.Location,
        [System.Drawing.RectangleF].Assembly.Location, 'System.Collections',
        'System.Runtime', 'System.Runtime.InteropServices')
    $drawingReferences += @(Get-ChildItem -LiteralPath $PSHOME -Filter 'System.Private.Windows.*.dll' |
        Select-Object -ExpandProperty FullName)
}
if (-not ('PenicillinIconBuilder' -as [type])) {
    Add-Type -ReferencedAssemblies $drawingReferences -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

public static class PenicillinIconBuilder {
    public static readonly int[] Sizes = {16,20,24,32,40,48,64,96,128,256};
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="LoadImageW", SetLastError=true)]
    private static extern IntPtr LoadImage(IntPtr instance, string name, uint type, int width, int height, uint flags);
    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyIcon(IntPtr icon);

    public static void Convert(string source, string destination, string preview) {
        var frames = new List<byte[]>();
        using (Image original = Image.FromFile(source)) {
            foreach (int size in Sizes) {
                using (var square = new Bitmap(size,size,PixelFormat.Format32bppArgb)) {
                    using (Graphics graphics = Graphics.FromImage(square)) {
                        graphics.Clear(Color.White);
                        graphics.CompositingMode = CompositingMode.SourceOver;
                        graphics.CompositingQuality = CompositingQuality.HighQuality;
                        graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
                        graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                        float scale = Math.Min((float)size / original.Width, (float)size / original.Height);
                        float width = original.Width * scale, height = original.Height * scale;
                        graphics.DrawImage(original,
                            new RectangleF((size-width)/2,(size-height)/2,width,height),
                            new RectangleF(0,0,original.Width,original.Height),GraphicsUnit.Pixel);
                    }
                    using (var bytes = new MemoryStream()) {
                        square.Save(bytes,ImageFormat.Png);
                        frames.Add(bytes.ToArray());
                    }
                }
            }
        }
        destination = Path.GetFullPath(destination);
        Directory.CreateDirectory(Path.GetDirectoryName(destination));
        using (var output = new BinaryWriter(File.Create(destination))) {
            output.Write((ushort)0); output.Write((ushort)1); output.Write((ushort)Sizes.Length);
            uint offset = (uint)(6 + 16 * Sizes.Length);
            for (int i=0;i<Sizes.Length;++i) {
                output.Write((byte)(Sizes[i] == 256 ? 0 : Sizes[i]));
                output.Write((byte)(Sizes[i] == 256 ? 0 : Sizes[i]));
                output.Write((byte)0); output.Write((byte)0);
                output.Write((ushort)1); output.Write((ushort)32);
                output.Write((uint)frames[i].Length); output.Write(offset);
                offset += (uint)frames[i].Length;
            }
            foreach (byte[] frame in frames) output.Write(frame);
        }
        // Decode every requested size through Windows itself. No HWND or screen
        // DC is created; the optional contact sheet uses only memory bitmaps.
        using (var sheet = new Bitmap(680,450,PixelFormat.Format32bppArgb))
        using (Graphics graphics = Graphics.FromImage(sheet))
        using (var font = new Font("Segoe UI",11,FontStyle.Regular,GraphicsUnit.Pixel))
        using (var brush = new SolidBrush(Color.FromArgb(35,52,63))) {
            graphics.Clear(Color.FromArgb(237,242,245));
            for (int i=0;i<Sizes.Length;++i) {
                int size = Sizes[i];
                IntPtr handle = LoadImage(IntPtr.Zero,destination,1,size,size,0x10);
                if (handle == IntPtr.Zero) throw new InvalidOperationException("Windows cannot decode icon size " + size);
                try {
                    using (Icon icon = Icon.FromHandle(handle))
                    using (Bitmap decoded = icon.ToBitmap()) {
                        if (decoded.Width != size || decoded.Height != size)
                            throw new InvalidOperationException("Decoded icon has an unexpected size.");
                        int x = i < 7 ? 16+i*92 : i == 7 ? 16 : i == 8 ? 156 : 332;
                        int y = i < 7 ? 42 : 170;
                        graphics.DrawString(size + " x " + size,font,brush,x,y-22);
                        graphics.DrawImageUnscaled(decoded,x,y);
                    }
                } finally { DestroyIcon(handle); }
            }
            if (!String.IsNullOrWhiteSpace(preview)) {
                preview = Path.GetFullPath(preview);
                Directory.CreateDirectory(Path.GetDirectoryName(preview));
                sheet.Save(preview,ImageFormat.Png);
            }
        }
    }
}
'@
}

[PenicillinIconBuilder]::Convert([IO.Path]::GetFullPath($SourcePath), [IO.Path]::GetFullPath($IconPath), $PreviewPath)
Write-Host 'Created and decoded Windows icon sizes: 16, 20, 24, 32, 40, 48, 64, 96, 128, 256.'
Get-FileHash -LiteralPath $SourcePath, $IconPath -Algorithm SHA256
