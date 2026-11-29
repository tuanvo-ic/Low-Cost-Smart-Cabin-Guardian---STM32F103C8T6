param(
  [string]$Port = "COM11",
  [int]$Baud = 115200,
  [string]$SaveTo = ""
)

Write-Host "===============================================" -ForegroundColor Cyan
Write-Host "  hethonggiamsat_vxl - UART Terminal (USART1 PA9/PA10)" -ForegroundColor Green
Write-Host "  Port: $Port   Baud: $Baud" -ForegroundColor Green
Write-Host "  Log CSV + dong [EVT]/[TEMP]" -ForegroundColor DarkGray
Write-Host "  Nhan Ctrl+C de thoat" -ForegroundColor DarkGray
Write-Host "===============================================" -ForegroundColor Cyan
Write-Host ""

try {
    $sp = New-Object System.IO.Ports.SerialPort $Port, $Baud, "None", 8, "One"
    $sp.DtrEnable = $false
    $sp.RtsEnable = $false
    $sp.ReadTimeout = 200
    $sp.Open()
    Write-Host "[OK] Da mo $Port @ $Baud baud" -ForegroundColor Yellow
    Write-Host "Dang cho du lieu tu STM32...`n" -ForegroundColor DarkGray

    if ($SaveTo -ne "") {
        Write-Host "[GHI] Luu log vao $SaveTo" -ForegroundColor Yellow
    }

    while ($true) {
        try {
            $line = $sp.ReadLine()
            $ts = (Get-Date).ToString("HH:mm:ss")
            Write-Host "[$ts] $line"
            if ($SaveTo -ne "") {
                Add-Content -Path $SaveTo -Value $line -Encoding UTF8
            }
        } catch [System.TimeoutException] {
            continue
        }
    }
} catch {
    Write-Host ""
    Write-Host "[LOI] Khong mo duoc $Port : $($_.Exception.Message)" -ForegroundColor Red
    Write-Host ""
    Write-Host "Kiem tra:" -ForegroundColor Yellow
    Write-Host "  1. USB-UART da cam chua? (Device Manager > Ports (COM & LPT))"
    Write-Host "  2. Dong COM nay co bi app khac mo khong (PuTTY/Arduino/MobaXterm)?"
    Write-Host "  3. Thu lai dong keo roi cam lai USB-UART"
    Write-Host "  4. Da noi dung TX/RX chua? (USB-UART TX -> PA10, RX -> PA9, GND chung)"
    Read-Host "Nhan Enter de thoat"
}
