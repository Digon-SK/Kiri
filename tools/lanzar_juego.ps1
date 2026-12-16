# Lanzador del juego (acceso directo del escritorio): siempre abre la version mas reciente.
#  1. Recompila build_post de forma incremental (si no cambio nada tarda unos segundos).
#  2. Copia junto al ejecutable los recursos de assets/ que sean mas nuevos que los suyos.
#  3. Abre el horizonte_game.exe mas reciente de build y build_post, con los argumentos recibidos.
# Si la compilacion falla, avisa y abre la ultima version que compilo bien.
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$GameArgs)

$root = Split-Path -Parent $PSScriptRoot
$Host.UI.RawUI.WindowTitle = 'Kiri - actualizando'
Write-Host 'Actualizando el juego...' -ForegroundColor Cyan

# --- 1. Compilar (Visual Studio + Ninja)
$built = $false
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -property installationPath
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    $bp = Join-Path $root 'build_post'
    # cmake --build ya reconfigura solo si cambia algun CMakeLists; la primera vez hay que configurar
    $cfg = if (Test-Path (Join-Path $bp 'build.ninja')) { '' } else { "cmake -S `"$root`" -B `"$bp`" -G Ninja -DCMAKE_BUILD_TYPE=Release >nul && " }
    $cmd = "`"$vcvars`" >nul && $cfg cmake --build `"$bp`" --parallel"
    $log = & cmd.exe /c $cmd 2>&1
    if ($LASTEXITCODE -eq 0) {
        $built = $true
        $n = ($log | Select-String -Pattern 'Building CXX|Linking CXX').Count
        if ($n -gt 0) { Write-Host "Compilado ($n archivos)." -ForegroundColor Green } else { Write-Host 'Sin cambios en el codigo.' }
    } else {
        Write-Host 'La compilacion ha fallado; se abre la ultima version buena.' -ForegroundColor Yellow
        $log | Select-String -Pattern ' error ' | Select-Object -First 5 | ForEach-Object { Write-Host $_ -ForegroundColor Yellow }
        [Threading.Thread]::Sleep(4000)
    }
}

# --- 3. (antes que 2: hay que saber que carpeta) el ejecutable mas reciente
$exes = @('build', 'build_post') | ForEach-Object { Join-Path $root "$_\bin\horizonte_game.exe" } | Where-Object { Test-Path $_ } |
    ForEach-Object { Get-Item $_ } | Sort-Object LastWriteTime -Descending
if (-not $exes) { Write-Host 'No hay ningun ejecutable compilado.' -ForegroundColor Red; [Threading.Thread]::Sleep(6000); exit 1 }
$exe = $exes[0]
$bin = $exe.DirectoryName

# --- 2. Recursos: assets/ -> bin/assets/ (solo los archivos mas nuevos)
$src = Join-Path $root 'assets'
foreach ($f in Get-ChildItem $src -Recurse -File -Include *.hztex, *.hzmap, *.bin, *.dat) {
    $rel = $f.FullName.Substring($src.Length + 1)
    $dst = Join-Path $bin "assets\$rel"
    if (-not (Test-Path $dst) -or (Get-Item $dst).LastWriteTime -lt $f.LastWriteTime) {
        New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
        Copy-Item $f.FullName $dst -Force
    }
}

Write-Host ("Abriendo la version del {0:dd/MM HH:mm}" -f $exe.LastWriteTime)
if ($GameArgs) { Start-Process -FilePath $exe.FullName -WorkingDirectory $bin -ArgumentList $GameArgs }
else { Start-Process -FilePath $exe.FullName -WorkingDirectory $bin }
