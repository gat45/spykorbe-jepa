# Écrit le pack de la partition « modeles » (0x1000000, 16 Mo, 1.75C) : voix enregistrée, écoute.
# Fabriqué par outils/voix/fabrique_voix.py. Ne touche ni NVS, ni appairage, ni application, ni l'autre pack.
param([string]$Port = 'COM7', [string]$Bin = 'H:\memllm\.wsl-tmp\out-dp-shell\modeles-pack.bin')
if (-not (Test-Path $Bin)) { throw "pack absent : $Bin" }
if ((Get-Item $Bin).Length -gt 15728640) { throw 'pack > 15 Mo : les gabarits d''écoute sont dans le dernier Mo de modeles (0xF00000)' }
$t = [IO.File]::ReadAllBytes($Bin)[0..7]; if ([Text.Encoding]::ASCII.GetString($t) -ne 'BLEUPACK') { throw "pas un BLEUPACK" }
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match "\($Port\)" -and $_.InstanceId -match 'VID_303A&PID_1001&MI_00' }
if (-not $d) { throw "$Port n'est pas une ESP32-S3 en USB natif" }
(Get-FileHash $Bin -Algorithm SHA256).Hash.Substring(0, 16)
py -3.12 -m esptool --chip esp32s3 -p $Port -b 921600 write-flash 0x1000000 $Bin
