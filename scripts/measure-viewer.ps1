#Requires -Version 7.2
# Project raw viewer samples into a table or pipe to Export-Csv. Treat the first
# launch separately. A new process does not imply a cold OS filesystem cache.
[CmdletBinding()]
param([Parameter(Mandatory)][string[]]$RunDir, [switch]$ByTrial)

$ErrorActionPreference = 'Stop'
foreach ($dir in $RunDir) {
    $dir = (Resolve-Path -LiteralPath $dir).Path
    $run = Get-Content -LiteralPath "$dir/run.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
    if ($run.viewerChecks) { throw "Functional checks have no benchmark results: $dir" }
    if ($run.schema -ne 1 -or $run.result -ne 'passed') { throw "Invalid or failed run: $dir" }
    $viewers = @($run.commands | Where-Object log -Match '^viewer-(reference-)?\d+(-[a-z0-9]+)?\.log$')
    if (!$viewers.Count) { throw "No viewer results: $dir" }
    $samples = [ordered]@{}
    $pixels = @{}
    $rendered = @{}
    function Add-Measurement([string]$Metric, $Values) {
        if ($null -eq $Values) { return }
        if (!$samples.Contains($Metric)) { $samples[$Metric] = [Collections.Generic.List[double]]::new() }
        foreach ($value in $Values) { $samples[$Metric].Add($value) }
    }
    foreach ($viewer in $viewers) {
        $name = [IO.Path]::GetFileNameWithoutExtension($viewer.log)
        $index = $name.Substring('viewer-'.Length)
        $side = if ($index.StartsWith('reference-')) { 'reference.' } else { '' }
        $path = "$dir/$name"
        $data = Get-Content -LiteralPath "$path/viewer.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
        $closed = Get-Content -LiteralPath "$path/closed.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
        $trial = ($index -replace '^reference-', '').Split('-')[0]
        $prefix = $side + $(if ($ByTrial) { $trial } elseif ($trial -eq '1') { 'first' } else { 'repeat' })
        Add-Measurement "$prefix.startupMs" $data.startup.elapsedMs
        Add-Measurement "$prefix.hostCpuPercent" $run.host["cpuBefore$index"]
        # Earlier drivers timed the first progress message, even for an empty root.
        $progress = if ($data.ContainsKey('firstProgressMs')) { 'firstProgressMs' } else { 'firstCoverMs' }
        Add-Measurement "$prefix.firstProgressMs" $data[$progress]
        foreach ($key in 'openMs','forwardMs','reverseMs','jumpMs','burstMs','zoomMs','resizeMs',
                          'frameIntervalsMs','firstThumbnailMs','catalogMs','catalogEventGapMs','cancelMs','interimFrames') {
            Add-Measurement "$prefix.$key" $data[$key]
        }
        if ($data.catalogMs) { Add-Measurement "$prefix.coversPerSecond" (1000 * $data.covers / $data.catalogMs) }
        if ($data.pageRequests) {
            Add-Measurement "$prefix.readyPercent" (100 * $data.readyPages / $data.pageRequests)
        }
        Add-Measurement "$prefix.peakThreads" $viewer.peakThreads
        Add-Measurement "$prefix.cpuMs" $closed.cpuMs
        Add-Measurement "$prefix.peakMiB" ($closed.peakBytes / 1MB)
        Add-Measurement "$prefix.closedMiB" ($closed.workingSetBytes / 1MB)
        Add-Measurement "$prefix.closedHandles" $closed.handles
        foreach ($phase in 'beforeGpuCheck','afterGpuCheck') {
            if (!$data.ContainsKey($phase)) { continue }
            $point = $data[$phase]
            Add-Measurement "$prefix.$phase.workingMiB" ($point.workingSetBytes / 1MB)
            Add-Measurement "$prefix.$phase.peakMiB" ($point.peakBytes / 1MB)
            Add-Measurement "$prefix.$phase.handles" $point.handles
        }
        foreach ($point in $data.resources) {
            Add-Measurement "$prefix.browsingMiB" ($point.workingSetBytes / 1MB)
            Add-Measurement "$prefix.browsingHandles" $point.handles
        }
        if ($run.profileViewer) {
            if ($run.profileFocus -eq 'Comparison') {
                if (!$data.comparisonMs.Count -or !$data.differenceMs.Count) { throw "Missing comparison results in $name" }
                $previous = $null
                foreach ($paint in $data.comparisonMs) {
                    if ($null -eq $paint.index -or $null -eq $paint.first -or $null -eq $paint.both -or
                        $null -eq $paint.complete -or $paint.first -lt 0 -or $paint.both -lt $paint.first -or
                        $paint.complete -lt $paint.both) { throw "Invalid comparison paint in $name" }
                    $turn = if ($paint.index -lt 0) { 'mixed' } elseif ($null -eq $previous) { 'open' }
                            elseif ($paint.index -gt $previous) { 'forward' } else { 'reverse' }
                    foreach ($stage in 'first','both','complete') {
                        Add-Measurement "$prefix.comparisonMs/$turn/$stage" $paint[$stage]
                    }
                    $previous = $paint.index
                }
                foreach ($mode in $data.differenceMs.Keys) {
                    Add-Measurement "$prefix.differenceMs/$mode" $data.differenceMs[$mode]
                }
            } elseif ($run.profileFocus -and !$data.resizing.Count) { throw "Missing rendering results in $name" }
            if (!$run.profileFocus -and !$data.stages.turns.SelectPage.calls) { throw "Missing stage profile in $name" }
            foreach ($period in $data.stages.Keys) {
                foreach ($stage in $data.stages[$period].Keys) {
                    $sample = $data.stages[$period][$stage]
                    $key = "$prefix.trace.$period.$stage"
                    Add-Measurement "$key.calls" $sample.calls
                    Add-Measurement "$key.totalMs" ($sample.totalNs / 1e6)
                    Add-Measurement "$key.meanUs" ($sample.totalNs / 1e3 / $sample.calls)
                    Add-Measurement "$key.maxMs" ($sample.maxNs / 1e6)
                    Add-Measurement "$key.peak" $sample.peak
                }
            }
            foreach ($item in $data.Keys -match '^(turns|batch|scale|firstPage|twoPages|book|cacheMiB|resumeMs|leaveMs|archiveMs|paintMs|singleMs|singlePaintMs|scrollMs|scrollPaintMs|scrollReady|firstMs|finalMs|readyMs|repeatScaleMs|newImageMs|changingSizeMs)/') {
                Add-Measurement "$prefix.$item" $data[$item]
            }
        }
        foreach ($group in 'adjustments','resizing','changingSize') {
            if (!$data.ContainsKey($group)) { continue }
            $rendered[$side + $group] = $true
            foreach ($key in $data[$group].Keys) {
                $name = "$side$group/$key"
                if ($pixels.ContainsKey($name) -and $pixels[$name] -ne $data[$group][$key]) {
                    throw "Rendered output changed between repetitions: $name"
                }
                $pixels[$name] = $data[$group][$key]
            }
        }
        foreach ($image in $data.decode) {
            $keyName = $side + $image.source
            if ($pixels.ContainsKey($keyName) -and $pixels[$keyName] -ne $image.pixelSha256) {
                throw "Decoded image changed between repetitions: $($image.source)"
            }
            $pixels[$keyName] = $image.pixelSha256
            $type = [IO.Path]::GetExtension($image.source).TrimStart('.').ToLowerInvariant()
            $group = "$prefix.$($image.source.Split('/')[0]).$type"
            foreach ($key in 'readMs','decodeMs','convertMs','scaleMs') {
                Add-Measurement "$group.$key" $image[$key]
            }
        }
    }
    if ($run.reference) {
        $sources = $pixels.Keys -replace '^reference\.', '' | Sort-Object -Unique
        foreach ($source in $sources) {
            # Older drivers have no filter checkpoints. Compare only like groups.
            $group = $source.Split('/')[0]
            if ($group -in 'adjustments','resizing','changingSize' -and
                (!$rendered[$group] -or !$rendered["reference.$group"])) { continue }
            if ($pixels[$source] -ne $pixels["reference.$source"]) {
                Write-Warning "Review different pixels or missing input: $source"
            }
        }
    }
    foreach ($metric in $samples.Keys) {
        $values = $samples[$metric]
        $values.Sort()
        $count = $values.Count
        $middle = [math]::Floor($count / 2)
        $median = ($values[$middle] + $values[$count - 1 - $middle]) / 2
        [pscustomobject]@{
            Run = Split-Path -Leaf $dir
            Metric = $metric
            N = $count
            Min = [math]::Round($values[0], 3)
            Median = [math]::Round($median, 3)
            P95 = [math]::Round($values[[math]::Ceiling($count * 0.95) - 1], 3)
            Max = [math]::Round($values[-1], 3)
        }
    }
}
