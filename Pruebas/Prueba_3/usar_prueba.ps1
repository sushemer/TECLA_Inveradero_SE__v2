param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('c3', 'devkit')]
    [string]$Target,

    [ValidateSet('menuconfig', 'build')]
    [string]$Accion = 'menuconfig'
)

$ErrorActionPreference = 'Stop'
$idfPath = 'C:\esp\v5.5.2\esp-idf'
$toolsPath = 'C:\Espressif'
$pythonEnv = 'C:\Espressif\tools\python\v5.5.2\venv'
$python = Join-Path $pythonEnv 'Scripts\python.exe'
$idfPy = Join-Path $idfPath 'tools\idf.py'
$projectPath = $PSScriptRoot
$tempRoot = Join-Path $env:TEMP "tecla-prueba3-$Target"
$sdkconfigPath = Join-Path $tempRoot 'sdkconfig'
$buildPath = Join-Path $tempRoot 'build'

if (!(Test-Path $idfPy) -or !(Test-Path $python)) {
    throw "No encuentro ESP-IDF 5.5.2 o su Python existente. Revisa: $idfPath y $pythonEnv"
}

$idfTarget = if ($Target -eq 'c3') { 'esp32c3' } else { 'esp32' }
$toolchainPaths = @(
    'C:\Espressif\tools\riscv32-esp-elf\esp-14.2.0_20251107\riscv32-esp-elf\bin',
    'C:\Espressif\tools\xtensa-esp-elf\esp-14.2.0_20251107\xtensa-esp-elf\bin',
    'C:\Espressif\tools\cmake\3.30.2\bin',
    'C:\Espressif\tools\ninja\1.12.1'
)
foreach ($path in $toolchainPaths) {
    if (!(Test-Path $path)) { throw "Falta una herramienta ya instalada: $path" }
}

$savedEnvironment = @{}
foreach ($name in @('IDF_PATH', 'IDF_TOOLS_PATH', 'IDF_PYTHON_ENV_PATH', 'IDF_PYTHON_CHECK_CONSTRAINTS', 'IDF_TARGET', 'PATH')) {
    $savedEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}

try {
    $env:IDF_PATH = $idfPath
    $env:IDF_TOOLS_PATH = $toolsPath
    $env:IDF_PYTHON_ENV_PATH = $pythonEnv
    # La instalación local no contiene espidf.constraints.v5.5.txt. Se usa el
    # Python que ya compila el proyecto, sin instalar ni actualizar paquetes.
    $env:IDF_PYTHON_CHECK_CONSTRAINTS = '0'
    $env:PATH = (($toolchainPaths + (Join-Path $pythonEnv 'Scripts') + $savedEnvironment['PATH']) -join ';')

    New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null
    $firstConfig = !(Test-Path $sdkconfigPath)
    if ($firstConfig) {
        $repoSdkconfig = Join-Path $projectPath 'sdkconfig'
        if (Test-Path $repoSdkconfig) {
            Copy-Item -LiteralPath $repoSdkconfig -Destination $sdkconfigPath
        } else {
            New-Item -ItemType File -Path $sdkconfigPath | Out-Null
        }
        if ($Target -eq 'c3') {
            # The attached boot log identified 4 MiB on this C3 board.
            $configText = [IO.File]::ReadAllText($sdkconfigPath)
            $configText = $configText.Replace('CONFIG_ESPTOOLPY_FLASHSIZE_2MB=y', '# CONFIG_ESPTOOLPY_FLASHSIZE_2MB is not set')
            $configText = $configText.Replace('# CONFIG_ESPTOOLPY_FLASHSIZE_4MB is not set', 'CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y')
            $configText = $configText.Replace('CONFIG_ESPTOOLPY_FLASHSIZE="2MB"', 'CONFIG_ESPTOOLPY_FLASHSIZE="4MB"')
            [IO.File]::WriteAllText($sdkconfigPath, $configText, [Text.UTF8Encoding]::new($false))
        }
    }

    $configuredTarget = $null
    if (Test-Path $sdkconfigPath) {
        $targetLine = Select-String -LiteralPath $sdkconfigPath -Pattern '^CONFIG_IDF_TARGET="?(esp32c3|esp32)"?$' | Select-Object -Last 1
        if ($targetLine) { $configuredTarget = $targetLine.Matches[0].Groups[1].Value }
    }
    if ($configuredTarget -ne $idfTarget) {
        if (!$firstConfig) {
            throw "El sdkconfig temporal de '$Target' indica '$configuredTarget'. Se conserva sin cambios; revisa $sdkconfigPath antes de continuar."
        }
        Remove-Item Env:IDF_TARGET -ErrorAction SilentlyContinue
        $sdkconfigDefine = 'SDKCONFIG=' + $sdkconfigPath
        & $python $idfPy -C $projectPath -B $buildPath -D $sdkconfigDefine set-target $idfTarget
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    $sdkconfigDefine = 'SDKCONFIG=' + $sdkconfigPath
    & $python $idfPy -C $projectPath -B $buildPath -D $sdkconfigDefine $Accion
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    if ($Accion -eq 'build') {
        Write-Host "Build listo. Binario: $(Join-Path $buildPath 'pruebas_consumo_esp32.bin')"
        Write-Host 'No se flasheó ninguna placa.'
    }
} finally {
    foreach ($name in $savedEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $savedEnvironment[$name], 'Process')
    }
}
