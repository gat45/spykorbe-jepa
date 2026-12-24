# Écrit le pack de modèles du Bleu (LLM, Engram, voix fr-FR) à 0xC30000 : 2e moitié de la partition « files »
# (0xA30000, 4 Mo). Ne touche ni NVS, ni appairage, ni bootloader, ni application, ni table des partitions.
#   .\flash-pack.ps1                                 # outils\experts\experts.bin sur COM7
#   .\flash-pack.ps1 -Port COM7 -Bin chemin\experts.bin
param([string]$Port = 'COM7', [string]$Bin = "$PSScriptRoot\..\..\..\outils\experts\experts.bin")
if (-not (Test-Path $Bin)) { throw "pack absent : $Bin (lancer outils\experts\export_experts.py)" }
$n = (Get-Item $Bin).Length
if ($n -gt 2097152) { throw 'pack > 2 Mo (fin de la partition files)' }
$h = [System.IO.File]::ReadAllBytes((Resolve-Path $Bin))[0..7]
if ([System.Text.Encoding]::ASCII.GetString($h) -ne 'BLEUPACK') { throw "$Bin n'est pas un pack BLEUPACK" }
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match "\($Port\)" -and $_.InstanceId -match 'VID_303A&PID_1001&MI_00' }
if (-not $d) { throw "$Port n'est pas une ESP32-S3 en USB natif" }
(Get-FileHash $Bin -Algorithm SHA256).Hash.Substring(0, 16)
py -3.12 -m esptool --chip esp32s3 -p $Port -b 460800 write-flash 0xC30000 $Bin
