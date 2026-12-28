param([ValidateSet('Install','Uninstall')]$Action='Install',[string]$GameRoot)
$ErrorActionPreference='Stop'
if(!$GameRoot){
 foreach($d in $PSScriptRoot,(Split-Path $PSScriptRoot -Parent),'D:\Steam\steamapps\common\BBTAG',"${env:ProgramFiles(x86)}\Steam\steamapps\common\BBTAG"){
  if(Test-Path -LiteralPath (Join-Path $d 'BBTAG.exe')){$GameRoot=$d;break}
 }
}
if(!$GameRoot){
 Add-Type -AssemblyName System.Windows.Forms
 $dialog=New-Object System.Windows.Forms.FolderBrowserDialog
 $dialog.Description='Select the Steam BBTAG folder containing BBTAG.exe and asset'
 $dialog.ShowNewFolderButton=$false
 if($dialog.ShowDialog() -ne 'OK'){return}
 $GameRoot=$dialog.SelectedPath
}
$GameRoot=(Get-Item -LiteralPath $GameRoot).FullName
$exe=Join-Path $GameRoot 'BBTAG.exe'
$asset=Join-Path $GameRoot 'asset'
if(!(Test-Path -LiteralPath $exe -PathType Leaf) -or !(Test-Path -LiteralPath $asset -PathType Container)){throw 'Select the Steam BBTAG folder containing BBTAG.exe and asset.'}
if(Get-Process -Name BBTAG -ErrorAction SilentlyContinue){throw 'Close BlazBlue Cross Tag Battle first.'}
$dll=Join-Path $GameRoot 'dinput8.dll'
$ini=Join-Path $GameRoot 'dinput8.ini'
$marker=Join-Path $GameRoot 'spritefilter-install.json'
$manifest=Get-Content -LiteralPath "$PSScriptRoot\archives.json" -Raw|ConvertFrom-Json
if($manifest.Count -ne 180){throw 'Invalid manifest.'}
foreach($item in $manifest){if($item.name -notmatch '^[0-9a-f]{32}$'){throw 'Invalid archive name.'}}
function Get-Sha($path){(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
# Deletes only files this package generated, identified by name and hash.
function Remove-Generated{
 $kept=0
 foreach($item in $manifest){
  $file=Join-Path $asset $item.name
  if([IO.File]::Exists($file)){if((Get-Sha $file) -eq $item.hash){[IO.File]::Delete($file)}else{$kept++}}
 }
 if($kept){Write-Warning "$kept modified archives were left in place."}
}
if($Action -eq 'Install'){
 if(Test-Path -LiteralPath $marker){Write-Host 'Already installed. Run Uninstall.cmd first to reinstall.';return}
 $bytes=[IO.File]::ReadAllBytes($exe);$pe=[BitConverter]::ToInt32($bytes,60)
 if([BitConverter]::ToUInt32($bytes,$pe+8) -ne 0x62eb5311){throw 'Unsupported BBTAG.exe. This port targets the Steam build dated 2022-08-04.'}
 if(Test-Path -LiteralPath $dll){throw 'A dinput8.dll is already in the game folder. Rename it (for example dinput8_other.dll), run Install again, then set it under [ChainLoad] in dinput8.ini.'}
 foreach($item in $manifest){if(Test-Path -LiteralPath (Join-Path $asset $item.name)){throw "asset\$($item.name) already exists. No changes made."}}
 $tmp=Join-Path $GameRoot ('spritefilter-build-'+[guid]::NewGuid())
 [IO.Directory]::CreateDirectory($tmp)|Out-Null
 try{
  & "$PSScriptRoot\BuildSprites.exe" $asset $tmp "$PSScriptRoot\fighters.txt"
  if($LASTEXITCODE -ne 0){throw 'Sprite generation failed.'}
  Write-Host 'Checking archives...'
  foreach($item in $manifest){if((Get-Sha (Join-Path $tmp $item.name)) -ne $item.hash){throw "Archive mismatch: $($item.name)"}}
  foreach($item in $manifest){[IO.File]::Move((Join-Path $tmp $item.name),(Join-Path $asset $item.name))}
  $keptIni=Test-Path -LiteralPath $ini
  if(!$keptIni){[IO.File]::Copy("$PSScriptRoot\dinput8.ini",$ini)}
  [IO.File]::Copy("$PSScriptRoot\Filter\dinput8.dll",$dll)
  [IO.File]::WriteAllText($marker,(@{dll=(Get-Sha $dll);ini=(Get-Sha "$PSScriptRoot\dinput8.ini")}|ConvertTo-Json))
 }catch{
  Remove-Generated
  throw
 }finally{
  foreach($item in $manifest){$f=Join-Path $tmp $item.name;if([IO.File]::Exists($f)){[IO.File]::Delete($f)}}
  if(![IO.Directory]::GetFileSystemEntries($tmp).Length){[IO.Directory]::Delete($tmp)}
 }
 Write-Host 'Installed. Launch BlazBlue Cross Tag Battle from Steam.'
}else{
 if(!(Test-Path -LiteralPath $marker)){throw 'No installation record here. Files were left unchanged.'}
 $state=Get-Content -LiteralPath $marker -Raw|ConvertFrom-Json
 # The DLL goes first so the game never looks for archives that are gone.
 if(Test-Path -LiteralPath $dll){
  if((Get-Sha $dll) -eq $state.dll){[IO.File]::Delete($dll)}else{Write-Warning 'dinput8.dll was replaced and has been left in place.'}
 }
 Remove-Generated
 if((Test-Path -LiteralPath $ini) -and (Get-Sha $ini) -eq $state.ini){[IO.File]::Delete($ini)}
 [IO.File]::Delete($marker)
 Write-Host 'Removed the filter. An edited dinput8.ini and the log are left in place.'
}
