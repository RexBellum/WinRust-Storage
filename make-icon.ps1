# SPDX-License-Identifier: MIT OR Apache-2.0
# Draw each icon at its target size and assemble PNG frames into a Windows ICO directory.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$icons=@()
foreach($side in 16,20,24,32,40,48,64,96,128,256){
 $bmp=[Drawing.Bitmap]::new($side,$side)
 $graphics=[Drawing.Graphics]::FromImage($bmp)
 $graphics.SmoothingMode='AntiAlias'
 $graphics.ScaleTransform($side/64.0,$side/64.0)
 foreach($shape in @(@('#101922',1,1,62,62,13),@('#63E3BF',8,8,26,30,4),@('#419AAB',38,8,18,15,3),@('#727BC8',38,27,18,11,3),@('#277967',8,42,48,14,4),@('#B9FFE8',45,47,5,5,2))){
 $color,$x,$y,$w,$h,$rad=$shape
 $d=2*$rad
 $brush=[Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml($color))
 $path=[Drawing.Drawing2D.GraphicsPath]::new()
 $path.AddArc($x,$y,$d,$d,180,90)
 $path.AddArc(($x+$w-$d),$y,$d,$d,270,90)
 $path.AddArc(($x+$w-$d),($y+$h-$d),$d,$d,0,90)
 $path.AddArc($x,($y+$h-$d),$d,$d,90,90)
 $path.CloseFigure()
 $graphics.FillPath($brush,$path)
 $brush.Dispose();$path.Dispose()
 }
 $mem=[IO.MemoryStream]::new()
 $bmp.Save($mem,[Drawing.Imaging.ImageFormat]::Png)
 $icons+=@{side=$side;bytes=$mem.ToArray()}
 $mem.Dispose();$graphics.Dispose();$bmp.Dispose()
}
$out=[IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\storage.ico"))
try{
 $out.Write([uint16]0);$out.Write([uint16]1);$out.Write([uint16]$icons.Count)
 $offset=6+16*$icons.Count
 foreach($i in $icons){
 $out.Write([byte]($i.side%256));$out.Write([byte]($i.side%256));$out.Write([uint16]0)
 $out.Write([uint16]1);$out.Write([uint16]32);$out.Write([int]$i.bytes.Length);$out.Write([int]$offset)
 $offset+=$i.bytes.Length
 }
 foreach($i in $icons){$out.Write([byte[]]$i.bytes)}
}finally{$out.Dispose()}
