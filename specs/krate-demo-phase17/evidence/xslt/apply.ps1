# Applies fixture-header-section.xsl to the fixture's two editor.uidesc files (Krate Demo Phase 17 FR-056, plan 9.2).
#   pwsh -File specs/krate-demo-phase17/evidence/xslt/apply.ps1
# Output: UTF-8 without a byte order mark, a line break after the declaration and at the end, CRLF. The XML writer joins
# attributes that stood on several lines and writes " />". Both files are transformed before either is written. When
# main.header_section is already in one of them, nothing is written and the exit code is 1.

$ErrorActionPreference = 'Stop'

$viewName = 'main.header_section'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../../..')).Path
$files = 'editor.uidesc', 'probe/editor.uidesc' |
    ForEach-Object { Join-Path $repo "apps/krate-demo/fixture-plugin/resources/$_" }

foreach ($file in $files) {
    if ([IO.File]::ReadAllText($file).Contains($viewName)) {
        Write-Host "REFUSED: $viewName is already in $file. Nothing was written."
        exit 1
    }
}

$transform = [System.Xml.Xsl.XslCompiledTransform]::new()
$transform.Load((Join-Path $PSScriptRoot 'fixture-header-section.xsl'))
$settings = $transform.OutputSettings.Clone()
$settings.OmitXmlDeclaration = $true   # written below: a string writer would declare utf-16
$settings.NewLineHandling = [System.Xml.NewLineHandling]::None

$results = [ordered]@{}
foreach ($file in $files) {
    $source = [System.Xml.XPath.XPathDocument]::new($file, [System.Xml.XmlSpace]::Preserve)
    $text = [IO.StringWriter]::new()
    $writer = [System.Xml.XmlWriter]::Create($text, $settings)
    $transform.Transform($source, $writer)
    $writer.Close()
    $body = $text.ToString().Trim()
    if ([regex]::Matches($body, [regex]::Escape("custom-view-name=`"$viewName`"")).Count -ne 1) {
        Write-Host "REFUSED: the sheet did not add exactly one $viewName to $file. Nothing was written."
        exit 1
    }
    $document = "<?xml version=`"1.0`" encoding=`"UTF-8`"?>`n$body`n"
    $results[$file] = $document -replace "`r?`n", "`r`n"
}

foreach ($file in $results.Keys) {
    [IO.File]::WriteAllText($file, $results[$file], [Text.UTF8Encoding]::new($false))
    Write-Host "written: $file"
}
