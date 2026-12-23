[CmdletBinding()]
param(
    [string]$ProjectRoot = 'C:\dev\DayPick'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = [System.IO.Path]::GetFullPath($ProjectRoot)
$ExecutablePath = Join-Path $ProjectRoot 'build\Debug\daypick_reminder.exe'
$DatabasePath = Join-Path $ProjectRoot 'data\daypick.db'
$TaskName = 'DayPick Reminders'
$ShortcutPath = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\DayPick Reminders.lnk'

if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Leaf)) {
    throw "Не найден $ExecutablePath. Сначала соберите проект в конфигурации Debug."
}
if (-not (Test-Path -LiteralPath $DatabasePath -PathType Leaf)) {
    throw "Не найдена база $DatabasePath. Сначала запустите DayPick backend хотя бы один раз."
}

Write-Host 'Registering the DayPick notification shortcut...'
$shortcutProcess = Start-Process `
    -FilePath $ExecutablePath `
    -ArgumentList @('--install-shortcut', ('"{0}"' -f $DatabasePath)) `
    -WorkingDirectory $ProjectRoot `
    -Wait `
    -PassThru

if ($shortcutProcess.ExitCode -ne 0) {
    throw "Shortcut registration failed. Exit code: $($shortcutProcess.ExitCode)"
}
if (-not (Test-Path -LiteralPath $ShortcutPath -PathType Leaf)) {
    throw "The reminder shortcut process returned success, but the shortcut was not found: $ShortcutPath"
}
Write-Host 'The DayPick notification shortcut was created successfully.'

$currentUser = [System.Security.Principal.WindowsIdentity]::GetCurrent().Name
$action = New-ScheduledTaskAction `
    -Execute $ExecutablePath `
    -Argument ('--run "' + $DatabasePath + '"') `
    -WorkingDirectory $ProjectRoot
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $currentUser
$principal = New-ScheduledTaskPrincipal `
    -UserId $currentUser `
    -LogonType Interactive `
    -RunLevel Limited
$settings = New-ScheduledTaskSettingsSet `
    -StartWhenAvailable `
    -MultipleInstances IgnoreNew `
    -AllowStartIfOnBatteries `
    -DontStopIfGoingOnBatteries `
    -ExecutionTimeLimit ([TimeSpan]::Zero) `
    -RestartCount 3 `
    -RestartInterval (New-TimeSpan -Minutes 5)

Register-ScheduledTask `
    -TaskName $TaskName `
    -Action $action `
    -Trigger $trigger `
    -Principal $principal `
    -Settings $settings `
    -Description 'Фоновые системные напоминания календаря DayPick.' `
    -Force | Out-Null

Start-ScheduledTask -TaskName $TaskName
Start-Sleep -Seconds 2
$task = Get-ScheduledTask -TaskName $TaskName
Write-Host "Задача '$TaskName' зарегистрирована и запущена. Состояние: $($task.State)"
Write-Host "Журнал фонового процесса: $(Join-Path $ProjectRoot 'data\daypick_reminder.log')"
Write-Host 'Фоновый процесс будет запускаться автоматически при следующем входе в Windows.'
