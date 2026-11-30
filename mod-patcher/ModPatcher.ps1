# Mod patcher for TheIOfTheDragon.exe - enables/disables the EXE patches of each mod.
# Patch definitions: mods.json (offsets, original and patched bytes per mod).
# GUI:  ModPatcher.bat
# CLI:  powershell -File ModPatcher.ps1 [-Exe <path>] [-Status] [-Set "grafikmod=on,trainer=off"] [-NoBackup]
#       -Set accepts on/an/1/yes/ja for enabled, anything else for disabled.
param(
    [string]$Exe,
    [string]$Set,
    [switch]$Status,
    [switch]$NoBackup
)
$ErrorActionPreference = 'Stop'
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$InstallDir = Split-Path -Parent $Here
$Cfg = Get-Content -Raw -Encoding UTF8 (Join-Path $Here 'mods.json') | ConvertFrom-Json
if (-not $Exe) { $Exe = Join-Path $InstallDir $Cfg.exe }
$ExeDir = Split-Path -Parent ([IO.Path]::GetFullPath($Exe))
$LogFile = Join-Path $Here 'modpatcher.log'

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
    Write-Log (($changes -join ', ') + "  $before -> $after")
    return $msg
}

# Text report: EXE hash plus state of each mod (warns if a mod is enabled but its DLL is missing)
function Get-StatusText {
    $d = Read-Exe
    $lines = @("EXE: $Exe", "SHA-256: $(Sha256 $d)")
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
            Write-Output (Apply-Mods $want)
        }
        Write-Output (Get-StatusText)
        exit 0
    } catch { Write-Output "ERROR: $($_.Exception.Message)"; exit 1 }
}

# ---------- GUI (one checkbox + state label per mod) ----------
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$form = New-Object Windows.Forms.Form
$form.Text = 'The I of the Dragon - Mod Patcher'
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'; $form.MaximizeBox = $false
$form.Font = New-Object Drawing.Font('Segoe UI', 10)
$form.ClientSize = New-Object Drawing.Size(560, 150 + 34 * $Cfg.mods.Count)

$y = 12
$checks = @{}; $labels = @{}
foreach ($mod in $Cfg.mods) {
    $cb = New-Object Windows.Forms.CheckBox
    $cb.Text = $mod.name; $cb.Location = New-Object Drawing.Point(14, $y); $cb.Size = New-Object Drawing.Size(230, 26)
    $lb = New-Object Windows.Forms.Label
    $lb.Location = New-Object Drawing.Point(250, ($y + 4)); $lb.Size = New-Object Drawing.Size(300, 24)
    $form.Controls.AddRange(@($cb, $lb))
    $checks[$mod.id] = $cb; $labels[$mod.id] = $lb
    $y += 34
}
$info = New-Object Windows.Forms.TextBox
$info.Multiline = $true; $info.ReadOnly = $true; $info.Font = New-Object Drawing.Font('Consolas', 8.5)
$info.Location = New-Object Drawing.Point(14, ($y + 4)); $info.Size = New-Object Drawing.Size(532, 80)
$btnApply = New-Object Windows.Forms.Button
$btnApply.Text = 'Apply'; $btnApply.Location = New-Object Drawing.Point(330, ($y + 94)); $btnApply.Size = New-Object Drawing.Size(105, 32)
$btnClose = New-Object Windows.Forms.Button
$btnClose.Text = 'Close'; $btnClose.Location = New-Object Drawing.Point(441, ($y + 94)); $btnClose.Size = New-Object Drawing.Size(105, 32)
$form.Controls.AddRange(@($info, $btnApply, $btnClose))

function Refresh-Ui {
    try {
        $d = Read-Exe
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
    } catch { $info.Text = "ERROR: $($_.Exception.Message)" }
}

$btnApply.Add_Click({
    $want = @{}
    foreach ($mod in $Cfg.mods) {
        $cb = $checks[$mod.id]
        if (-not $cb.Enabled) { continue }
        if ($cb.Checked -and -not (Test-Path (Join-Path $ExeDir $mod.dll))) {
            [Windows.Forms.MessageBox]::Show("$($mod.dll) is missing in the game folder - $($mod.name) will not be enabled.", 'Mod Patcher', 'OK', 'Warning') | Out-Null
            continue
        }
        $want[$mod.id] = $cb.Checked
    }
    try {
        $msg = Apply-Mods $want
        Refresh-Ui
        $info.Text = $msg + "`r`n" + $info.Text.Split("`n")[0]
    } catch {
        [Windows.Forms.MessageBox]::Show($_.Exception.Message, 'Mod Patcher', 'OK', 'Error') | Out-Null
        Refresh-Ui
    }
})
$btnClose.Add_Click({ $form.Close() })
Refresh-Ui
[void]$form.ShowDialog()
