# LVGL 9.5 学习工程构建脚本（gcc / WinLibs mingw-w64 + gdb 调试）
# 用法：
#   .\build_gcc.ps1                 增量编译，出 bin\main.exe
#   .\build_gcc.ps1 -Debug          出 bin\main_dbg.exe（-g -Og，给 gdb 用）
#   .\build_gcc.ps1 -Clean          清掉 build\gcc 全部重来
#   .\build_gcc.ps1 -Jobs 12        并行编译进程数
param(
    [switch]$Clean,
    [switch]$Debug,
    [int]$Jobs = 0,
    [string]$Out = ''
)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$CC = 'C:\Users\stone\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin\gcc.exe'
if (-not (Test-Path -LiteralPath $CC)) {
    $CC = (Get-Command gcc.exe -ErrorAction SilentlyContinue).Source
}
if (-not $CC) { throw '找不到 gcc.exe（WinLibs mingw64）' }

if (-not (Test-Path 'lvgl')) {
    $target = 'D:\code\lvgl-9.5.0'
    if (-not (Test-Path $target)) { throw "找不到 LVGL 源码: $target" }
    New-Item -ItemType Junction -Path 'lvgl' -Target $target | Out-Null
    Write-Host "[lvgl] junction -> $target"
}

$lvgl  = Join-Path $PSScriptRoot 'lvgl'
$learn = Join-Path $PSScriptRoot 'learn'
$sdl   = Join-Path $PSScriptRoot 'SDL2'

$objRoot = Join-Path $PSScriptRoot ('build\gcc' + $(if ($Debug) { '_dbg' } else { '' }))
if ($Clean -and (Test-Path $objRoot)) { Remove-Item $objRoot -Recurse -Force }
New-Item -ItemType Directory -Force -Path $objRoot, (Join-Path $PSScriptRoot 'bin'), (Join-Path $PSScriptRoot 'learn\doc') | Out-Null

if (-not $Out) { $Out = if ($Debug) { 'bin\main_dbg.exe' } else { 'bin\main.exe' } }

# ---- 源码清单（与 build.ps1 保持一致）--------------------------------
$srcs = @()
$srcs += Get-ChildItem (Join-Path $lvgl 'src') -Recurse -Filter *.c | Where-Object {
    $_.FullName -notmatch '\\libs\\(?:freetype|rlottie|ffmpeg|gstreamer|libpng|libjpeg_turbo|libwebp|gltf|svg|nanovg|vg_lite_driver|frogfs)\\|\\drivers\\(?:x11|wayland|fbdev|drm|nuttx|stm32|renesas|nxp|sdl)\\' -and
    $_.FullName -notlike '*\drivers\windows\*'
} | ForEach-Object { $_.FullName }
$srcs += Get-ChildItem (Join-Path $lvgl 'src\drivers\sdl') -Filter *.c | ForEach-Object { $_.FullName }
foreach ($d in 'widgets', 'music', 'benchmark', 'stress') {
    $srcs += Get-ChildItem (Join-Path $lvgl "demos\$d") -Recurse -Filter *.c -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName }
}
$srcs += Join-Path $lvgl 'demos\lv_demos.c'
$srcs += Get-ChildItem (Join-Path $lvgl 'examples') -Recurse -Filter *.c | Where-Object {
    $_.FullName -notmatch '\\examples\\(?:arduino|porting)\\'
} | ForEach-Object { $_.FullName }
$srcs += (Join-Path $PSScriptRoot 'main.c')
$srcs += Join-Path $learn 'lv_learn_browser.c'
$srcs += Join-Path $learn 'lv_learn_index.c'
$srcs += Join-Path $learn 'lv_learn_src.c'
$srcs = $srcs | Where-Object { Test-Path $_ } | Sort-Object -Unique

# ---- 编译参数 -------------------------------------------------------
$cflags = @('-std=gnu11', '-w', '-DLV_CONF_INCLUDE_SIMPLE')
if ($Debug) { $cflags += @('-g', '-O0', '-fno-omit-frame-pointer') } else { $cflags += @('-O2') }
$cflags += @(
    '-I', $PSScriptRoot,
    '-I', (Join-Path $lvgl '..'),
    '-I', $learn,
    '-I', (Join-Path $sdl 'include')
)

$sw = [Diagnostics.Stopwatch]::StartNew()
if ($Jobs -le 0) { $Jobs = [Math]::Max(1, [Environment]::ProcessorCount - 1) }

# 参数指纹：参数变了就全量重编
$fp = ($cflags -join ' ') + '|' + $CC + '|' + ($srcs -join ',')
$fpFile = Join-Path $objRoot 'flags.txt'
$needAll = $true
if (Test-Path $fpFile) {
    if ((Get-Content $fpFile -Raw) -eq $fp) { $needAll = $false }
}
if ($needAll) { Set-Content $fpFile -Value $fp -NoNewline -Encoding UTF8 }

# 每个源文件 -> 唯一 .o 名（路径打平，避免同名 c 文件撞车）
$map = @()
for ($i = 0; $i -lt $srcs.Count; $i++) {
    $src = $srcs[$i]
    $flat = ($src.Substring(3) -replace '[\\/:]', '_') -replace '\.c$', '.o'
    $obj = Join-Path $objRoot $flat
    $todo = $true
    if (-not $needAll -and (Test-Path $obj)) {
        $todo = ((Get-Item $obj).LastWriteTimeUtc -lt (Get-Item $src).LastWriteTimeUtc)
    }
    $map += [pscustomobject]@{ Src = $src; Obj = $obj; Todo = $todo }
}

$need = @($map | Where-Object { $_.Todo })
Write-Host ("[gcc] {0} sources, {1} to compile, jobs={2}" -f $srcs.Count, $need.Count, $Jobs)

$failed = [System.Collections.Concurrent.ConcurrentBag[string]]::new()
if ($need.Count -gt 0) {
    $need | ForEach-Object -ThrottleLimit $Jobs -Parallel {
        $cc = $using:CC
        $flags = $using:cflags
        $args2 = @()
        foreach ($f in $flags) { $args2 += $f }
        $args2 += @('-c', $_.Src, '-o', $_.Obj)
        $log = & $cc @args2 2>&1
        if ($LASTEXITCODE -ne 0) {
            ($using:failed).Add(("{0}`n{1}" -f $_.Src, ($log -join "`n")))
        }
    }
}
if ($failed.Count -gt 0) {
    Write-Host "[x] 编译失败："
    $failed | Select-Object -First 3 | ForEach-Object { Write-Host $_ }
    exit 1
}

# ---- 链接 -----------------------------------------------------------
$objs = $map | ForEach-Object { $_.Obj }
$lsp  = Join-Path $objRoot 'objs.rsp'
Set-Content -Path $lsp -Value (($objs | ForEach-Object { '"' + $_ + '"' }) -join "`n") -Encoding ASCII

$outPath = Join-Path $PSScriptRoot $Out
& $CC ('@' + $lsp) -o $outPath -static -L (Join-Path $sdl 'lib') -lmingw32 -lSDL2main -lSDL2 `
    -lgdi32 -lole32 -loleaut32 -lwinmm -limm32 -lsetupapi -lversion -luuid -lshell32 -ladvapi32 -lm 2>&1 |
    Select-Object -Last 10
if ($LASTEXITCODE -ne 0) { Write-Host '[x] 链接失败'; exit 1 }

Copy-Item (Join-Path $sdl 'bin\SDL2.dll') (Join-Path $PSScriptRoot 'bin\SDL2.dll') -Force

# ---- compile_commands.json（给 clangd / VSCode IntelliSense 用）-----
$cc_json = Join-Path $PSScriptRoot 'compile_commands.json'
$entries = foreach ($m in $map) {
    [pscustomobject]@{
        directory = $PSScriptRoot
        file      = $m.Src
        command   = ('"{0}" {1} -c "{2}" -o "{3}"' -f $CC, ($cflags -join ' '), $m.Src, $m.Obj)
    }
}
$entries | ConvertTo-Json -Depth 3 | Set-Content -Path $cc_json -Encoding UTF8
$sw.Stop()
$exe = Get-Item $outPath
"[ok] {0}  {1:N1} MB  sources={2}  compiled={3}  {4:N1}s" -f $exe.FullName, ($exe.Length / 1MB), $srcs.Count, $need.Count, $sw.Elapsed.TotalSeconds
