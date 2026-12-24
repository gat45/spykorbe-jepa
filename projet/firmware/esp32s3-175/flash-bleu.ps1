# Flashe l'application seule (0x20000) sur la 1.75C. Ne touche ni NVS, ni appairage, ni bootloader.
#   .\flash-bleu.ps1                    # sortie\muse-gadget.bin sur COM7
#   .\flash-bleu.ps1 -Port COM7 -Bin chemin\muse-gadget.bin
param([string]$Port = 'COM7', [string]$Bin = "$PSScriptRoot\sortie\muse-gadget.bin")
if (-not (Test-Path $Bin)) { throw "binaire absent : $Bin (lancer compiler.sh)" }
if ((Get-Item $Bin).Length -gt 4194304) { throw 'binaire > 4 Mo (emplacement OTA)' }
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match "\($Port\)" -and $_.InstanceId -match 'VID_303A&PID_1001&MI_00' }
if (-not $d) { throw "$Port n'est pas une ESP32-S3 en USB natif" }
(Get-FileHash $Bin -Algorithm SHA256).Hash.Substring(0, 16)
py -3.12 -m esptool --chip esp32s3 -p $Port -b 460800 write-flash 0x20000 $Bin
