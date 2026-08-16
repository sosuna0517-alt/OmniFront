param([string]$ProjectDir = "C:\Users\sosun\source\repos\OmniFront")
Set-Location $ProjectDir
Remove-Item -Recurse -Force "x64", "Debug", "Release", ".vs" -ErrorAction SilentlyContinue

$SceneRendererPath = "Sample3DSceneRenderer.cpp"
if (Test-Path $SceneRendererPath) {
    $content = Get-Content $SceneRendererPath -Raw
    if ($content -match '#include\s+"DeviceResources\.cpp"') {
        $content = $content -replace '#include\s+"DeviceResources\.cpp"', '// #include "DeviceResources.cpp"'
        Set-Content -Path $SceneRendererPath -Value $content
    }
}

$MSBuildPath = "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe"
if (!(Test-Path $MSBuildPath)) {
    $MSBuildPath = "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\amd64\MSBuild.exe"
}

$SolutionFile = "OmniFront.slnx"
if (Test-Path $SolutionFile) {
    Write-Host "Building OmniFront Solution (Release | x64)..." -ForegroundColor Cyan
    & $MSBuildPath $SolutionFile /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m /v:minimal
} else {
    Write-Error "Solution file not found."
}

