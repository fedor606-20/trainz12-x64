param(
    [string]$Dir = 'D:\universal modder\trainz12-x64\testdir-clean',
    [string]$Build = 'D:\universal modder\trainz12-x64\build32\Release'
)
$ErrorActionPreference = 'Continue'
Copy-Item "$Build\diff_rs_*.exe" "$Dir\" -Force
Copy-Item "$Build\RenderSystem_7c.dll" "$Dir\RenderSystem_7c.dll" -Force
Copy-Item "$Build\KernelStandard_7c.dll" "$Dir\KernelStandard_7c.dll" -Force
$jobs = @(
    @{ name = 'diff_rs_u7';  rounds = 500 },
    @{ name = 'diff_rs_u6d'; rounds = 200 },
    @{ name = 'diff_rs_u6c2'; rounds = 200 },
    @{ name = 'diff_rs_u6c'; rounds = 200 },
    @{ name = 'diff_rs_u6b'; rounds = 200 },
    @{ name = 'diff_rs_u8';  rounds = 0 },
    @{ name = 'diff_rs_u9';  rounds = 0 }
)
foreach ($j in $jobs) {
    $args = @('.')
    if ($j.rounds -gt 0) { $args += "$($j.rounds)" }
    $log = Join-Path $env:TEMP ("rsrun_{0}.log" -f $j.name)
    $p = Start-Process -FilePath (Join-Path $Dir ($j.name + '.exe')) -ArgumentList $args -WorkingDirectory $Dir -NoNewWindow -Wait -PassThru -RedirectStandardOutput $log -RedirectStandardError ($log + '.err')
    $text = @()
    if (Test-Path $log) { $text += Get-Content $log }
    if (Test-Path ($log + '.err')) { $text += Get-Content ($log + '.err') }
    $last = ($text | Where-Object { $_ -match 'checks' } | Select-Object -Last 1)
    if (-not $last) { $last = ($text | Select-Object -Last 1) }
    if (($p.ExitCode -ne 0) -or ($last -notmatch '0 mismatches')) {
        Write-Output ("FAIL {0} (exit {1}): {2}" -f $j.name, $p.ExitCode, $last)
    } else {
        Write-Output ("ok   {0}: {1}" -f $j.name, $last)
    }
}
