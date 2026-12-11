# Zirwos Indicate - local setup over USB (run on your home PC, never on the work PC)
#
#   Right-click > Run with PowerShell, or:  powershell -ExecutionPolicy Bypass -File .\indicate-setup.ps1   (add -Port COM5 to pick the port)
#
# 1. Wi-Fi: asks for your network name and password here on your PC and sends them straight to the
#    Indicate over USB. Nothing is saved on the PC or sent anywhere else.
# 2. Relay: reads relay/SECRETS-do-not-share.json (copy SECRETS.example.json and fill it in) and sends the relay address,
#    device id, DEVICE key and INGEST key to the Indicate (firmware 1.2+). The ingest key is only
#    shown on the Indicate's Secrets screen behind your PIN; the board never sends it back.
#
# Close Arduino IDE's Serial Monitor first (only one program can hold the port).

param([string]$Port = "", [switch]$WifiOnly, [switch]$RelayOnly)

function Send-Line($sp, $obj) {
  $line = ($obj | ConvertTo-Json -Compress -Depth 5)
  $sp.WriteLine($line)
  Start-Sleep -Milliseconds 600
  $out = $sp.ReadExisting()
  return $out
}

if (-not $Port) {
  # No -Port given: use the only serial port if there is one, otherwise ask.
  $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)
  if ($ports.Count -eq 1) { $Port = $ports[0]; Write-Host "Using $Port" }
  elseif ($ports.Count -eq 0) { Write-Host "No serial port found. Plug the Indicate in with a USB data cable and try again." -ForegroundColor Red; exit 1 }
  else { $Port = Read-Host ("Which port is the Indicate? (" + ($ports -join ", ") + ")") }
}

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200, None, 8, One
$sp.NewLine = "`n"; $sp.ReadTimeout = 2000; $sp.DtrEnable = $true; $sp.RtsEnable = $false
try { $sp.Open() } catch { Write-Host "Could not open $Port. Is the Indicate plugged in and the Serial Monitor closed?" -ForegroundColor Red; exit 1 }
Start-Sleep -Seconds 2
$null = $sp.ReadExisting()

if (-not $RelayOnly) {
  $ssid = Read-Host "Wi-Fi network name (2.4 GHz)"
  $sec = Read-Host "Wi-Fi password" -AsSecureString
  $pass = [Runtime.InteropServices.Marshal]::PtrToStringAuto([Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec))
  $null = Send-Line $sp @{ wifi = @{ ssid = $ssid; pass = $pass } }
  $pass = $null
  Write-Host "Wi-Fi sent. Waiting for it to connect..."
  Start-Sleep -Seconds 8
}

if (-not $WifiOnly) {
  $f = Join-Path $PSScriptRoot "..\..\relay\SECRETS-do-not-share.json"
  if (Test-Path $f) {
    $s = Get-Content $f -Raw | ConvertFrom-Json
    # ingest_key goes to the Indicate only so its PIN-protected Secrets screen can show it; it is never printed here.
    $null = Send-Line $sp @{ relay = @{ url = $s.relay_url; id = $s.device_id; key = $s.device_key; ingest = $s.ingest_key } }
    Write-Host "Relay settings sent (address, device key, ingest key for the Secrets screen)."
  } else { Write-Host "No relay\SECRETS-do-not-share.json found; skipped relay settings. (You can also do this step in the setup web app.)" -ForegroundColor Yellow }
}

Start-Sleep -Seconds 4
$null = $sp.ReadExisting()
$sp.WriteLine('{"get":"relay"}'); Start-Sleep -Milliseconds 800
$r = $sp.ReadExisting()
$sp.Close()
$hit = ($r -split "`n") | Where-Object { $_ -match '"relay"' } | Select-Object -Last 1
if ($hit) {
  $o = $hit | ConvertFrom-Json
  Write-Host ""
  Write-Host ("Wi-Fi connected : " + $o.relay.wifi)
  Write-Host ("Relay           : " + $o.relay.url + "  (device " + $o.relay.id + ")")
  Write-Host ("Last relay reply: HTTP " + $o.relay.last_code + ", " + $o.relay.last_ok_s_ago + " s ago")
  if (-not $o.relay.wifi) { Write-Host "Not on Wi-Fi yet. Check the name/password (2.4 GHz only) and run again with -WifiOnly." -ForegroundColor Yellow }
} else { Write-Host "No answer from the Indicate. Is firmware 1.1 flashed?" -ForegroundColor Yellow }
