# Dot-sourced by ue.ps1 for editor play/tests. The packaged launcher runs this
# script directly, next to the game. Only the launched process gets the key.
function Start-TowerGPT {
    param(
        [Parameter(Mandatory)][string]$Executable,
        [string[]]$ArgumentList = @(),
        [switch]$Hidden
    )
    if (!(Test-Path -LiteralPath $Executable -PathType Leaf)) { throw "Missing game executable: $Executable" }
    $keyFile = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'ProjectSande\Private\OpenAI_API_Key.txt'
    if (!(Test-Path -LiteralPath $keyFile -PathType Leaf)) { throw "Missing key file: $keyFile" }
    $key = [IO.File]::ReadAllText($keyFile).Trim()
    if ($key -cnotmatch '^sk-[A-Za-z0-9_-]+$') { throw "Save only your OpenAI API key on one line in $keyFile" }

    $start = [Diagnostics.ProcessStartInfo]::new($Executable, (($ArgumentList + '-TowerGPT') -join ' '))
    $start.UseShellExecute = $false
    if ($Hidden) {
        $start.CreateNoWindow = $true
        $start.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    }
    $start.EnvironmentVariables['OPENAI_API_KEY'] = $key
    try {
        [Diagnostics.Process]::Start($start)
    } finally {
        # Do not retain the credential on the process handle returned to tests.
        [void]$start.EnvironmentVariables.Remove('OPENAI_API_KEY')
    }
}

if ($MyInvocation.InvocationName -ne '.') {
    $ErrorActionPreference = 'Stop'
    [void](Start-TowerGPT -Executable (Join-Path $PSScriptRoot 'ProjectSande.exe'))
}
