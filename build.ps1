# LVGL 9.5 学习工程构建脚本（T14P：zig cc，不需要装 MSVC / mingw）
# 用法：
#   .\build.ps1               增量（其实每次全量重编，约 1~2 分钟）
#   .\build.ps1 -Clean        清掉 build\ 重来
#   .\build.ps1 -Jobs 8       并行编译线程数（默认 CPU 核数）
param(
    [switch]$Clean,
    [switch]$Debug,
    [int]$Jobs = 0,
    [string]$Out = 'bin\main.exe'
)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$Zig = 'C:\Users\stone\tools\zig-windows-x86_64-0.13.0\zig.exe'
if (-not (Test-Path $Zig)) { throw "找不到 zig: $Zig" }

# lvgl 目录做成 junction，指到源码树，别复制一份（省得两份代码不同步）
if (-not (Test-Path 'lvgl')) {
    $target = 'D:\code\lvgl-9.5.0'
    if (-not (Test-Path $target)) { throw "找不到 LVGL 源码: $target" }
    New-Item -ItemType Junction -Path 'lvgl' -Target $target | Out-Null
    Write-Host "[lvgl] junction -> $target"
}

if ($Clean) { Remove-Item 'build' -Recurse -Force -ErrorAction SilentlyContinue }

$lvgl   = Join-Path $PSScriptRoot 'lvgl'
$learn  = Join-Path $PSScriptRoot 'learn'
$sdl    = Join-Path $PSScriptRoot 'SDL2'
$build  = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $build, (Join-Path $PSScriptRoot 'bin'), (Join-Path $PSScriptRoot 'learn\doc') | Out-Null

# ---- 源码清单 --------------------------------------------------------
$srcs = @()
$srcs += Get-ChildItem (Join-Path $lvgl 'src') -Recurse -Filter *.c | Where-Object {
    $_.FullName -notmatch '\\libs\\(?:freetype|rlottie|ffmpeg|gstreamer|libpng|libjpeg_turbo|libwebp|gltf|svg|nanovg|vg_lite_driver|frogfs)\\|\\drivers\\(?:x11|wayland|fbdev|drm|nuttx|stm32|renesas|nxp|sdl\\)'
} | ForEach-Object { $_.FullName }
# SDL 驱动要单独留着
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
if (Test-Path (Join-Path $learn 'lv_learn_src.c')) { $srcs += Join-Path $learn 'lv_learn_src.c' }
$srcs = $srcs | Where-Object { Test-Path $_ }

$rsp = Join-Path $build 'srcs.rsp'
$lines = @(
    '-target', 'x86_64-windows-gnu'
)
if ($Debug) {
    $Out = 'bin\main_dbg.exe'
    $lines += @('-O1', '-g')
}
else {
    $lines += @('-O1')
}
$lines += @(
    '-w',
    '-DLV_CONF_INCLUDE_SIMPLE',
    '-I', ('"' + $PSScriptRoot + '"'),
    '-I', ('"' + (Join-Path $lvgl '..') + '"'),
    '-I', ('"' + $learn + '"'),
    '-I', ('"' + (Join-Path $sdl 'include') + '"')
)
foreach ($s in $srcs) { $lines += ('"' + $s + '"') }
$lines += @(
    '-o', ('"' + (Join-Path $PSScriptRoot $Out) + '"'),
    '-L', ('"' + (Join-Path $sdl 'lib') + '"'),
    '-lSDL2', '-lgdi32', '-lole32', '-loleaut32', '-lwinmm', '-limm32', '-lsetupapi', '-lversion', '-luuid', '-lshell32', '-ladvapi32', '-lm'
)
Set-Content -Path $rsp -Value ($lines -join "`n") -Encoding ASCII

# ---- 编译 -----------------------------------------------------------
$sw = [Diagnostics.Stopwatch]::StartNew()
if ($Jobs -le 0) { $Jobs = [Environment]::ProcessorCount }

# zig cc 一次吃全部源码（zig 自己内部并行）
& $Zig cc "@$rsp"
if ($LASTEXITCODE -ne 0) {
    Write-Host "[x] 编译失败"
    exit 1
}
$sw.Stop()

Copy-Item (Join-Path $sdl 'bin\SDL2.dll') (Join-Path $PSScriptRoot 'bin\SDL2.dll') -Force

$exe = Get-Item (Join-Path $PSScriptRoot $Out)
"[ok] {0}  {1:N1} MB  sources={2}  build={3:N1}s" -f $exe.FullName, ($exe.Length / 1MB), $srcs.Count, $sw.Elapsed.TotalSeconds
