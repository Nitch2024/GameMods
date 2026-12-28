param([ValidateSet('Install','Uninstall')]$Action='Install',[string]$GameRoot)
$ErrorActionPreference='Stop'
function Test-Game($d){(Test-Path -LiteralPath (Join-Path $d 'game.exe') -PathType Leaf) -and (Test-Path -LiteralPath (Join-Path $d 'fsroot\common.memfs') -PathType Leaf)}
if(!$GameRoot){
 foreach($d in $PSScriptRoot,(Split-Path $PSScriptRoot -Parent),'D:\Steam\steamapps\common\Blade Strangers',"${env:ProgramFiles(x86)}\Steam\steamapps\common\Blade Strangers"){
  if(Test-Game $d){$GameRoot=$d;break}
 }
}
if(!$GameRoot){
 Add-Type -AssemblyName System.Windows.Forms
 $dialog=New-Object System.Windows.Forms.FolderBrowserDialog
 $dialog.Description='Select the Steam Blade Strangers folder containing game.exe'
 $dialog.ShowNewFolderButton=$false
 if($dialog.ShowDialog() -ne 'OK'){return}
 $GameRoot=$dialog.SelectedPath
}
$GameRoot=(Get-Item -LiteralPath $GameRoot).FullName
if(!(Test-Game $GameRoot)){throw 'Select the Steam Blade Strangers folder containing game.exe and fsroot.'}
$exe=Join-Path $GameRoot 'game.exe'
if(Get-Process -Name game -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close Blade Strangers first.'}
$dll=Join-Path $GameRoot 'winmm.dll'
$ini=Join-Path $GameRoot 'winmm.ini'
$marker=Join-Path $GameRoot 'spritefilter-install.json'
function Get-Sha($path){(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
if($Action -eq 'Install'){
 if(Test-Path -LiteralPath $marker){Write-Host 'Already installed. Run Uninstall.cmd first to reinstall.';return}
 if(Test-Path -LiteralPath $dll){throw 'A winmm.dll is already in the game folder. Rename it (for example winmm_other.dll), run Install again, then set it under [ChainLoad] in winmm.ini.'}
 [IO.File]::Copy("$PSScriptRoot\Filter\winmm.dll",$dll)
 if(!(Test-Path -LiteralPath $ini)){[IO.File]::Copy("$PSScriptRoot\winmm.ini",$ini)}
 [IO.File]::WriteAllText($marker,(@{dll=(Get-Sha $dll);ini=(Get-Sha "$PSScriptRoot\winmm.ini")}|ConvertTo-Json))
 Write-Host 'Installed. Launch Blade Strangers from Steam.'
}else{
 if(!(Test-Path -LiteralPath $marker)){throw 'No installation record here. Files were left unchanged.'}
 $state=Get-Content -LiteralPath $marker -Raw|ConvertFrom-Json
 if(Test-Path -LiteralPath $dll){
  if((Get-Sha $dll) -eq $state.dll){[IO.File]::Delete($dll)}else{Write-Warning 'winmm.dll was replaced and has been left in place.'}
 }
 if((Test-Path -LiteralPath $ini) -and (Get-Sha $ini) -eq $state.ini){[IO.File]::Delete($ini)}
 [IO.File]::Delete($marker)
 Write-Host 'Removed the filter. An edited winmm.ini and the log are left in place.'
}
