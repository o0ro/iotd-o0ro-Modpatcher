# Mod patcher for TheIOfTheDragon.exe - enables/disables the EXE patches of each mod.
# Patch definitions: mods.json (offsets, original and patched bytes per mod).
# GUI:  double-click ModPatcher.bat (or "Run with PowerShell" on this file).
#       Restarts itself as administrator (UAC prompt) so the game EXE can be written.
# CLI:  powershell -File ModPatcher.ps1 [-Exe <path>] [-Status] [-Set "grafikmod=on,trainer=off"] [-NoBackup]
#       -Set accepts on/an/1/yes/ja for enabled, anything else for disabled.
#       Enabling a mod also enables the mods in its "uses" list (e.g. EmberSight) unless they are given in -Set.
#       DLLs marked "shipped" (embersight.dll) are copied from this folder into the game folder when enabled.
param(
    [string]$Exe,
    [string]$Set,
    [switch]$Status,
    [switch]$NoBackup,
    [switch]$NoElevate   # GUI: do not ask for administrator rights
)
$ErrorActionPreference = 'Stop'
$Version = '1.5'   # keep in sync with CHANGELOG.md
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Gui = -not ($Status -or $Set)

# GUI errors must not vanish with a closing console window: show them in a message box.
function Show-Fatal([string]$msg) {
    try {
        Add-Type -AssemblyName System.Windows.Forms
        [Windows.Forms.MessageBox]::Show($msg, 'Mod Patcher - error', 'OK', 'Error') | Out-Null
    } catch { Write-Host $msg; Read-Host 'Press Enter to close' }
}

# GUI: restart elevated if not running as administrator (Program Files / Steam folders need it).
if ($Gui -and -not $NoElevate) {
    $id = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
    if (-not $id.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA', '-WindowStyle', 'Hidden', '-File', "`"$($MyInvocation.MyCommand.Path)`"")
        if ($Exe) { $a += @('-Exe', "`"$Exe`"") }
        try { Start-Process powershell -Verb RunAs -ArgumentList $a | Out-Null; exit 0 }
        catch { $script:ElevateDeclined = $true }   # UAC declined: continue without admin rights
    }
}

try {
    $Cfg = Get-Content -Raw -Encoding UTF8 (Join-Path $Here 'mods.json') | ConvertFrom-Json
} catch { if ($Gui) { Show-Fatal "Cannot read mods.json next to ModPatcher.ps1:`r`n$($_.Exception.Message)" }; throw }
$LogFile = Join-Path $Here 'modpatcher.log'
$CfgFile = Join-Path $Here 'modpatcher.cfg'   # remembers the EXE path chosen in the GUI

# Find the game EXE: -Exe, remembered path, parent folder (mod-patcher inside game folder), own folder.
function Find-Exe {
    if ($Exe) { return $Exe }
    $cand = @()
    if (Test-Path $CfgFile) { $cand += (Get-Content -Raw -Encoding UTF8 $CfgFile).Trim() }
    $cand += (Join-Path (Split-Path -Parent $Here) $Cfg.exe), (Join-Path $Here $Cfg.exe)
    foreach ($c in $cand) { if ($c -and (Test-Path -LiteralPath $c)) { return $c } }
    return (Join-Path (Split-Path -Parent $Here) $Cfg.exe)
}
function Set-Exe([string]$p) {
    $script:Exe = [IO.Path]::GetFullPath($p)
    $script:ExeDir = Split-Path -Parent $script:Exe
}
Set-Exe (Find-Exe)

function HexToBytes([string]$h) {
    $b = New-Object byte[] ($h.Length / 2)
    for ($i = 0; $i -lt $b.Length; $i++) { $b[$i] = [Convert]::ToByte($h.Substring($i * 2, 2), 16) }
    return ,$b
}
function BytesToHex([byte[]]$b) { ($b | ForEach-Object { $_.ToString('x2') }) -join '' }
function Sha256([byte[]]$d) {
    $s = [Security.Cryptography.SHA256]::Create()
    (BytesToHex $s.ComputeHash($d))
}
function Write-Log([string]$t) {
    $line = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + '  ' + $t
    Add-Content -Path $LogFile -Value $line -Encoding UTF8
}

# State of a mod: 'on' (all patched), 'off' (all original) or 'unknown' (unexpected bytes)
function Get-ModState([byte[]]$d, $mod) {
    $allNew = $true; $allOld = $true
    foreach ($p in $mod.patches) {
        $o = [Convert]::ToInt32($p.offset, 16)
        $old = HexToBytes $p.old; $new = HexToBytes $p.new
        $cur = BytesToHex $d[$o..($o + $old.Length - 1)]
        if ($cur -ne $p.new.ToLower()) { $allNew = $false }
        if ($cur -ne $p.old.ToLower()) { $allOld = $false }
    }
    if ($allNew) { return 'on' }
    if ($allOld) { return 'off' }
    return 'unknown'
}

function Read-Exe {
    if (-not (Test-Path $Exe)) { throw "EXE not found: $Exe" }
    return ,[IO.File]::ReadAllBytes($Exe)
}

# v1.5: enable the mods listed in "uses" of every enabled mod (only if not decided explicitly)
function Expand-Uses([hashtable]$want) {
    foreach ($mod in $Cfg.mods) {
        if (-not $want[$mod.id] -or -not $mod.uses) { continue }
        foreach ($u in $mod.uses) { if (-not $want.ContainsKey($u)) { $want[$u] = $true } }
    }
}

# v1.5: copy a DLL that ships with the mod patcher into the game folder (missing or older there).
# Returns a message or ''.
function Install-Shipped($mod) {
    if (-not $mod.shipped) { return '' }
    $src = Join-Path $Here $mod.dll; $dst = Join-Path $ExeDir $mod.dll
    if (-not (Test-Path -LiteralPath $src)) { return '' }
    if ((Test-Path -LiteralPath $dst) -and (Get-Item -LiteralPath $dst).LastWriteTimeUtc -ge (Get-Item -LiteralPath $src).LastWriteTimeUtc) { return '' }
    Copy-Item -LiteralPath $src -Destination $dst -Force
    Write-Log "v$Version  copied $($mod.dll) into the game folder"
    return "$($mod.dll) copied into the game folder"
}

# $want: hashtable mod id -> $true (enable) / $false (disable). Returns a status message.
# Refuses to write while the game is running or if a mod has unexpected bytes; backs up the EXE first.
function Apply-Mods([hashtable]$want) {
    if (Get-Process -Name 'TheIOfTheDragon' -ErrorAction SilentlyContinue) {
        throw 'The game is still running - please close it first.'
    }
    $d = Read-Exe
    $before = Sha256 $d
    $changes = @()
    foreach ($mod in $Cfg.mods) {
        if (-not $want.ContainsKey($mod.id)) { continue }
        $st = Get-ModState $d $mod
        $target = if ($want[$mod.id]) { 'on' } else { 'off' }
        if ($st -eq $target) { continue }
        if ($st -eq 'unknown') { throw "$($mod.id): unexpected bytes in the EXE - not changed (unknown game version or foreign patch)." }
        foreach ($p in $mod.patches) {
            $o = [Convert]::ToInt32($p.offset, 16)
            $bytes = if ($want[$mod.id]) { HexToBytes $p.new } else { HexToBytes $p.old }
            [Array]::Copy($bytes, 0, $d, $o, $bytes.Length)
        }
        $changes += "$($mod.id) -> $target"
    }
    if ($changes.Count -eq 0) { return 'No change needed.' }
    if (-not $NoBackup) {
        $bdir = Join-Path $ExeDir 'Backups'
        if (-not (Test-Path $bdir)) { New-Item -ItemType Directory $bdir | Out-Null }
        $bn = 'TheIOfTheDragon_' + (Get-Date -Format 'yyyy-MM-dd_HHmmss') + '_modpatcher.exe'
        $bp = Join-Path $bdir $bn
        if (Test-Path $bp) { throw "Backup already exists: $bp" }
        Copy-Item -LiteralPath $Exe -Destination $bp
    }
    [IO.File]::WriteAllBytes($Exe, $d)
    $after = Sha256 $d
    $msg = ($changes -join ', ') + "`r`nHash before $before`r`nHash after  $after"
    Write-Log ("v$Version  " + ($changes -join ', ') + "  $before -> $after")
    return $msg
}

# Text report: EXE hash plus state of each mod (warns if a mod is enabled but its DLL is missing)
function Get-StatusText {
    $d = Read-Exe
    $lines = @("Mod Patcher v$Version", "EXE: $Exe", "SHA-256: $(Sha256 $d)")
    foreach ($mod in $Cfg.mods) {
        $st = Get-ModState $d $mod
        $dllOk = Test-Path (Join-Path $ExeDir $mod.dll)
        $w = if ($st -eq 'on' -and -not $dllOk) { "  WARNING: $($mod.dll) is missing - the game will not start like this!" } else { '' }
        $lines += ('{0,-10} {1}{2}' -f $mod.id, $st, $w)
    }
    return ($lines -join "`r`n")
}

# ---------- Command line mode ----------
if ($Status -or $Set) {
    try {
        if ($Set) {
            $want = @{}
            foreach ($kv in $Set.Split(',')) {
                $k, $v = $kv.Split('=').Trim()
                if (-not ($Cfg.mods | Where-Object id -eq $k)) { throw "Unknown mod: $k" }
                $want[$k] = @('on', 'an', '1', 'yes', 'ja', 'true') -contains $v.ToLower()
            }
            Expand-Uses $want
            foreach ($mod in $Cfg.mods) { if ($want[$mod.id]) { $m = Install-Shipped $mod; if ($m) { Write-Output $m } } }
            Write-Output (Apply-Mods $want)
        }
        Write-Output (Get-StatusText)
        exit 0
    } catch { Write-Output "ERROR: $($_.Exception.Message)"; exit 1 }
}

# ---------- GUI (one checkbox + state label per mod) ----------
try {
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

# Ask for the EXE with a file dialog; the choice is remembered in modpatcher.cfg.
function Select-Exe {
    $dlg = New-Object Windows.Forms.OpenFileDialog
    $dlg.Title = "Select $($Cfg.exe) in the game folder"
    $dlg.Filter = "$($Cfg.exe)|$($Cfg.exe)|Programs (*.exe)|*.exe"
    if (Test-Path -LiteralPath $ExeDir) { $dlg.InitialDirectory = $ExeDir }
    if ($dlg.ShowDialog() -ne 'OK') { return $false }
    Set-Exe $dlg.FileName
    Set-Content -Path $CfgFile -Value $script:Exe -Encoding UTF8
    return $true
}

$rowH = 34
$formH = 196 + $rowH * $Cfg.mods.Count
$form = New-Object Windows.Forms.Form
$form.Text = "The I of the Dragon - Mod Patcher v$Version" + $(if ($isAdmin) { ' (Admin)' } else { '' })
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'; $form.MaximizeBox = $false
$form.Font = New-Object Drawing.Font('Segoe UI', 10)
$form.ClientSize = New-Object Drawing.Size(600, $formH)

$y = 12
$checks = @{}; $labels = @{}
foreach ($mod in $Cfg.mods) {
    $cb = New-Object Windows.Forms.CheckBox
    $cb.Text = $mod.name; $cb.Location = New-Object Drawing.Point(14, $y); $cb.Size = New-Object Drawing.Size(280, 26)
    $tip = New-Object Windows.Forms.ToolTip; $tip.SetToolTip($cb, $mod.info)
    $lb = New-Object Windows.Forms.Label
    $lb.Location = New-Object Drawing.Point(300, ($y + 4)); $lb.Size = New-Object Drawing.Size(290, 24)
    $form.Controls.AddRange(@($cb, $lb))
    $checks[$mod.id] = $cb; $labels[$mod.id] = $lb
    if ($mod.uses) {   # v1.5: checking this mod also checks the mods it uses (EmberSight)
        $cb.Tag = $mod.uses
        $cb.Add_CheckedChanged({ param($s, $e) if ($s.Checked) { foreach ($u in $s.Tag) { if ($checks[$u] -and $checks[$u].Enabled) { $checks[$u].Checked = $true } } } })
    }
    $y += $rowH
}
$info = New-Object Windows.Forms.TextBox
$info.Multiline = $true; $info.ReadOnly = $true; $info.Font = New-Object Drawing.Font('Consolas', 8.5)
$info.Location = New-Object Drawing.Point(14, ($y + 4)); $info.Size = New-Object Drawing.Size(572, 96)
$hint = New-Object Windows.Forms.Label
$hint.Location = New-Object Drawing.Point(14, ($y + 108)); $hint.Size = New-Object Drawing.Size(572, 22); $hint.ForeColor = 'Firebrick'
if (-not $isAdmin) { $hint.Text = 'Not running as administrator - writing may fail in protected folders.' }
$btnBrowse = New-Object Windows.Forms.Button
$btnBrowse.Text = 'Select EXE...'; $btnBrowse.Location = New-Object Drawing.Point(14, ($y + 136)); $btnBrowse.Size = New-Object Drawing.Size(130, 32)
$btnApply = New-Object Windows.Forms.Button
$btnApply.Text = 'Apply'; $btnApply.Location = New-Object Drawing.Point(370, ($y + 136)); $btnApply.Size = New-Object Drawing.Size(105, 32)
$btnClose = New-Object Windows.Forms.Button
$btnClose.Text = 'Close'; $btnClose.Location = New-Object Drawing.Point(481, ($y + 136)); $btnClose.Size = New-Object Drawing.Size(105, 32)
$form.Controls.AddRange(@($info, $hint, $btnBrowse, $btnApply, $btnClose))
$form.AcceptButton = $btnApply; $form.CancelButton = $btnClose

function Refresh-Ui {
    try {
        $d = Read-Exe
        $btnApply.Enabled = $true
        foreach ($mod in $Cfg.mods) {
            $st = Get-ModState $d $mod
            $cb = $checks[$mod.id]; $lb = $labels[$mod.id]
            $dllOk = Test-Path (Join-Path $ExeDir $mod.dll)
            $cb.Checked = ($st -eq 'on'); $cb.Enabled = ($st -ne 'unknown')
            switch ($st) {
                'on'  { $lb.Text = if ($dllOk) { "active ($($mod.dll))" } else { "active - $($mod.dll) MISSING!" }
                        $lb.ForeColor = if ($dllOk) { 'DarkGreen' } else { 'Red' } }
                'off' { $lb.Text = if ($dllOk) { 'off' } else { "off ($($mod.dll) not found)" }; $lb.ForeColor = 'Gray' }
                default { $lb.Text = 'unknown bytes - cannot be changed'; $lb.ForeColor = 'Red' }
            }
        }
        $info.Text = "EXE: $Exe`r`nSHA-256: $(Sha256 $d)"
    } catch {
        $btnApply.Enabled = $false
        foreach ($mod in $Cfg.mods) { $checks[$mod.id].Enabled = $false; $labels[$mod.id].Text = '' }
        $info.Text = "ERROR: $($_.Exception.Message)`r`nClick 'Select EXE...' and choose $($Cfg.exe) in the game folder."
    }
}

$btnBrowse.Add_Click({ if (Select-Exe) { Refresh-Ui } })
$btnApply.Add_Click({
    $want = @{}; $copied = @()
    foreach ($mod in $Cfg.mods) {
        $cb = $checks[$mod.id]
        if (-not $cb.Enabled) { continue }
        if ($cb.Checked) { try { $m = Install-Shipped $mod; if ($m) { $copied += $m } } catch { [Windows.Forms.MessageBox]::Show("$($mod.dll) could not be copied: $($_.Exception.Message)", 'Mod Patcher', 'OK', 'Warning') | Out-Null } }
        if ($cb.Checked -and -not (Test-Path (Join-Path $ExeDir $mod.dll))) {
            [Windows.Forms.MessageBox]::Show("$($mod.dll) is missing in the game folder - $($mod.name) will not be enabled.", 'Mod Patcher', 'OK', 'Warning') | Out-Null
            continue
        }
        $want[$mod.id] = $cb.Checked
    }
    try {
        $msg = Apply-Mods $want
        Refresh-Ui
        $info.Text = (($copied + @($msg)) -join "`r`n") + "`r`n" + $info.Text.Split("`n")[0]
    } catch {
        $m = $_.Exception.Message
        if ($_.Exception -is [UnauthorizedAccessException] -or $m -match 'denied') { $m += "`r`n`r`nStart the mod patcher as administrator." }
        [Windows.Forms.MessageBox]::Show($m, 'Mod Patcher', 'OK', 'Error') | Out-Null
        Refresh-Ui
    }
})
$btnClose.Add_Click({ $form.Close() })

# EXE not found next to the mod-patcher folder: ask for it right away.
$form.Add_Shown({ if (-not (Test-Path -LiteralPath $Exe)) { [void](Select-Exe) }; Refresh-Ui })
Refresh-Ui
[void]$form.ShowDialog()
} catch {
    Show-Fatal ("The mod patcher could not start:`r`n`r`n" + $_.Exception.Message + "`r`n(line " + $_.InvocationInfo.ScriptLineNumber + ')')
    exit 1
}