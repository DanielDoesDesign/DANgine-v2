param([switch]$Hide, [switch]$Show, [int]$WaitSeconds = 0)
# Hides or shows the project's Blockbench windows (Win32 ShowWindow on every top-level window of
# the Blockbench processes started with tools/blockbench/userdata). Hidden, it keeps running and
# answers its DevTools/MCP ports: builds happen silently. -WaitSeconds: wait for a window first.
Add-Type -Namespace BB -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int cmd);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);
[DllImport("user32.dll")] public static extern int GetWindowTextLength(System.IntPtr h);
public delegate bool EnumProc(System.IntPtr h, System.IntPtr p);
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, System.IntPtr p);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr h, out uint pid);
'@
function Get-BlockbenchWindows {
    $pids = @(Get-CimInstance Win32_Process -Filter "name='Blockbench.exe'" |
        Where-Object { $_.CommandLine -like '*blockbench?userdata*' } | ForEach-Object { [uint32]$_.ProcessId })
    $found = New-Object System.Collections.Generic.List[System.IntPtr]
    [BB.Win]::EnumWindows({ param($h, $p)
        $id = [uint32]0; [void][BB.Win]::GetWindowThreadProcessId($h, [ref]$id)
        if ($pids -contains $id -and [BB.Win]::GetWindowTextLength($h) -gt 0) { $found.Add($h) }
        return $true }, [System.IntPtr]::Zero) | Out-Null
    return $found
}
$deadline = (Get-Date).AddSeconds($WaitSeconds)
do {
    $windows = Get-BlockbenchWindows
    if ($Hide) { $windows = @($windows | Where-Object { [BB.Win]::IsWindowVisible($_) }) }
    if ($windows.Count -gt 0 -or (Get-Date) -ge $deadline) { break }
    Start-Sleep -Milliseconds 50
} while ($true)
foreach ($h in $windows) { [void][BB.Win]::ShowWindow($h, $(if ($Hide) { 0 } else { 5 })) }
Write-Host "$(if ($Hide) { 'hid' } else { 'showed' }) $($windows.Count) Blockbench window(s)"
