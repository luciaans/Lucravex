param([string]$Output = "dist/lucravex.exe")
# Resource update adapted from luciaans/Bloodforge. See Bloodforge-LICENSE.
$ErrorActionPreference = "Stop"
Push-Location (Split-Path $PSScriptRoot)
try {
    Add-Type -AssemblyName System.Drawing
    $sizes = 16,20,24,32,40,48,64,128,256
    $logo = [Drawing.Image]::FromFile("$PWD/docs/logo.png")
    $stream = New-Object IO.MemoryStream
    $writer = New-Object IO.BinaryWriter($stream)
    try {
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]$sizes.Count)
        $offset = 6 + 16 * $sizes.Count
        foreach ($side in $sizes) {
            $bitmap = New-Object Drawing.Bitmap($logo,$side,$side)
            $png = New-Object IO.MemoryStream
            try {
                $bitmap.Save($png,[Drawing.Imaging.ImageFormat]::Png)
                $writer.Write([byte]($side % 256))
                $writer.Write([byte]($side % 256))
                $writer.Write([uint16]0)
                $writer.Write([uint16]1)
                $writer.Write([uint16]32)
                $writer.Write([uint32]$png.Length)
                $writer.Write([uint32]$offset)
                $entry = $stream.Position
                $stream.Position = $offset
                $png.WriteTo($stream)
                $offset = $stream.Position
                $stream.Position = $entry
            } finally { $bitmap.Dispose(); $png.Dispose() }
        }
        if ($stream.Length -ne $offset) { throw "Invalid ICO directory" }
        [IO.File]::WriteAllBytes("$PSScriptRoot/lucravex.ico",$stream.ToArray())
    } finally { $logo.Dispose(); $writer.Dispose(); $stream.Dispose() }
    $exe = [IO.Path]::GetFullPath((Join-Path $PWD "lucravex-$([guid]::NewGuid()).exe"))
    blood build --release -o $exe
    if ($LASTEXITCODE) { throw "Blood build failed" }

    # Blood 0.0.23 stamps the compiler version and temporary filename into the EXE.
    $manifest = Get-Content package.blood -Raw
    if ($manifest -notmatch 'version:\s*"(\d+\.\d+\.\d+)"') { throw "Missing package version" }
    $version = $Matches[1]
    $rc = Get-Content "$PSScriptRoot/lucravex.rc" -Raw
    $rc.Replace('@VERSION@',$version).Replace('@NUMBERS@',($version.Replace('.',',')+',0')) |
        Set-Content -LiteralPath "$exe.rc" -Encoding Ascii
    if (Get-Command llvm-rc.exe -ErrorAction SilentlyContinue) {
        & llvm-rc.exe /no-preprocess /FO "$exe.res" "$exe.rc"
    } else {
        & rc.exe /fo "$exe.res" "$exe.rc"
    }
    if ($LASTEXITCODE) { throw "Cannot compile version info" }
    # Skip the empty .res signature record and the VERSIONINFO header.
    $res = [IO.File]::ReadAllBytes("$exe.res")
    $record = [BitConverter]::ToUInt32($res,4)
    $length = [BitConverter]::ToUInt32($res,$record)
    $start = $record + [BitConverter]::ToUInt32($res,$record+4)
    if (!$length -or $start+$length -gt $res.Length) { throw "Invalid version resource" }
    $info = $res[$start..($start+$length-1)]
    if (-not ('LucravexResources' -as [type])) {
        Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class LucravexResources {
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern IntPtr BeginUpdateResource(string path, bool deleteExisting);
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool UpdateResource(IntPtr h, IntPtr type, IntPtr id, ushort lang, byte[] data, uint size);
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool EndUpdateResource(IntPtr h, bool discard);
}
'@
    }
    $ico = [IO.File]::ReadAllBytes("$PSScriptRoot/lucravex.ico")
    $count = [BitConverter]::ToUInt16($ico, 4)
    $group = New-Object IO.MemoryStream
    $group.Write($ico, 0, 6)
    $handle = [LucravexResources]::BeginUpdateResource($exe, $false)
    if ($handle -eq [IntPtr]::Zero) { throw "Cannot open executable resources" }
    $discard = $true
    try {
        if (![LucravexResources]::UpdateResource($handle, 16, 1, 1033, $info, $length)) {
            throw "Cannot embed Lucravex version"
        }
        for ($i = 0; $i -lt $count; $i++) {
            # RT_GROUP_ICON replaces each ICO file offset with an RT_ICON resource ID.
            $entry = 6 + 16 * $i
            $size = [BitConverter]::ToUInt32($ico, $entry + 8)
            $offset = [BitConverter]::ToUInt32($ico, $entry + 12)
            $group.Write($ico, $entry, 12)
            $group.Write([BitConverter]::GetBytes([uint16]($i + 1)), 0, 2)
            $png = $ico[$offset..($offset + $size - 1)]
            if (![LucravexResources]::UpdateResource($handle, 3, ($i + 1), 0, $png, $size)) {
                throw "Cannot embed icon image $i"
            }
        }
        if (![LucravexResources]::UpdateResource($handle, 14, 1, 0, $group.ToArray(), $group.Length)) {
            throw "Cannot embed icon group"
        }
        $discard = $false
    } finally {
        $group.Dispose()
        if (![LucravexResources]::EndUpdateResource($handle, $discard)) { throw "Cannot finalize resources" }
    }
    $meta = (Get-Item -LiteralPath $exe).VersionInfo
    if ($meta.ProductName -ne 'Lucravex' -or $meta.ProductVersion -ne $version) { throw "Invalid product metadata" }
    $dir = Split-Path $Output
    if (!$dir) { $dir = "." }
    New-Item -ItemType Directory "$dir/docs" -Force | Out-Null
    Copy-Item -LiteralPath $exe -Destination $Output -Force
    $fonts = @("docs/fonts/Inter-Regular.ttf","docs/fonts/Inter-Medium.ttf","docs/fonts/Inter-SemiBold.ttf","docs/fonts/LICENSE.txt")
    if ((Resolve-Path "$dir/docs").Path -ne (Resolve-Path docs).Path) {
        New-Item -ItemType Directory "$dir/docs/fonts" -Force | Out-Null
        Copy-Item -LiteralPath $fonts -Destination "$dir/docs/fonts" -Force
    }
    if ($Output -eq "dist/lucravex.exe") {
        Copy-Item docs/logo.png,docs/home-art.png,docs/home-hero.png,docs/home-card2.png,docs/home-card3.png,docs/recorder-art.png,docs/home.png,docs/recorder.png,docs/studio.png "$dir/docs" -Force
        Copy-Item LICENSE,README.md,windows/Bloodforge-LICENSE $dir -Force
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $zip = "$PWD/$dir/$([guid]::NewGuid()).zip"
        $archive = [IO.Compression.ZipFile]::Open($zip,"Create")
        try {
            foreach ($file in $fonts + @("lucravex.exe","docs/logo.png","docs/home-art.png","docs/home-hero.png","docs/home-card2.png","docs/home-card3.png","docs/recorder-art.png","docs/home.png","docs/recorder.png","docs/studio.png","LICENSE","README.md","Bloodforge-LICENSE")) {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,"$PWD/$dir/$file",$file)
            }
        } finally { $archive.Dispose() }
        Move-Item -LiteralPath $zip -Destination "$dir/lucravex-win-x64.zip" -Force
    }
} finally {
    if ($exe) {
        foreach ($temp in $exe,"$exe.rc","$exe.res") {
            if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
        }
    }
    Pop-Location
}
