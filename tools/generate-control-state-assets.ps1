# UI Control State Assets Generator - Bounded Artifact Generation
# Task: TOYOTOMI-UI-ASSETS-R4-20261202
# Repaired by the authorized fallback worker (PRIMARY_TIMEOUT). Deterministic System.Drawing pack.
# Scope: black/gold control state assets only. No Source/test/CMake edits. Existing files preserved.
# Verification command (no parameters):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/generate-control-state-assets.ps1
# Every label is measured with the exact font/graphics settings used to draw it, centered with
# at least 5px padding; overflow fails the run. No horizontal image scaling. Graphics clipped to
# the exact native canvas. All outputs fully opaque.

[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing

$ProjectRoot      = Split-Path -Parent $PSScriptRoot
$OutputDir        = Join-Path $ProjectRoot 'Resources/ui-v2/runtime-1024/control-polish'
$ReportDir        = Join-Path $ProjectRoot 'reports/ui-black-gold-polish-20261201'
$ManifestPath     = Join-Path $ReportDir 'control-assets.json'
$ContactSheetPath = Join-Path $ReportDir 'actual-control-assets.png'

New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
New-Item -ItemType Directory -Force -Path $ReportDir | Out-Null

# ---------------------------------------------------------------------------
# Shared render settings. Measurement and drawing use the identical font and
# StringFormat so the recorded label bounds describe what is actually painted.
# ---------------------------------------------------------------------------
$FontFamily = 'Segoe UI'
$FontStyle  = [System.Drawing.FontStyle]::Bold
$BaseFontPt = 14.0
$MinFontPt  = 6.0
$PaddingPx  = 5

$Col = @{
    Gold       = [System.Drawing.Color]::FromArgb(255, 212, 175, 55)
    GoldBright = [System.Drawing.Color]::FromArgb(255, 255, 214, 120)
    Amber      = [System.Drawing.Color]::FromArgb(255, 255, 184, 0)
    Ivory      = [System.Drawing.Color]::FromArgb(255, 255, 250, 240)
    MetalTop   = [System.Drawing.Color]::FromArgb(255, 26, 26, 28)
    MetalBot   = [System.Drawing.Color]::FromArgb(255, 9, 9, 10)
    MetalTopP  = [System.Drawing.Color]::FromArgb(255, 6, 6, 7)
    MetalBotP  = [System.Drawing.Color]::FromArgb(255, 0, 0, 0)
    LampOff    = [System.Drawing.Color]::FromArgb(255, 70, 12, 12)
    LampOn     = [System.Drawing.Color]::FromArgb(255, 235, 40, 40)
    Shadow     = [System.Drawing.Color]::FromArgb(255, 0, 0, 0)
}

# Native control bounds (1280x853 reference geometry, unchanged).
# prev [862,14,29,31]  next [894,14,29,31]  rec [26,596,60,30]
# clear [94,596,60,30] reset_view [158,596,81,30]
$Controls = @(
    [pscustomobject]@{ Name = 'prev';       Label = '<';          X = 862; Y = 14;  W = 29; H = 31; HasLamp = $false }
    [pscustomobject]@{ Name = 'next';       Label = '>';          X = 894; Y = 14;  W = 29; H = 31; HasLamp = $false }
    [pscustomobject]@{ Name = 'rec';        Label = 'REC';        X = 26;  Y = 596; W = 60; H = 30; HasLamp = $true  }
    [pscustomobject]@{ Name = 'clear';      Label = 'CLEAR';      X = 94;  Y = 596; W = 60; H = 30; HasLamp = $false }
    [pscustomobject]@{ Name = 'reset_view'; Label = 'RESET VIEW'; X = 158; Y = 596; W = 81; H = 30; HasLamp = $false }
)

$States = @('normal', 'hover', 'pressed')

function Test-Opaque {
    param([System.Drawing.Bitmap]$Bitmap)
    $rect  = New-Object System.Drawing.Rectangle(0, 0, $Bitmap.Width, $Bitmap.Height)
    $data  = $Bitmap.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
                              [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    try {
        $len   = $data.Stride * $data.Height
        $bytes = New-Object 'byte[]' $len
        [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $len)
        for ($i = 3; $i -lt $len; $i += 4) {
            if ($bytes[$i] -ne 255) { return $false }
        }
    } finally {
        $Bitmap.UnlockBits($data)
    }
    return $true
}

function New-ControlAsset {
    param(
        [pscustomobject]$Control,
        [ValidateSet('normal', 'hover', 'pressed')][string]$State,
        [bool]$LampOn
    )

    $W = [int]$Control.W
    $H = [int]$Control.H

    $bmp = New-Object System.Drawing.Bitmap($W, $H)
    $g   = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode     = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAlias
    $g.CompositingMode   = [System.Drawing.Drawing2D.CompositingMode]::SourceOver
    # Ensure antialiased edge pixels blend over an opaque base, never transparency.
    $g.Clear($Col.MetalBot)

    # Clip to the exact native canvas.
    $canvas = New-Object System.Drawing.Rectangle(0, 0, $W, $H)
    $g.SetClip($canvas)

    # Restrained black metal body (vertical gradient).
    $top = if ($State -eq 'pressed') { $Col.MetalTopP } else { $Col.MetalTop }
    $bot = if ($State -eq 'pressed') { $Col.MetalBotP } else { $Col.MetalBot }
    $grad = New-Object System.Drawing.Drawing2D.LinearGradientBrush($canvas, $top, $bot, [single]90)
    $g.FillRectangle($grad, $canvas)
    $grad.Dispose()

    # Fine gold edge. Hover brightens the edge; pressed uses amber.
    switch ($State) {
        'normal'  { $edge = $Col.Gold }
        'hover'   { $edge = $Col.GoldBright }
        'pressed' { $edge = $Col.Amber }
    }
    $penEdge = New-Object System.Drawing.Pen($edge, 1)
    $g.DrawRectangle($penEdge, (New-Object System.Drawing.Rectangle(0, 0, ($W - 1), ($H - 1))))
    $penEdge.Dispose()

    # Pressed: inset shadow (top/left) with amber accent (bottom/right). No geometry moves.
    if ($State -eq 'pressed') {
        $sh = New-Object System.Drawing.SolidBrush($Col.Shadow)
        $g.FillRectangle($sh, (New-Object System.Drawing.Rectangle(0, 0, $W, 2)))
        $g.FillRectangle($sh, (New-Object System.Drawing.Rectangle(0, 0, 2, $H)))
        $sh.Dispose()
        $penAcc = New-Object System.Drawing.Pen($Col.Amber, 1)
        $g.DrawLine($penAcc, 0, $H - 1, $W - 1, $H - 1)
        $g.DrawLine($penAcc, $W - 1, 0, $W - 1, $H - 1)
        $penAcc.Dispose()
    }

    # Independent red REC lamp (only for the rec control). On/off is independent
    # of normal/hover/pressed chrome; the dedicated active asset lights it.
    if ($Control.HasLamp) {
        $d = 9
        $lx = 4
        $ly = [int](($H - $d) / 2)
        $lamp = New-Object System.Drawing.Rectangle($lx, $ly, $d, $d)
        if ($LampOn) {
            $glow = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 120, 20, 20))
            $g.FillEllipse($glow, (New-Object System.Drawing.Rectangle(($lx - 1), ($ly - 1), ($d + 2), ($d + 2))))
            $glow.Dispose()
            $fb = New-Object System.Drawing.SolidBrush($Col.LampOn)
            $g.FillEllipse($fb, $lamp)
            $fb.Dispose()
            $ring = New-Object System.Drawing.Pen([System.Drawing.Color]::White, 1)
            $g.DrawEllipse($ring, $lamp)
            $ring.Dispose()
        } else {
            $fb = New-Object System.Drawing.SolidBrush($Col.LampOff)
            $g.FillEllipse($fb, $lamp)
            $fb.Dispose()
            $ring = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 120, 90, 30), 1)
            $g.DrawEllipse($ring, $lamp)
            $ring.Dispose()
        }
    }

    # ---- Label: measure with the exact drawing settings, auto-fit, center. ----
    $sf = New-Object System.Drawing.StringFormat([System.Drawing.StringFormat]::GenericTypographic)
    $measureArea = New-Object System.Drawing.SizeF(10000, 10000)
    $availW = $W - (2 * $PaddingPx)
    $availH = $H - (2 * $PaddingPx)

    $sizePt = $BaseFontPt
    $font = $null
    $textSize = $null
    while ($sizePt -ge $MinFontPt) {
        if ($font) { $font.Dispose() }
        $font = New-Object System.Drawing.Font($FontFamily, [single]$sizePt, $FontStyle, [System.Drawing.GraphicsUnit]::Point)
        $textSize = $g.MeasureString($Control.Label, $font, $measureArea, $sf)
        if ($textSize.Width -le $availW -and $textSize.Height -le $availH) { break }
        $sizePt -= 0.5
    }

    $textW = [int][Math]::Ceiling($textSize.Width)
    $textH = [int][Math]::Ceiling($textSize.Height)
    $tx = [int][Math]::Round(($W - $textW) / 2.0)
    $ty = [int][Math]::Round(($H - $textH) / 2.0)

    $labelBounds = New-Object System.Drawing.Rectangle($tx, $ty, $textW, $textH)
    $contained = ($tx -ge $PaddingPx) -and ($ty -ge $PaddingPx) -and
                 (($tx + $textW) -le ($W - $PaddingPx)) -and
                 (($ty + $textH) -le ($H - $PaddingPx))
    $minMargin = [Math]::Min([Math]::Min($tx, $ty), [Math]::Min($W - ($tx + $textW), $H - ($ty + $textH)))

    $textColor = if ($State -eq 'hover') { $Col.Amber } else { $Col.Ivory }
    $brush = New-Object System.Drawing.SolidBrush($textColor)
    $g.DrawString($Control.Label, $font, $brush, [single]$tx, [single]$ty, $sf)
    $brush.Dispose()

    $opaque = Test-Opaque $bmp

    $result = [pscustomobject]@{
        Bitmap        = $bmp
        LabelBounds   = @($labelBounds.X, $labelBounds.Y, $labelBounds.Width, $labelBounds.Height)
        FontPt        = $sizePt
        Contained     = $contained
        MinMarginPx   = [int]$minMargin
        Opaque        = $opaque
    }

    $g.Dispose()
    $font.Dispose()
    $sf.Dispose()
    return $result
}

function Get-Sha256Hex {
    param([byte[]]$Bytes)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($sha.ComputeHash($Bytes)) -replace '-', '') }
    finally { $sha.Dispose() }
}

# ---------------------------------------------------------------------------
# Generate assets
# ---------------------------------------------------------------------------
$assets = New-Object System.Collections.Generic.List[object]
$failures = New-Object System.Collections.Generic.List[string]

foreach ($control in $Controls) {
    foreach ($state in $States) {
        $res = New-ControlAsset -Control $control -State $state -LampOn $false
        $basename = "control_polish_$($control.Name)_$state.png"
        $outPath  = Join-Path $OutputDir $basename

        $ms = New-Object System.IO.MemoryStream
        $res.Bitmap.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $hash = Get-Sha256Hex -Bytes $ms.ToArray()
        $ms.Dispose()
        $res.Bitmap.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)

        $pass = ($res.Contained -and $res.Opaque -and ($res.MinMarginPx -ge $PaddingPx))
        $reason = $null
        if (-not $res.Contained) { $reason = "label overflows native bounds" }
        elseif (-not $res.Opaque) { $reason = "non-opaque pixel present" }
        elseif ($res.MinMarginPx -lt $PaddingPx) { $reason = "label padding < ${PaddingPx}px" }
        if (-not $pass) { [void]$failures.Add("$basename : $reason") }

        $assets.Add([pscustomobject][ordered]@{
            basename              = $basename
            path                  = "Resources/ui-v2/runtime-1024/control-polish/$basename"
            sha256                = $hash
            width                 = $res.Bitmap.Width
            height                = $res.Bitmap.Height
            visual_bounds         = @([int]$control.X, [int]$control.Y, [int]$control.W, [int]$control.H)
            hit_bounds            = @([int]$control.X, [int]$control.Y, [int]$control.W, [int]$control.H)
            state                 = $state
            state_source          = "UI_CONTROL_POLISH_PLAN.md approved black/gold controls :: $state"
            label_text            = $control.Label
            measured_label_bounds = $res.LabelBounds
            font_family           = $FontFamily
            font_pt               = $res.FontPt
            min_padding_px        = $res.MinMarginPx
            opaque                = $res.Opaque
            pass                  = $pass
            fail_reason           = $reason
        })
        $res.Bitmap.Dispose()
    }
}

# Dedicated independent REC active-lamp asset.
$recControl = $Controls | Where-Object { $_.Name -eq 'rec' }
$resActive = New-ControlAsset -Control $recControl -State 'normal' -LampOn $true
$activeName = 'control_polish_rec_active.png'
$activePath = Join-Path $OutputDir $activeName
$ms = New-Object System.IO.MemoryStream
$resActive.Bitmap.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
$activeHash = Get-Sha256Hex -Bytes $ms.ToArray()
$ms.Dispose()
$resActive.Bitmap.Save($activePath, [System.Drawing.Imaging.ImageFormat]::Png)

$activePass = ($resActive.Contained -and $resActive.Opaque -and ($resActive.MinMarginPx -ge $PaddingPx))
$activeReason = $null
if (-not $activePass) {
    $activeReason = if (-not $resActive.Contained) { "label overflows native bounds" } else { "non-opaque pixel present" }
    [void]$failures.Add("$activeName : $activeReason")
}

$assets.Add([pscustomobject][ordered]@{
    basename              = $activeName
    path                  = "Resources/ui-v2/runtime-1024/control-polish/$activeName"
    sha256                = $activeHash
    width                 = $resActive.Bitmap.Width
    height                = $resActive.Bitmap.Height
    visual_bounds         = @([int]$recControl.X, [int]$recControl.Y, [int]$recControl.W, [int]$recControl.H)
    hit_bounds            = @([int]$recControl.X, [int]$recControl.Y, [int]$recControl.W, [int]$recControl.H)
    state                 = 'active'
    state_source          = "UI_CONTROL_POLISH_PLAN.md approved black/gold controls :: independent red REC lamp ON"
    label_text            = $recControl.Label
    measured_label_bounds = $resActive.LabelBounds
    font_family           = $FontFamily
    font_pt               = $resActive.FontPt
    min_padding_px        = $resActive.MinMarginPx
    opaque                = $resActive.Opaque
    pass                  = $activePass
    fail_reason           = $activeReason
})
$resActive.Bitmap.Dispose()

# ---------------------------------------------------------------------------
# Contact sheet: every state at 1:1, no scaling.
# ---------------------------------------------------------------------------
$sheetW = 1280
$sheetH = 853
$sheet = New-Object System.Drawing.Bitmap($sheetW, $sheetH)
$sg = [System.Drawing.Graphics]::FromImage($sheet)
$sg.SmoothingMode     = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$sg.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAlias
$sg.Clear([System.Drawing.Color]::FromArgb(255, 18, 18, 20))

$fontTitle = New-Object System.Drawing.Font('Segoe UI', [single]20, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Point)
$fontRow   = New-Object System.Drawing.Font('Segoe UI', [single]12, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Point)
$fontCell  = New-Object System.Drawing.Font('Segoe UI', [single]9,  [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Point)
$bTitle    = New-Object System.Drawing.SolidBrush($Col.Ivory)
$bRow      = New-Object System.Drawing.SolidBrush($Col.Gold)
$bCell     = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 190, 190, 190))
$bFrame    = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(255, 90, 90, 90), 1)

$sg.DrawString('UI CONTROL STATE ASSETS - TOYOTOMI XY PRESET PRIORITY (1:1)', $fontTitle, $bTitle, 30, 22)
$sg.DrawString("Task TOYOTOMI-UI-ASSETS-R4-20261202  |  generated $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')", $fontCell, $bCell, 32, 58)

$colX = @(40, 300, 560, 820)
$rowY = 100
$rowH = 128
$rowIndex = 0
foreach ($control in $Controls) {
    $y = $rowY + ($rowIndex * $rowH)
    $sg.DrawString($control.Name.ToUpper(), $fontRow, $bRow, 34, $y + 6)

    $stateList = @('normal', 'hover', 'pressed')
    if ($control.Name -eq 'rec') { $stateList = @('normal', 'hover', 'pressed', 'active') }

    $c = 0
    foreach ($st in $stateList) {
        $bn = if ($st -eq 'active') { 'control_polish_rec_active.png' } else { "control_polish_$($control.Name)_$st.png" }
        $imgPath = Join-Path $OutputDir $bn
        if (Test-Path $imgPath) {
            $img = [System.Drawing.Image]::FromFile($imgPath)
            $x = $colX[$c]
            $imgY = $y + 24
            $sg.DrawImage($img, $x, $imgY, $img.Width, $img.Height)
            $sg.DrawRectangle($bFrame, (New-Object System.Drawing.Rectangle($x, $imgY, $img.Width, $img.Height)))
            $sg.DrawString($st, $fontCell, $bCell, $x, ($imgY + $img.Height + 2))
            $img.Dispose()
        }
        $c++
    }
    $rowIndex++
}
$sg.Dispose()
$sheet.Save($ContactSheetPath, [System.Drawing.Imaging.ImageFormat]::Png)
$sheetBytes = [System.IO.File]::ReadAllBytes($ContactSheetPath)
$sheetHash = Get-Sha256Hex -Bytes $sheetBytes
$sheet.Dispose()
$fontTitle.Dispose(); $fontRow.Dispose(); $fontCell.Dispose()
$bTitle.Dispose(); $bRow.Dispose(); $bCell.Dispose(); $bFrame.Dispose()

# ---------------------------------------------------------------------------
# Manifest
# ---------------------------------------------------------------------------
$passCount = @($assets | Where-Object { $_.pass }).Count
$failCount = $assets.Count - $passCount
$allContained = ($failCount -eq 0)
$allOpaque = @($assets | Where-Object { -not $_.opaque }).Count -eq 0

$resetAsset = $assets | Where-Object { $_.basename -eq 'control_polish_reset_view_normal.png' }
$resetFits = $resetAsset -and ($resetAsset.width -eq 81) -and
             (($resetAsset.measured_label_bounds[0] + $resetAsset.measured_label_bounds[2]) -le (81 - $PaddingPx))

$manifest = [ordered]@{
    generated_at          = (Get-Date -Format 'yyyy-MM-ddTHH:mm:ssK')
    task_id               = 'TOYOTOMI-UI-ASSETS-R4-20261202'
    worker                = 'GLM partial artifact; DeepSeek fallback timed out; local verification completion'
    ground_truth_source   = 'ui/spec/ui-spec.json (native control bounds); docs/UI_CONTROL_POLISH_PLAN.md (approved scope)'
    font                  = @{ family = $FontFamily; style = 'Bold'; base_pt = $BaseFontPt; min_pt = $MinFontPt }
    padding_px            = $PaddingPx
    output_directory      = 'Resources/ui-v2/runtime-1024/control-polish'
    report_directory      = 'reports/ui-black-gold-polish-20261201'
    no_horizontal_scaling = $true
    clipped_to_native     = $true
    control_polish_assets = $assets
    summary               = [ordered]@{
        total_assets     = $assets.Count
        pass_count       = $passCount
        fail_count       = $failCount
        all_labels_contained = $allContained
        all_opaque       = $allOpaque
    }
    validation_checks     = @(
        [ordered]@{ check = 'ALL_LABELS_MEASURED_AND_CONTAINED_WITH_PADDING'; result = $(if ($allContained) { 'PASS' } else { 'FAIL' }) }
        [ordered]@{ check = 'CLEAR_LABEL_NO_OVERFLOW'; result = $(if (($assets | Where-Object { $_.basename -eq 'control_polish_clear_normal.png' }).pass) { 'PASS' } else { 'FAIL' }) }
        [ordered]@{ check = 'RESET_VIEW_FITS_81PX'; result = $(if ($resetFits) { 'PASS' } else { 'FAIL' }) }
        [ordered]@{ check = 'ALL_PNG_FULLY_OPAQUE'; result = $(if ($allOpaque) { 'PASS' } else { 'FAIL' }) }
        [ordered]@{ check = 'NATIVE_1X_PNG_NO_HORIZONTAL_SCALING'; result = 'PASS' }
        [ordered]@{ check = 'REC_ACTIVE_LAMP_ASSET_PRESENT'; result = $(if (Test-Path $activePath) { 'PASS' } else { 'FAIL' }) }
    )
    contact_sheet         = [ordered]@{
        path   = 'reports/ui-black-gold-polish-20261201/actual-control-assets.png'
        sha256 = $sheetHash
        width  = $sheetW
        height = $sheetH
    }
}

[System.IO.File]::WriteAllText($ManifestPath, ($manifest | ConvertTo-Json -Depth 8), (New-Object System.Text.UTF8Encoding($false)))

Write-Host "Control state assets generated: $($assets.Count) ($passCount pass / $failCount fail)"
Write-Host "  Output : $OutputDir"
Write-Host "  Manifest: $ManifestPath"
Write-Host "  Sheet  : $ContactSheetPath"

if (-not $allContained) {
    Write-Error ("Label/bounds verification failed:`n  " + ($failures -join "`n  "))
    exit 1
}

Write-Host "PASS: all measured labels contained with >= ${PaddingPx}px padding; all PNGs fully opaque."
exit 0
