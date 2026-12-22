$ErrorActionPreference = 'Stop'

function Get-FreePort {
    $probe = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
    $probe.Start()
    $selected = $probe.LocalEndpoint.Port
    $probe.Stop()
    return $selected
}

function Invoke-JsonPost($uri, $body) {
    return Invoke-RestMethod -Uri $uri -Method Post -ContentType 'application/json' `
        -Body ($body | ConvertTo-Json -Depth 8 -Compress)
}

function Assert-BadRequest($uri, $body) {
    try {
        Invoke-JsonPost $uri $body | Out-Null
        throw "Expected HTTP 400 from $uri"
    } catch {
        if ($_.Exception.Response.StatusCode.value__ -ne 400) { throw }
    }
}

$tcpPort = Get-FreePort
$httpPort = Get-FreePort
$tag = [guid]::NewGuid().ToString('N')
$dataFile = Join-Path $env:TEMP "mini-redis-http-$tag.aof"
$stdout = Join-Path $env:TEMP "mini-redis-http-$tag.out"
$stderr = Join-Path $env:TEMP "mini-redis-http-$tag.err"
$serverExe = (Resolve-Path (Join-Path $PSScriptRoot '..\build\mini_redis_server.exe')).Path
$process = $null

try {
    $process = Start-Process -FilePath $serverExe -ArgumentList @(
        '--tcp-port', "$tcpPort", '--http-port', "$httpPort", '--data-file', $dataFile
    ) -WorkingDirectory (Resolve-Path (Join-Path $PSScriptRoot '..')).Path `
      -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $baseUrl = "http://127.0.0.1:$httpPort"
    $ready = $false
    for ($attempt = 0; $attempt -lt 80; $attempt++) {
        try {
            $null = Invoke-RestMethod -Uri "$baseUrl/api/stats" -TimeoutSec 1
            $ready = $true
            break
        } catch { Start-Sleep -Milliseconds 100 }
    }
    if (-not $ready) { throw 'HTTP gateway did not become ready' }

    $initialStats = Invoke-RestMethod -Uri "$baseUrl/api/stats"
    if (-not $initialStats.ok -or $initialStats.result.status -ne 'online') { throw 'Stats response was invalid' }
    $beforePoll = $initialStats.result.totalCommands
    $polledStats = Invoke-RestMethod -Uri "$baseUrl/api/stats"
    if ($polledStats.result.totalCommands -ne $beforePoll) { throw 'Stats polling incremented command count' }

    $ping = Invoke-JsonPost "$baseUrl/api/command" @{ command = 'PING' }
    if ($ping.raw -ne 'PONG' -or $ping.result -ne 'PONG') { throw 'Command endpoint failed PING' }

    $key = "http-$tag"
    $value = 'spaces and "quotes" survive'
    $set = Invoke-JsonPost "$baseUrl/api/set" @{ key = $key; value = $value }
    if ($set.result -ne 'OK') { throw 'Set endpoint failed' }
    $getUri = "$baseUrl/api/get?key=$([uri]::EscapeDataString($key))"
    $get = Invoke-RestMethod -Uri $getUri
    if ($get.result -ne $value) { throw 'Get endpoint did not preserve quoted value' }

    $keyList = Invoke-RestMethod -Uri "$baseUrl/api/keys"
    if (-not ($keyList.result | Where-Object { $_.key -eq $key -and $_.value -eq $value -and $_.type -eq 'string' })) {
        throw 'Keys endpoint omitted the stored value'
    }
    $ttlKey = "ttl-$tag"
    $ttlSet = Invoke-JsonPost "$baseUrl/api/set" @{ key = $ttlKey; value = 'short lived'; ttlSeconds = 2 }
    if ($ttlSet.result.expire -ne '1') { throw 'Set endpoint TTL was not applied' }
    $ttlKeys = Invoke-RestMethod -Uri "$baseUrl/api/keys"
    $ttlEntry = $ttlKeys.result | Where-Object { $_.key -eq $ttlKey }
    if ($null -eq $ttlEntry -or $ttlEntry.remainingSeconds -lt 1) { throw 'Keys endpoint omitted TTL metadata' }
    $existsUri = "$baseUrl/api/exists?key=$([uri]::EscapeDataString($key))"
    if (-not (Invoke-RestMethod -Uri $existsUri).result) { throw 'Exists endpoint returned false' }
    $expire = Invoke-JsonPost "$baseUrl/api/expire" @{ key = $key; seconds = 60 }
    if (-not $expire.result) { throw 'Expire endpoint returned false' }

    # Read the HTTP-written value through the TCP protocol too.
    $tcp = [System.Net.Sockets.TcpClient]::new('127.0.0.1', $tcpPort)
    $reader = [System.IO.StreamReader]::new($tcp.GetStream())
    $writer = [System.IO.StreamWriter]::new($tcp.GetStream())
    $writer.AutoFlush = $true
    $writer.WriteLine("GET `"$key`"")
    if ($reader.ReadLine() -ne $value) { throw 'TCP did not see HTTP-written value' }
    $writer.WriteLine('QUIT')
    $null = $reader.ReadLine()
    $tcp.Close()

    $delete = Invoke-JsonPost "$baseUrl/api/del" @{ key = $key }
    if ($delete.result -ne 1) { throw 'Delete endpoint failed' }

    $missing = "missing-$tag"
    try {
        Invoke-RestMethod -Uri "$baseUrl/api/get?key=$missing" | Out-Null
        throw 'Missing GET unexpectedly succeeded'
    } catch {
        if ($_.Exception.Response.StatusCode.value__ -ne 404) { throw }
    }
    Assert-BadRequest "$baseUrl/api/set" @{ key = ''; value = 'bad' }
    Assert-BadRequest "$baseUrl/api/set" @{ key = 12; value = 'bad' }
    Assert-BadRequest "$baseUrl/api/expire" @{ key = $key; seconds = -1 }
    Assert-BadRequest "$baseUrl/api/expire" @{ key = $key; seconds = 1.5 }
    try {
        Invoke-RestMethod -Uri "$baseUrl/api/get" | Out-Null
        throw 'GET without a key unexpectedly succeeded'
    } catch {
        if ($_.Exception.Response.StatusCode.value__ -ne 400) { throw }
    }

    $preflightClient = [System.Net.Sockets.TcpClient]::new('127.0.0.1', $httpPort)
    $preflightStream = $preflightClient.GetStream()
    $preflightWriter = [System.IO.StreamWriter]::new($preflightStream)
    $preflightWriter.Write("OPTIONS /api/set HTTP/1.1`r`nHost: 127.0.0.1`r`nOrigin: http://localhost:5173`r`nAccess-Control-Request-Method: POST`r`nAccess-Control-Request-Headers: Content-Type`r`nConnection: close`r`n`r`n")
    $preflightWriter.Flush()
    $preflightReader = [System.IO.StreamReader]::new($preflightStream)
    $statusLine = $preflightReader.ReadLine()
    $headers = @{}
    while ($line = $preflightReader.ReadLine()) {
        if ($line -eq '') { break }
        $split = $line.IndexOf(':')
        if ($split -gt 0) { $headers[$line.Substring(0, $split)] = $line.Substring($split + 1).Trim() }
    }
    $preflightClient.Close()
    if ($statusLine -notmatch ' 204 ') { throw "CORS preflight returned $statusLine" }
    if ($headers['Access-Control-Allow-Origin'] -ne '*') { throw 'CORS origin header missing' }
    if ($headers['Access-Control-Allow-Methods'] -notmatch 'POST') { throw 'CORS methods header missing' }

    Write-Output 'HTTP end-to-end passed: stats, keys, command, set, get, del, exists, expire, validation, missing GET, CORS, and TCP visibility.'
} finally {
    if ($process -and -not $process.HasExited) {
        Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    }
    Remove-Item -LiteralPath $dataFile,$stdout,$stderr -Force -ErrorAction SilentlyContinue
}
