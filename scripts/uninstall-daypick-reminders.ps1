[CmdletBinding()]
param(
    [string]$ProjectRoot = 'C:\dev\DayPick'
)

$ErrorActionPreference = 'Stop'
$TaskName = 'DayPick Reminders'
$ShortcutPath = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\DayPick Reminders.lnk'

$task = Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
if ($null -ne $task) {
    Stop-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
    Write-Host "Задача '$TaskName' удалена из Планировщика заданий."
} else {
    Write-Host "Задача '$TaskName' не найдена."
}

if (Test-Path -LiteralPath $ShortcutPath) {
    Remove-Item -LiteralPath $ShortcutPath -Force
    Write-Host 'Ярлык DayPick Reminders удалён из меню «Пуск».'
}

Write-Host 'База календаря и история отправленных напоминаний не удалялись.'
