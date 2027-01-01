# Icon Composer's release for Windows: builds it, runs the tests, puts what a person needs in a zip and opens it.
#   pwsh Tools/Release.ps1            the zip alone, in the build tree's Package folder
#   pwsh Tools/Release.ps1 -Draft     and a draft release on GitHub with it, which only the repository's owners see until it is published there
# The version is the one of project() in CMakeLists.txt.
param([switch]$Draft, [switch]$SkipTests)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
function Step([scriptblock]$run) { & $run; if ($LASTEXITCODE -ne 0) { throw "failed: $run" } }

$version = [regex]::Match((Get-Content CMakeLists.txt -Raw), 'project\(IconComposer VERSION ([\d.]+)').Groups[1].Value
if ($Draft) {
    if (git status --porcelain) { throw 'the tree has changes that are not committed' }
    git fetch -q origin
    if (-not (git branch -r --contains HEAD)) { throw 'the commit is not on GitHub' }
}
if (-not (Test-Path '../Glassier/Assets/Applications/Icon Composer.app/Contents/Resources/AppIcon.ico')) { throw 'no icon for the program: Icon/MakeIcon.py makes it' }
# Without the place of Apple's files on this computer, which the program fetches as it does anywhere else.
Step { cmake --preset windows -DGLASSIER_ASSETS_HINT= | Out-Null }
try { Step { cmake --build --preset windows-release --target IconComposer IconComposerTests } } finally { cmake --preset windows -U GLASSIER_ASSETS_HINT | Out-Null }
if (-not $SkipTests) { Step { ctest --preset windows-release -R IconComposerTests } }

$build = "$env:LOCALAPPDATA/IconComposerBuild"
$programs = "$env:LOCALAPPDATA/Glassier/Apps"
$name = "IconComposer-$version-windows-x64"
$package = "$build/Package"
$folder = "$package/$name"
if (Test-Path $package) { Remove-Item $package -Recurse -Force }
New-Item -ItemType Directory "$folder/Licenses" | Out-Null

Copy-Item "$programs/IconComposer.exe", "$programs/IconComposer.shard" $folder
# The C++ runtime of the newest Visual Studio: not every Windows has it.
$runtime = Get-ChildItem "$env:ProgramFiles/Microsoft Visual Studio/*/*/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT", "${env:ProgramFiles(x86)}/Microsoft Visual Studio/*/*/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory |
    Sort-Object { [version]$_.Parent.Parent.Name } | Select-Object -Last 1
if (-not $runtime) { throw 'no Visual C++ runtime to pass on' }
foreach ($library in 'msvcp140', 'msvcp140_atomic_wait', 'vcruntime140', 'vcruntime140_1') { Copy-Item "$runtime/$library.dll" $folder }

Copy-Item Dist/Licenses/README.txt "$folder/Licenses"
Copy-Item LICENSE "$folder/Licenses/IconComposer.txt"
$notices = @{ 'FreeType' = 'freetype-src/docs/FTL.TXT'
    'HarfBuzz' = 'harfbuzz-src/COPYING'; 'volk' = 'volk-src/LICENSE.md'; 'VulkanMemoryAllocator' = 'vulkanmemoryallocator-src/LICENSE.txt'; 'LZFSE' = 'lzfse-src/LICENSE' }
foreach ($notice in $notices.GetEnumerator()) { Copy-Item "$build/_deps/$($notice.Value)" "$folder/Licenses/$($notice.Key).txt" }

# Nothing of the person who builds it goes with it.
$bytes = [System.Text.Encoding]::Latin1.GetString([System.IO.File]::ReadAllBytes("$folder/IconComposer.exe"))
if ($bytes.Contains("Users/$env:USERNAME") -or $bytes.Contains("Users\$env:USERNAME") -or $bytes.Contains('Glassier/Assets')) { throw 'IconComposer.exe holds a path of this computer' }

$zip = "$package/$name.zip"
Compress-Archive $folder $zip -CompressionLevel Optimal
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
'{0}  {1:N1} MB  sha256 {2}' -f $zip, ((Get-Item $zip).Length / 1MB), $hash

if ($Draft) {
    $notes = "$package/Notes.md"
    (Get-Content Dist/Notes.md -Raw).Replace('@NAME@', $name).Replace('@SHA256@', $hash) | Set-Content $notes
    Step { gh release create "v$version" $zip --draft --target (git rev-parse HEAD) --title "Icon Composer $version" --notes-file $notes }
}
