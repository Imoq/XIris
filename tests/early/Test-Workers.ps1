#requires -Version 7.0
# Synthetic inputs only. All children use the native session controller, not a game client.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Executable)
$ErrorActionPreference='Stop'
$names='Testalpha','Testbravo','Testcharlie','Testdelta','Testecho','Testfoxtrot','Testgolf','Testhotel','Testindia','Testjuliet','Testkilo','Testlima','Testmike'
$exe=(Resolve-Path -LiteralPath $Executable).Path
$children=[ordered]@{}
try {
    foreach($name in $names) {
        $info=[Diagnostics.ProcessStartInfo]::new($exe)
        $info.ArgumentList.Add($name)
        $info.ArgumentList.Add('--sync')
        $info.UseShellExecute=$false
        $info.CreateNoWindow=$true
        $info.RedirectStandardInput=$true
        $info.RedirectStandardOutput=$true
        $children[$name]=[Diagnostics.Process]::Start($info)
    }
    foreach($name in $names) {
        $ready=$children[$name].StandardOutput.ReadLineAsync()
        if(!$ready.Wait(15000) -or $ready.Result -cne 'READY'){throw "Not ready $name"}
    }
    if(@($children.Values | Where-Object HasExited).Count -ne 0){throw 'Workers left before barrier'}
    foreach($proc in $children.Values){$proc.StandardInput.WriteLine('G');$proc.StandardInput.Close()}
    foreach($name in $names) {
        $proc=$children[$name]
        if(!$proc.WaitForExit(15000) -or $proc.ExitCode -ne 0){throw "Worker failed $name"}
        $line=$proc.StandardOutput.ReadToEnd().Trim()
        if(!$line.StartsWith("PASS $name ")){throw $line}
        Write-Output $line
    }
    Write-Output "PASS $($children.Count) simultaneous Win32 test processes, simulated input and time, no game."
} finally {
    foreach($proc in $children.Values){
        if(!$proc.HasExited){$proc.StandardInput.Close();$null=$proc.WaitForExit(1000)}
        $proc.Dispose()
    }
}
