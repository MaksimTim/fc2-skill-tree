# Макет будущего экрана навыков: рисует mockup.png рядом с собой. В мод не входит.
Add-Type -AssemblyName System.Drawing
$s = 1.5
$bmp = [Drawing.Bitmap]::new(1920, 1080)
$g = [Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAlias'; $g.ScaleTransform($s, $s)
function C($r, $gr, $b) { [Drawing.Color]::FromArgb(255, $r, $gr, $b) }
$text = C 236 226 205; $faint = C 158 146 124; $gold = C 226 168 66; $dark = C 48 42 33; $off = C 92 84 70; $edge = C 112 90 56
function B($c) { [Drawing.SolidBrush]::new($c) }
function P($c, $w) { [Drawing.Pen]::new($c, $w) }
function T($t, $x, $y, $w, $size, $c, $bold = $false, $al = 'Near', $face = 'Segoe UI') {
    $f = [Drawing.Font]::new($face, $size, [Drawing.FontStyle]($bold ? 1 : 0), 'Pixel')
    $sf = [Drawing.StringFormat]::new(); $sf.Alignment = $al
    $g.DrawString($t, $f, (B $c), [Drawing.RectangleF]::new($x, $y, $w, 90), $sf)
}
$g.Clear((C 17 18 19))
$g.FillRectangle((B (C 24 21 17)), 40, 20, 1200, 680); $g.DrawRectangle((P $edge 1.5), 40, 20, 1200, 680)
T 'НАВЫКИ' 60 28 300 28 $text $true
T 'Уровень 12' 240 39 200 17 $text
T 'До следующего: 640 / 1120' 560 39 300 17 $faint $false 'Far'
T 'Очки навыков: 2' 920 34 300 20 $gold $true 'Far'
$g.FillRectangle((B $dark), 64, 72, 1152, 8); $g.FillRectangle((B $gold), 64, 72, 1152 * 640 / 1120, 8)

$rowY = 150, 258, 366, 474
$r = 25
# имя, значок, столбец (0..7, дробный = посередине), ряд, рангов, изучено, от какого зависит
$n = @(
    @('Живучесть', '🛡', 0.5, 0, 2, 2, -1), @('Быстрое восстановление', '⏱', 0, 1, 1, 1, 0), @('Огнестойкость', '🔥', 1, 1, 3, 1, 0),
    @('Полевой хирург', '✚', 0, 2, 2, 0, 1), @('Взрывоустойчивость', '💣', 1, 2, 2, 0, 2), @('Второе дыхание', '♥', 0, 3, 1, 0, 3),
    @('Выносливость', '⚡', 2.5, 0, 3, 2, -1), @('Быстрый отдых', '☕', 2, 1, 2, 1, 6), @('Прыгучесть', '⬆', 3, 1, 2, 0, 6),
    @('Движущаяся мишень', '🏃', 2, 2, 2, 0, 7), @('Мягкое приземление', '⬇', 3, 2, 2, 0, 8),
    @('Адреналин', '☠', 4.5, 0, 3, 2, -1), @('Хладнокровие', '🎯', 4, 1, 2, 0, 11), @('Мясник', '🔪', 5, 1, 2, 0, 11),
    @('Незаметность', '👁', 6.5, 0, 3, 0, -1), @('Тень', '🌙', 6, 1, 2, 0, 14), @('Следопыт', '🔭', 7, 1, 2, 0, 14))
$sel = 12
function X($i) { 60 + 72.5 + 145 * $n[$i][2] }
$b = 0
foreach ($t in 'ВЫЖИВАНИЕ', 'ПОДВИЖНОСТЬ', 'БОЙ', 'РАЗВЕДКА') {
    T $t (60 + 290 * $b) 90 290 15 $gold $true 'Center'
    if ($b) { $g.DrawLine((P $dark 1), 60 + 290 * $b, 96, 60 + 290 * $b, 552) }
    $b++
}
for ($i = 0; $i -lt $n.Count; $i++) {
    $d = $n[$i][6]; if ($d -lt 0) { continue }
    $pen = P ($n[$d][5] -gt 0 ? $gold : $off) 2.5
    $bend = $rowY[$n[$d][3]] + $r + 40
    $g.DrawLines($pen, [Drawing.PointF[]]@([Drawing.PointF]::new((X $d), $bend - 5), [Drawing.PointF]::new((X $d), $bend),
        [Drawing.PointF]::new((X $i), $bend), [Drawing.PointF]::new((X $i), $rowY[$n[$i][3]] - $r - 5)))
}
for ($i = 0; $i -lt $n.Count; $i++) {
    $name, $icon, $null, $row, $ranks, $got, $d = $n[$i]
    $x = X $i; $y = $rowY[$row]
    $locked = $d -ge 0 -and $n[$d][5] -eq 0
    $g.FillEllipse((B ($got ? (C 84 62 26) : $dark)), $x - $r, $y - $r, 2 * $r, 2 * $r)
    $g.DrawEllipse((P ($got ? $gold : $locked ? $off : $faint) 2.5), $x - $r, $y - $r, 2 * $r, 2 * $r)
    if ($i -eq $sel) { $g.DrawEllipse((P $text 2), $x - $r - 5, $y - $r - 5, 2 * $r + 10, 2 * $r + 10) }
    $f = [Drawing.Font]::new('Segoe UI Symbol', 25, 0, 'Pixel'); $sf = [Drawing.StringFormat]::new(); $sf.Alignment = 'Center'; $sf.LineAlignment = 'Center'
    $g.DrawString($icon, $f, (B ($got ? $gold : $locked ? $off : $text)), [Drawing.RectangleF]::new($x - 40, $y - 39, 80, 80), $sf)
    T $name ($x - 85) ($y + $r + 3) 170 12.5 ($locked ? $faint : $text) $true 'Center'
    $left = $x - ($ranks * 15 - 4) / 2
    for ($k = 0; $k -lt $ranks; $k++) { $g.FillRectangle((B ($k -lt $got ? $gold : $off)), $left + 15 * $k, $y + $r + 24, 11, 5) }
}
$g.DrawLine((P $off 1), 60, 562, 1220, 562)
T 'Хладнокровие' 60 570 400 22 $text $true
T 'Ранг 0 из 2' 230 577 200 15 $faint
T 'Убийство в голову сразу восполняет текущее неполное деление здоровья.' 60 602 440 16 $text
T '1.  Восполняет половину недостающего' 530 580 380 16 $text
T '2.  Восполняет деление целиком' 530 608 380 16 $faint
$g.FillRectangle((B $gold), 930, 582, 290, 44); T 'Изучить за 1 очко' 930 592 290 17 (C 28 22 12) $true 'Center'
T 'Мышь или стрелки: выбор    Enter: изучить    Esc: закрыть' 60 670 600 13 $faint
$bmp.Save("$PSScriptRoot\mockup.png"); $g.Dispose(); $bmp.Dispose()
