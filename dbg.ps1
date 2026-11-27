# LVGL 9.5 模拟器调试启动器（gdb，WinLibs mingw64）
#
#   .\dbg.ps1                          # 载入 bin\main_dbg.exe，断在 main，直接 F5 式跑起来
#   .\dbg.ps1 -Break fill_items        # 先给 fill_items 下断点再跑
#   .\dbg.ps1 -Run lv_example_arc_1    # 直接跑某个官方示例，方便单步看 LVGL 内部
#   .\dbg.ps1 -Run selftest            # 跑自检（不需要人点界面，最适合练断点）
#   .\dbg.ps1 -Tui                     # 带 TUI 分屏界面（源码窗口 + 命令行）
#   .\dbg.ps1 -Build ...               # 先重编 debug 版再进调试
#
# 不想长时间挂着调试器（挂久了容易假死）就用 attach：先正常把程序跑起来，再挂上去看
#   .\dbg.ps1 -AttachName main         # 按进程名挂
#   .\dbg.ps1 -AttachPid 12345         # 按 PID 挂
#   （attach 模式下退出打 qd：先 detach 放掉程序，再 quit，不会把程序带走）
#
param(
    [string]$Run = '',
    [string]$Break = '',
    [string]$Target = 'bin\main_dbg.exe',
    [switch]$Build,
    [switch]$Tui,
    [int]$AttachPid = 0,
    [string]$AttachName = ''
)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$gdb = (Get-Command gdb.exe -ErrorAction SilentlyContinue).Source
if (-not $gdb) { throw '找不到 gdb.exe（WinLibs mingw64），检查 PATH' }

$attaching = ($AttachPid -gt 0) -or ($AttachName -ne '')
if ($attaching -and $AttachPid -le 0) {
    $p = Get-Process -Name $AttachName -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $p) { throw "没找到进程：$AttachName" }
    $AttachPid = $p.Id
    $Target = $p.Path
    Write-Host "[dbg] attach 到 $($p.ProcessName) (PID $AttachPid)" -ForegroundColor Cyan
}

if (-not $attaching -and ($Build -or -not (Test-Path -LiteralPath $Target))) {
    Write-Host '[dbg] 编译 debug 版...'
    & "$PSHOME\pwsh.exe" -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'build_gcc.ps1') -Debug
    if ($LASTEXITCODE -ne 0) { throw '编译失败' }
}

# 让 gdb 找得到源码，并把常用行为设成顺手的样子
# gdb 认正斜杠，反斜杠会被它当转义吃掉
$dirs = @($PSScriptRoot, (Join-Path $PSScriptRoot 'learn'), (Join-Path $PSScriptRoot 'lvgl'))
$cmds = @(
    'set pagination off',
    'set confirm off',
    'set print pretty on',
    'set print elements 64',
    'set breakpoint pending on'
)
foreach ($d in $dirs) { $cmds += ('directory ' + ($d -replace '\\', '/')) }
if ($attaching) {
    # attach 模式：不启动新进程、不设 main 断点；退出用 qd（先放掉程序）
    if ($Break) { $cmds += ('break ' + $Break) }
    $cmds += ('attach ' + $AttachPid)
    $cmds += 'define qd'
    $cmds += 'detach'
    $cmds += 'quit'
    $cmds += 'end'
}
else {
    if ($Break) { $cmds += ('break ' + $Break) } else { $cmds += 'break main' }
    if ($Run)   { $cmds += ('run ' + $Run) } else { $cmds += 'run' }
}

$tmp = Join-Path $env:TEMP ('lvgl_gdb_' + [guid]::NewGuid().ToString('N').Substring(0, 8) + '.txt')
$cmds | Set-Content -Path $tmp -Encoding ASCII

Write-Host ''
Write-Host '  gdb 常用：' -ForegroundColor DarkGray
Write-Host '    b  lv_learn_browser.c:97     在这行下断点（相对工程根，可省全路径）' -ForegroundColor DarkGray
Write-Host '    b  lv_obj_set_style_bg_color  按函数名断（LVGL 内部函数也能断）' -ForegroundColor DarkGray
Write-Host '    c / n / s / u / fin           继续 / 下一行 / 进函数 / 出函数 / 跳出循环' -ForegroundColor DarkGray
Write-Host '    p ch  p *chap  p g_items      看变量、看结构体、看 LVGL 全局对象' -ForegroundColor DarkGray
Write-Host '    bt  frame 1  info locals      调用栈 / 切栈帧 / 看全部局部变量' -ForegroundColor DarkGray
Write-Host '    watch some_var                变量被改就停（神器，但在大数组/大结构上会慢到像卡死）' -ForegroundColor DarkGray
Write-Host '    Ctrl+C 暂停程序（GUI 卡住时按一下就能看它在哪转圈）' -ForegroundColor DarkGray
if ($attaching) { Write-Host '    qd                            退出（先 detach 放掉程序，程序继续跑）' -ForegroundColor Yellow }
Write-Host ''

$gdbArgs = @('-q')
if ($Tui) { $gdbArgs += @('-tui', '-ex', 'layout src') }
$gdbArgs += @('-x', $tmp, $Target)

& $gdb @gdbArgs
Remove-Item $tmp -ErrorAction SilentlyContinue
