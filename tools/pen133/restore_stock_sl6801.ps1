<#
.SYNOPSIS
Restaura el firmware de fabrica (pen133_2.0.65_backup_2MB.bin) en [0x00E000..0x1FC000)
manteniendo intactos bootloader [0x000000..0x00E000) y NVRAM [0x1FC000..0x200000).
#>
param(
    [switch]$DryRun,
    [switch]$NoBoot,
    [string]$DevicePath = ""
)

$ErrorActionPreference = 'Stop'
$rootDir = Split-Path -Parent $PSScriptRoot
$backup  = Join-Path $rootDir 'pen133_2.0.65_backup_2MB.bin'
$flasher = Join-Path $PSScriptRoot 'flash_sl6801.ps1'

& $flasher `
    -ImagePath $backup `
    -BackupPath $backup `
    -DevicePath $DevicePath `
    -StartOffset 0x00E000 `
    -EndOffset 0x1FC000 `
    -DryRun:$DryRun `
    -NoBoot:$NoBoot
