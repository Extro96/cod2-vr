param($S,$Out,[int]$X=0,[int]$Y=0,[int]$W=700,[int]$H=770)
Add-Type -AssemblyName System.Drawing; $o=New-Object Drawing.Bitmap 1800,680; $g=[Drawing.Graphics]::FromImage($o)
foreach($n in 0..11){ $p="$S\test.ini.$n.bmp"; if(Test-Path $p){ $m=[Drawing.Image]::FromFile($p); $g.DrawImage($m,(New-Object Drawing.Rectangle (($n%6)*300),([math]::Floor($n/6)*340),298,338),(New-Object Drawing.Rectangle $X,$Y,$W,$H),'Pixel'); $m.Dispose() } }
$o.Save($Out)
