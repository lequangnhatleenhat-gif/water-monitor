param([int]$DurationSeconds = 45)
$chipSerial = [System.IO.Ports.SerialPort]::new('COM4',115200,[System.IO.Ports.Parity]::None,8,[System.IO.Ports.StopBits]::One)
$chipSerial.DtrEnable=$false
$chipSerial.RtsEnable=$false
$chipSerial.ReadTimeout=500
$serialLog = [System.IO.StreamWriter]::new((Join-Path $PSScriptRoot '../target/serial-test.log'),$true)
try {
  $chipSerial.Open()
  $serialTimer=[System.Diagnostics.Stopwatch]::StartNew()
  while($serialTimer.Elapsed.TotalSeconds -lt $DurationSeconds) {
    try {
      $line=$chipSerial.ReadLine()
      $serialLog.WriteLine($line)
      $serialLog.Flush()
      if($line -match 'WIFI|Wi-Fi|WiFi|WEB|calib|Calib|DA BAT|DA TAT|reset|watchdog|assert|Guru|Error|LOI|Reset|IP:') { Write-Output $line.TrimEnd() }
    } catch [System.TimeoutException] {}
  }
} finally {
  if($chipSerial.IsOpen){$chipSerial.Close()}
  $chipSerial.Dispose()
  $serialLog.Dispose()
}
