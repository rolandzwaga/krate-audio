<#
.SYNOPSIS
    Runs clang-tidy on the Krate Audio codebase.

.DESCRIPTION
    This script runs clang-tidy static analysis on the project source files.
    It uses the .clang-tidy configuration file in the project root.

    If compile_commands.json is available, it will be used for accurate flags.
    Otherwise, explicit include paths are used as a fallback.

    Files are analyzed in parallel by default for faster execution.

.PARAMETER BuildDir
    Path to the CMake build directory containing compile_commands.json.
    Default: build/windows-x64-release

.PARAMETER Fix
    Apply suggested fixes automatically. Use with caution and review changes.
    Forces sequential execution (-Jobs 1) to avoid concurrent edit conflicts.

.PARAMETER Target
    Limit analysis to a specific target:
      'dsp'       - DSP library headers + tests
      'dsp-tests' - DSP test files only
      'shared'    - Shared plugin infrastructure (plugins/shared src + tests)
      'iterum'    - Iterum plugin source
      'disrumpo'  - Disrumpo plugin source
      'ruinae'    - Ruinae plugin source
      'innexus'   - Innexus plugin source
      'generators' - the factory-preset generators (the .cpp files directly in tools/); part of 'all'
      'membrum-fit' - tools/membrum-fit offline fitter (src + tests); not part of 'all'
      'krate-demo' - Krate Demo fixture plugin (apps/krate-demo/fixture-plugin src + tests) and demo host
                     (apps/krate-demo/host src + tests); part of 'all'.
                     Windows only, so run-clang-tidy.sh has no such target. Its TUs exist only in a
                     KRATE_PRESENTATION_API=ON compile database (specs/krate-demo-phase3 PD15)
      'all'       - Everything
    Default: all

.PARAMETER Quiet
    Suppress progress output, only show warnings and errors.

.PARAMETER Jobs
    Number of parallel clang-tidy processes. Default: number of logical processors.
    Set to 1 for sequential execution.

.PARAMETER Full
    Analyze EVERY file of the target. Without it (the default) only what changed is analyzed:
    the changed .cpp files, and for each changed header one translation unit that includes it
    (tools/tidy-changed-files.js). A full sweep is for audits and setup checks; an agent command
    with -Full is blocked unless it carries a "# tidy-full-ok: <reason>" comment
    (tools/hooks/guard-tidy-scope.js), and workflow text is linted for it (tools/lint-tidy-scope.js).

.PARAMETER Base
    Git ref the changed set is measured from (default HEAD: staged + unstaged + untracked).
    Use -Base main to cover everything a branch changed. Ignored with -Full.

.PARAMETER FileTimeoutSec
    Wall-clock ceiling per translation unit. A clang-tidy process still running
    after this many seconds is killed, reported by file name as an error, and the
    sweep continues (2026-10-13: one TU hung for 15 h and stalled the whole dsp
    sweep with an empty log). Default: 600. 0 disables the ceiling.

.EXAMPLE
    .\tools\run-clang-tidy.ps1 -Target ruinae -BuildDir build/windows-ninja -Jobs 4
    # Analyze what changed in Ruinae since HEAD (the default)

.EXAMPLE
    .\tools\run-clang-tidy.ps1 -Full   # tidy-full-ok: setup check after an LLVM upgrade
    # Run clang-tidy on all source files

.EXAMPLE
    .\tools\run-clang-tidy.ps1 -Target dsp-tests -Jobs 8
    # Run on DSP tests with 8 parallel jobs

.EXAMPLE
    .\tools\run-clang-tidy.ps1 -Target dsp -Fix
    # Run on DSP library and apply fixes (sequential)

.EXAMPLE
    .\tools\run-clang-tidy.ps1 -BuildDir build/windows-x64-debug -Quiet
    # Use debug build and suppress progress output
#>

param(
    [string]$BuildDir = "build/windows-x64-release",
    [switch]$Fix,
    [ValidateSet("all", "dsp", "dsp-lib", "dsp-tests", "shared", "iterum", "disrumpo", "ruinae", "innexus", "gradus", "membrum", "seraphis", "vorago", "profundum", "generators", "membrum-fit", "krate-demo")]
    [string]$Target = "all",
    [switch]$Quiet,
    [int]$Jobs = 0,
    [switch]$Full,
    [string]$Base = "HEAD",
    [int]$FileTimeoutSec = 600
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $ProjectRoot

# Colors for output
function Write-Info { param([string]$Message) Write-Host "[INFO] $Message" -ForegroundColor Cyan }
function Write-Success { param([string]$Message) Write-Host "[OK] $Message" -ForegroundColor Green }
function Write-Warn { param([string]$Message) Write-Host "[WARN] $Message" -ForegroundColor Yellow }
function Write-Err { param([string]$Message) Write-Host "[ERROR] $Message" -ForegroundColor Red }

# Find clang-tidy
$ClangTidyPath = $null
$ClangTidy = Get-Command clang-tidy -ErrorAction SilentlyContinue
if ($ClangTidy) {
    $ClangTidyPath = $ClangTidy.Source
} else {
    # Try common installation paths
    $PossiblePaths = @(
        "C:\Program Files\LLVM\bin\clang-tidy.exe",
        "C:\Program Files (x86)\LLVM\bin\clang-tidy.exe",
        "$env:LOCALAPPDATA\Programs\LLVM\bin\clang-tidy.exe"
    )
    foreach ($Path in $PossiblePaths) {
        if (Test-Path $Path) {
            $ClangTidyPath = $Path
            break
        }
    }
}

if (-not $ClangTidyPath) {
    Write-Err "clang-tidy not found. Please install LLVM/Clang tools."
    Write-Info "Install with: winget install LLVM.LLVM"
    Write-Info "Or download from: https://releases.llvm.org/"
    exit 1
}

if (-not $Quiet) {
    Write-Info "Using clang-tidy: $ClangTidyPath"
}

# Determine parallel job count
if ($Jobs -le 0) {
    $Jobs = [Environment]::ProcessorCount
}

# Force sequential when fixing to avoid concurrent file edits
if ($Fix -and $Jobs -gt 1) {
    Write-Warn "Fix mode: forcing sequential execution (-Jobs 1) to avoid conflicts"
    $Jobs = 1
}

if (-not $Quiet) {
    Write-Info "Parallel jobs: $Jobs"
}

# Check if compile_commands.json exists
$CompileCommands = Join-Path $BuildDir "compile_commands.json"
$UseCompileCommands = Test-Path $CompileCommands

if ($UseCompileCommands) {
    if (-not $Quiet) {
        Write-Info "Using compile_commands.json from: $BuildDir"
    }
    # A test precompiled header (KRATE_TEST_PCH, ON by default) is an MSVC .pch that clang-tidy cannot read. Every
    # krate_test_pch() target is a *_tests target; VSTGUI's own cmake_pch is not matched.
    if (Select-String -Path $CompileCommands -Pattern '_tests\.dir[\\/][^" ]*cmake_pch' -Quiet) {
        Write-Err "$BuildDir was configured with precompiled test headers, which clang-tidy cannot read."
        Write-Err "Reconfigure it with -DKRATE_TEST_PCH=OFF (the windows-ninja preset does)."
        exit 1
    }
    # A unity build (KRATE_TEST_UNITY, ON by default) lists batch files, not the test files clang-tidy must analyse.
    if (Select-String -Path $CompileCommands -Pattern '_tests\.dir[\\/][^" ]*unity_[0-9]+_cxx' -Quiet) {
        Write-Err "$BuildDir was configured with unity test builds; its compile database names batch files, not test files."
        Write-Err "Reconfigure it with -DKRATE_TEST_UNITY=OFF (the windows-ninja preset does)."
        exit 1
    }
} else {
    if (-not $Quiet) {
        Write-Warn "compile_commands.json not found. Using fallback include paths."
        Write-Info "For best results, configure with Ninja: cmake -G Ninja -B build/ninja ."
    }
}

# Determine source directories based on target
# $SourceDirs     - searched recursively for .cpp files
# $RootSourceDirs - searched non-recursively (e.g. dsp/ root for lint stub)
$SourceDirs = @()
$RootSourceDirs = @()
$IncludeDirs = @()

switch ($Target) {
    "dsp" {
        $SourceDirs += "dsp/include"
        $SourceDirs += "dsp/tests"
        $RootSourceDirs += "dsp"
        $IncludeDirs += "dsp/include"
    }
    "dsp-lib" {
        $SourceDirs += "dsp/include"
        $RootSourceDirs += "dsp"
        $IncludeDirs += "dsp/include"
    }
    "dsp-tests" {
        $SourceDirs += "dsp/tests"
        $IncludeDirs += "dsp/include"
    }
    "shared" {
        # src and tests, matching run-clang-tidy.sh's `shared)` case (same reason as the Seraphis case below: both
        # scripts must analyze one file set). The root CLAUDE.md lists this target; until 2026-10-28 only the .sh had it.
        $SourceDirs += "plugins/shared/src"
        $SourceDirs += "plugins/shared/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/shared/src"
        $IncludeDirs += "plugins/shared/tests"
        $IncludeDirs += "tests"
        $IncludeDirs += "extern/vst3sdk"
    }
    "iterum" {
        $SourceDirs += "plugins/iterum/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/iterum/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "disrumpo" {
        $SourceDirs += "plugins/disrumpo/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/disrumpo/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "ruinae" {
        $SourceDirs += "plugins/ruinae/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/ruinae/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "innexus" {
        $SourceDirs += "plugins/innexus/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/innexus/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "gradus" {
        $SourceDirs += "plugins/gradus/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/gradus/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "membrum" {
        $SourceDirs += "plugins/membrum/src"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/membrum/src"
        $IncludeDirs += "extern/vst3sdk"
    }
    "seraphis" {
        # The tests tree is listed so this target matches run-clang-tidy.sh's
        # `seraphis)` case (tools/run-clang-tidy.sh:151-152), which has always
        # been ("plugins/seraphis/src" "plugins/seraphis/tests"). Without it the
        # two scripts analyze different file sets and a clean .ps1 run says
        # nothing about the Linux/macOS pre-commit lint - Seraphis spec
        # seraphis-phase10-effects SC-015 requires BOTH clean.
        $SourceDirs += "plugins/seraphis/src"
        $SourceDirs += "plugins/seraphis/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/seraphis/src"
        $IncludeDirs += "plugins/seraphis/tests"
        $IncludeDirs += "tests"
        $IncludeDirs += "extern/vst3sdk"
    }
    "vorago" {
        # src and tests, matching run-clang-tidy.sh's `vorago)` case (same
        # reason as the Seraphis case above: both scripts must analyze one file set).
        $SourceDirs += "plugins/vorago/src"
        $SourceDirs += "plugins/vorago/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/vorago/src"
        $IncludeDirs += "plugins/vorago/tests"
        $IncludeDirs += "tests"
        $IncludeDirs += "extern/vst3sdk"
    }
    "profundum" {
        # src and tests, matching run-clang-tidy.sh's `profundum)` case (same
        # reason as the Seraphis case above: both scripts must analyze one file set).
        $SourceDirs += "plugins/profundum/src"
        $SourceDirs += "plugins/profundum/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/profundum/src"
        $IncludeDirs += "plugins/profundum/tests"
        $IncludeDirs += "tests"
        $IncludeDirs += "extern/vst3sdk"
    }
    "membrum-fit" {
        # src and tests, matching run-clang-tidy.sh's `membrum-fit)` case. Tests include "src/...", the sources
        # include Membrum's "dsp/..." headers; Eigen, CLI11 and nlohmann_json come only from compile_commands.json.
        $SourceDirs += "tools/membrum-fit/src"
        $SourceDirs += "tools/membrum-fit/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "tools/membrum-fit"
        $IncludeDirs += "tools/membrum-fit/src"
        $IncludeDirs += "plugins/membrum/src"
        $IncludeDirs += "extern/dr_libs"
    }
    "generators" {
        # The factory-preset generators (tools/*_preset_generator.cpp, tools/preset_generator.cpp): the files directly
        # in tools/, matching run-clang-tidy.sh's `generators)` case. Part of 'all'.
        $RootSourceDirs += "tools"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/shared/src"
        $IncludeDirs += "tools"
        $IncludeDirs += "extern/vst3sdk"
    }
    "krate-demo" {
        # The Krate Demo fixture plugin, src and tests (specs/krate-demo-phase3 FR-082). Krate Demo is Windows only
        # (user ruling 2026-12-15), so run-clang-tidy.sh deliberately has no such case. Part of 'all'.
        $SourceDirs += "apps/krate-demo/fixture-plugin/src"
        $SourceDirs += "apps/krate-demo/fixture-plugin/tests"
        $SourceDirs += "apps/krate-demo/host/src"       # the demo host (specs/krate-demo-phase5 FR-133)
        $SourceDirs += "apps/krate-demo/host/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/shared/src"
        $IncludeDirs += "apps/krate-demo/fixture-plugin/src"
        $IncludeDirs += "apps/krate-demo/fixture-plugin/tests"
        $IncludeDirs += "apps/krate-demo/host/src"
        $IncludeDirs += "apps/krate-demo/host/tests"
        $IncludeDirs += "extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source"
        $IncludeDirs += "tests"
        $IncludeDirs += "tests/test_helpers"
        $IncludeDirs += "extern/vst3sdk"
    }
    "all" {
        $SourceDirs += "dsp/include"
        $SourceDirs += "dsp/tests"
        $RootSourceDirs += "dsp"
        $RootSourceDirs += "tools"            # the preset generators, as the `generators` target
        $SourceDirs += "plugins/shared/src"   # run-clang-tidy.sh's `all` covers it too
        $SourceDirs += "plugins/iterum/src"
        $SourceDirs += "plugins/disrumpo/src"
        $SourceDirs += "plugins/ruinae/src"
        $SourceDirs += "plugins/innexus/src"
        $SourceDirs += "plugins/gradus/src"
        $SourceDirs += "plugins/membrum/src"
        $SourceDirs += "plugins/seraphis/src"
        $SourceDirs += "plugins/vorago/src"
        $SourceDirs += "plugins/vorago/tests"
        $SourceDirs += "plugins/profundum/src"
        $SourceDirs += "plugins/profundum/tests"
        $SourceDirs += "apps/krate-demo/fixture-plugin/src"     # the krate-demo target
        $SourceDirs += "apps/krate-demo/fixture-plugin/tests"
        $SourceDirs += "apps/krate-demo/host/src"
        $SourceDirs += "apps/krate-demo/host/tests"
        $IncludeDirs += "dsp/include"
        $IncludeDirs += "plugins/shared/src"
        $IncludeDirs += "plugins/iterum/src"
        $IncludeDirs += "plugins/disrumpo/src"
        $IncludeDirs += "plugins/ruinae/src"
        $IncludeDirs += "plugins/innexus/src"
        $IncludeDirs += "plugins/gradus/src"
        $IncludeDirs += "plugins/membrum/src"
        $IncludeDirs += "plugins/seraphis/src"
        $IncludeDirs += "plugins/vorago/src"
        $IncludeDirs += "plugins/vorago/tests"
        $IncludeDirs += "plugins/profundum/src"
        $IncludeDirs += "plugins/profundum/tests"
        $IncludeDirs += "apps/krate-demo/fixture-plugin/src"
        $IncludeDirs += "apps/krate-demo/fixture-plugin/tests"
        $IncludeDirs += "apps/krate-demo/host/src"
        $IncludeDirs += "apps/krate-demo/host/tests"
        $IncludeDirs += "extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source"
        $IncludeDirs += "tests"
        $IncludeDirs += "tests/test_helpers"
        $IncludeDirs += "extern/vst3sdk"
    }
}

# Find all source files (only .cpp files for analysis, headers are checked via includes)
# The exclusion matches whole directory segments (/extern/, /build/, /vst3sdk/), not
# substrings: a plain "build" once silently skipped ecosystem_frame_builder_test.cpp.
$SourceFiles = @()

# Recursive search in subdirectories
foreach ($Dir in $SourceDirs) {
    $FullPath = Join-Path $ProjectRoot $Dir
    if (Test-Path $FullPath) {
        $Files = Get-ChildItem -Path $FullPath -Recurse -Include "*.cpp" |
            Where-Object { $_.FullName -notmatch "[\/](extern|build|vst3sdk)[\/]" }
        $SourceFiles += $Files
    }
}

# Non-recursive search in root directories (e.g. dsp/ for lint_all_headers.cpp)
foreach ($Dir in $RootSourceDirs) {
    $FullPath = Join-Path $ProjectRoot $Dir
    if (Test-Path $FullPath) {
        $Files = Get-ChildItem -Path $FullPath -Filter "*.cpp" |
            Where-Object { $_.FullName -notmatch "[\/](extern|build|vst3sdk)[\/]" }
        $SourceFiles += $Files
    }
}

# A TU the build does not compile on this platform (e.g. the Linux-only test_libcurl_fetch.cpp) has no
# compile_commands.json entry; clang-tidy would guess its flags and report a missing include as an error.
if ($UseCompileCommands) {
    $Compiled = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($Entry in (Get-Content -Raw $CompileCommands | ConvertFrom-Json)) {
        $Path = if ([System.IO.Path]::IsPathRooted($Entry.file)) { $Entry.file } else { Join-Path $Entry.directory $Entry.file }
        [void]$Compiled.Add([System.IO.Path]::GetFullPath($Path))
    }
    $NotCompiled = @($SourceFiles | Where-Object { -not $Compiled.Contains($_.FullName) })
    if ($NotCompiled.Count -gt 0) {
        if (-not $Quiet) {
            foreach ($File in $NotCompiled) {
                Write-Info "Skipping (not in compile_commands.json on this platform): $($File.FullName.Replace($ProjectRoot + '\', ''))"
            }
        }
        $SourceFiles = @($SourceFiles | Where-Object { $Compiled.Contains($_.FullName) })
    }
}

# Default: only what changed (tools/tidy-changed-files.js picks the changed .cpp files and one includer per
# changed header, within this target's directories). -Full analyzes everything.
if (-not $Full) {
    $Roots = @($SourceDirs) + @($RootSourceDirs | ForEach-Object { "$_!" })
    $NodeArgs = @("tools/tidy-changed-files.js", "--roots", ($Roots -join ","), "--base", $Base)
    if ($UseCompileCommands) { $NodeArgs += @("--compile-db", $CompileCommands) }
    $Selected = @(& node @NodeArgs)
    if ($LASTEXITCODE -ne 0) {
        Write-Err "tools/tidy-changed-files.js failed (exit $LASTEXITCODE)"
        exit 1
    }
    $Wanted = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($Rel in $Selected) {
        if ($Rel) { [void]$Wanted.Add([System.IO.Path]::GetFullPath((Join-Path $ProjectRoot $Rel))) }
    }
    $SourceFiles = @($SourceFiles | Where-Object { $Wanted.Contains($_.FullName) })
    if ($SourceFiles.Count -eq 0) {
        Write-Success "Nothing changed in target '$Target' since $($Base): 0 files to analyze (use -Full for a whole-target sweep)"
        Write-Host "  Files analyzed: 0"
        Write-Success "  Errors: 0"
        Write-Success "  Warnings: 0"
        exit 0
    }
}

if ($SourceFiles.Count -eq 0) {
    Write-Warn "No source files found for target: $Target"
    exit 0
}

if (-not $Quiet) {
    Write-Info "Found $($SourceFiles.Count) source files to analyze"
}

# Build base clang-tidy arguments
# NOTE: Do NOT use --config-file here. It overrides the per-directory .clang-tidy
# lookup, which we need for test-specific overrides (e.g. dsp/tests/.clang-tidy).
# The root .clang-tidy is found automatically via directory walk.
$BaseArgs = @()

if ($UseCompileCommands) {
    $BaseArgs += "-p"
    $BaseArgs += $BuildDir
}

if ($Fix) {
    $BaseArgs += "-fix"
    Write-Warn "Fix mode enabled - files will be modified!"
}

# Build per-file argument lists
$FileJobs = @()
foreach ($File in $SourceFiles) {
    $RelativePath = $File.FullName.Replace($ProjectRoot + "\", "").Replace("\", "/")

    $TidyArgs = @() + $BaseArgs
    $TidyArgs += $File.FullName

    # Add fallback compiler flags if no compile_commands.json
    if (-not $UseCompileCommands) {
        $TidyArgs += "--"
        $TidyArgs += "-std=c++20"
        $TidyArgs += "-DWIN32"
        $TidyArgs += "-D_WIN32"
        $TidyArgs += "-DNOMINMAX"
        foreach ($Inc in $IncludeDirs) {
            $TidyArgs += "-I$Inc"
        }
    }

    $FileJobs += @{
        File         = $File
        RelativePath = $RelativePath
        Args         = $TidyArgs
    }
}

# Process clang-tidy output for a single file, applying project filters
function Process-TidyOutput {
    param(
        [string]$Output,
        [string]$RelativePath
    )

    if (-not $Output) {
        return @{ Warnings = 0; Errors = 0; Lines = @() }
    }

    # Filter to only our code paths (plugins/, dsp/, tools/membrum-fit/, the files directly in tools/, the Krate Demo
    # fixture plugin and the Krate Demo host; without the last four, the membrum-fit, generators and krate-demo targets
    # would report 0 warnings while clang-tidy printed them)
    $OurLines = $Output -split "`n" | Where-Object {
        ($_ -match "plugins[/\\]" -or $_ -match "dsp[/\\]" -or $_ -match "tools[/\\]membrum-fit[/\\]" -or
         $_ -match "tools[/\\][^/\\]+\.(cpp|h|hpp):" -or $_ -match "apps[/\\]krate-demo[/\\]fixture-plugin[/\\]" -or
         $_ -match "apps[/\\]krate-demo[/\\]host[/\\]") -and
        $_ -notmatch "Processing file" -and
        $_ -notmatch "Error while processing"
    }

    # Filter out known Catch2 macro false positives in test files.
    # Belt-and-suspenders with the per-directory .clang-tidy in dsp/tests/.
    $Catch2FalsePositives = "bugprone-chained-comparison|cppcoreguidelines-avoid-do-while"
    $OurLines = $OurLines | Where-Object {
        -not ($RelativePath -match "tests[/\\]" -and $_ -match $Catch2FalsePositives)
    }

    $warnings = @($OurLines | Where-Object { $_ -match "\bwarning:" }).Count
    $errors = @($OurLines | Where-Object { $_ -match "\berror:" -and $_ -notmatch "clang-diagnostic-error" }).Count

    $diagLines = @()
    if ($warnings -gt 0 -or $errors -gt 0) {
        $diagLines = @($OurLines | Where-Object { $_ -match "warning:|error:|note:" })
    }

    return @{
        Warnings = $warnings
        Errors   = $errors
        Lines    = $diagLines
    }
}

# ==============================================================================
# Parallel Execution
# ==============================================================================
$ErrorCount = 0
$WarningCount = 0
$FileCount = 0
$TempDir = Join-Path ([System.IO.Path]::GetTempPath()) "clang-tidy-$([guid]::NewGuid().ToString('N').Substring(0,8))"
New-Item -ItemType Directory -Path $TempDir -Force | Out-Null

try {
    $Running = [System.Collections.ArrayList]::new()
    $JobIndex = 0
    $TotalFiles = $FileJobs.Count

    while ($JobIndex -lt $TotalFiles -or $Running.Count -gt 0) {
        # Launch new processes up to the parallel limit
        while ($JobIndex -lt $TotalFiles -and $Running.Count -lt $Jobs) {
            $job = $FileJobs[$JobIndex]
            $outFile = Join-Path $TempDir "$JobIndex.out"
            $errFile = Join-Path $TempDir "$JobIndex.err"

            # Build argument string with proper quoting for paths with spaces
            $argStr = ($job.Args | ForEach-Object {
                if ($_ -match '\s') { "`"$_`"" } else { $_ }
            }) -join ' '

            $proc = Start-Process -FilePath $ClangTidyPath -ArgumentList $argStr `
                -NoNewWindow -PassThru `
                -RedirectStandardOutput $outFile `
                -RedirectStandardError $errFile

            [void]$Running.Add(@{
                Process      = $proc
                OutFile      = $outFile
                ErrFile      = $errFile
                RelativePath = $job.RelativePath
                StartedAt    = [DateTime]::UtcNow
            })

            $JobIndex++
        }

        # Check for completed processes
        $stillRunning = [System.Collections.ArrayList]::new()

        foreach ($r in $Running) {
            if ($r.Process.HasExited) {
                # Read combined stdout + stderr
                $output = ""
                if (Test-Path $r.OutFile) {
                    $content = Get-Content $r.OutFile -Raw -ErrorAction SilentlyContinue
                    if ($content) { $output += $content }
                }
                if (Test-Path $r.ErrFile) {
                    $content = Get-Content $r.ErrFile -Raw -ErrorAction SilentlyContinue
                    if ($content) { $output += $content }
                }

                $result = Process-TidyOutput -Output $output -RelativePath $r.RelativePath

                $WarningCount += $result.Warnings
                $ErrorCount += $result.Errors
                $FileCount++

                # Print diagnostics for this file
                if ($result.Lines.Count -gt 0) {
                    Write-Host ""
                    foreach ($line in $result.Lines) {
                        Write-Host $line
                    }
                }

                if (-not $Quiet) {
                    Write-Host "`r[$FileCount/$TotalFiles] $($r.RelativePath)                    " -ForegroundColor Gray -NoNewline
                }
            } elseif ($FileTimeoutSec -gt 0 -and ([DateTime]::UtcNow - $r.StartedAt).TotalSeconds -gt $FileTimeoutSec) {
                # Per-TU ceiling: a hung clang-tidy must not stall the sweep (2026-10-13: 15 h on one TU).
                try { $r.Process.Kill() } catch { }
                $ErrorCount++
                $FileCount++
                Write-Host ""
                Write-Err "$($r.RelativePath): clang-tidy exceeded $FileTimeoutSec s and was killed (hung translation unit; diagnose it alone with -Target on its directory or clang-tidy -p <build> <file>)"
            } else {
                [void]$stillRunning.Add($r)
            }
        }
        $Running = $stillRunning

        # Avoid busy-waiting when all slots are occupied
        if ($Running.Count -gt 0 -and $Running.Count -ge $Jobs) {
            Start-Sleep -Milliseconds 100
        }
    }

    # Final newline after progress counter
    if (-not $Quiet) {
        Write-Host ""
    }

} finally {
    # Kill any still-running processes on Ctrl+C / error
    foreach ($r in $Running) {
        if ($r.Process -and -not $r.Process.HasExited) {
            try { $r.Process.Kill() } catch {}
        }
    }
    # Clean up temp directory
    Remove-Item -Path $TempDir -Recurse -Force -ErrorAction SilentlyContinue
}

# Summary
Write-Host ""
Write-Host ("=" * 60)
Write-Info "Clang-Tidy Analysis Complete"
Write-Host "  Files analyzed: $FileCount"

if ($ErrorCount -gt 0) {
    Write-Err "  Errors: $ErrorCount"
} else {
    Write-Success "  Errors: 0"
}

if ($WarningCount -gt 0) {
    Write-Warn "  Warnings: $WarningCount"
} else {
    Write-Success "  Warnings: 0"
}

Write-Host ("=" * 60)

# Exit with error code if issues found
if ($ErrorCount -gt 0) {
    exit 1
}

exit 0
