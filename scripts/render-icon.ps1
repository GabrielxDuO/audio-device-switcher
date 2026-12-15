# Only needed after editing res/icon.svg. Normal builds use the committed ICO.
$ErrorActionPreference = 'Stop'
$res = Join-Path $PSScriptRoot '..\res'
$temp = [IO.Path]::GetTempFileName()
$stream = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($stream)
try {
    $sizes = 16, 20, 24, 32, 40, 48, 64, 128
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    foreach ($size in $sizes) {
        resvg -w $size (Join-Path $res 'icon.svg') $temp
        if ($LASTEXITCODE) { throw "resvg failed for $size px" }
        $png = [IO.File]::ReadAllBytes($temp)
        $writer.Write([byte]$size)
        $writer.Write([byte]$size)
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$png.Length)
        $writer.Write([uint32]$offset)
        $entry = $stream.Position
        $stream.Position = $offset
        $writer.Write($png)
        $offset = $stream.Position
        $stream.Position = $entry
    }
    [IO.File]::WriteAllBytes((Join-Path $res 'icon.ico'), $stream.ToArray())
} finally {
    $writer.Dispose()
    [IO.File]::Delete($temp)
}
