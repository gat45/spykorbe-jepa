# Écrit la table des partitions de la 1.75C (0x10000 ; CONFIG_PARTITION_TABLE_OFFSET, 0x8000 garde la table d usine, inutilisée) : la table Muse inchangée + « modeles » (0x1000000, 16 Mo).
# Accepté par l'utilisateur le 23/12/2026. Ne touche ni NVS, ni appairage, ni application, ni bootloader.
# Garde d'abord la table actuelle (sauvegarde privée), et refuse si les 10 premières entrées diffèrent.
param([string]$Port = 'COM7', [string]$Bin = 'H:\memllm\.wsl-tmp\out-dp-shell\partition-table.bin',
      [string]$Sauve = 'H:\memllm\sauvegarde-privee-s3-175-usine')
if (-not (Test-Path $Bin)) { throw "table absente : $Bin" }
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match "\($Port\)" -and $_.InstanceId -match 'VID_303A&PID_1001&MI_00' }
if (-not $d) { throw "$Port n'est pas une ESP32-S3 en USB natif" }
$avant = Join-Path $Sauve ("table-avant-modeles-" + (Get-Date -Format 'yyyyMMdd-HHmmss') + ".bin")
py -3.12 -m esptool --chip esp32s3 -p $Port -b 460800 read-flash 0x10000 0xC00 $avant | Out-Null
if (-not (Test-Path $avant)) { throw "lecture de la table actuelle impossible" }
$a = [IO.File]::ReadAllBytes($avant); $n = [IO.File]::ReadAllBytes($Bin)
for ($i = 0; $i -lt 320; $i++) { if ($a[$i] -ne $n[$i]) { throw "les 10 premières entrées diffèrent (octet $i) : rien écrit" } }
"table actuelle gardée : $avant"
py -3.12 -m esptool --chip esp32s3 -p $Port -b 460800 write-flash 0x10000 $Bin
