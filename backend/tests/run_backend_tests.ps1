param(
    [string]$ServerPath
)

$ErrorActionPreference = 'Stop'
$script:Passed = 0
$script:Failed = 0
$script:Process = $null
$script:DataFile = $null
$script:Stdout = $null
$script:Stderr = $null

function Write-Check([string]$Name, [scriptblock]$Action) {
    try {
        & $Action
        $script:Passed++
        Write-Host "PASS $Name"
    } catch {
        $script:Failed++
        Write-Host "FAIL $Name - $($_.Exception.Message)"
    }
}

function Assert-Equal($Actual, $Expected, [string]$Message) {
    if ($Actual -cne $Expected) { throw "$Message (expected '$Expected', got '$Actual')" }
}

function Get-FreePort {
    $listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
    $listener.Start()
    try { return [int]$listener.LocalEndpoint.Port } finally { $listener.Stop() }
}

function Send-TcpCommand([string]$Command, [int]$Port = $script:TcpPort) {
    $client = [System.Net.Sockets.TcpClient]::new()
    try {
        $client.ReceiveTimeout = 3000
        $client.SendTimeout = 3000
        $client.Connect('127.0.0.1', $Port)
        $stream = $client.GetStream()
        $writer = [System.IO.StreamWriter]::new($stream, [System.Text.UTF8Encoding]::new($false))
        $writer.NewLine = "`n"
        $writer.AutoFlush = $true
        $reader = [System.IO.StreamReader]::new($stream, [System.Text.UTF8Encoding]::new($false))
        $writer.WriteLine($Command)
        return $reader.ReadLine()
    } finally { $client.Close() }
}

function Invoke-JsonPost([string]$Uri, $Body) {
    return Invoke-RestMethod -Uri $Uri -Method Post -ContentType 'application/json' `
        -Body ($Body | ConvertTo-Json -Depth 8 -Compress) -TimeoutSec 5
}

function Get-HttpStatus([scriptblock]$Request) {
    try { & $Request | Out-Null; throw 'Request unexpectedly succeeded' }
    catch {
        if ($_.Exception.Response -and $_.Exception.Response.StatusCode) {
            return [int]$_.Exception.Response.StatusCode
        }
        throw
    }
}

function Start-TestServer {
    if ($script:Process -and -not $script:Process.HasExited) { throw 'Server process is already running' }
    $script:TcpPort = Get-FreePort
    $script:HttpPort = Get-FreePort
    while ($script:HttpPort -eq $script:TcpPort) { $script:HttpPort = Get-FreePort }
    $script:Process = Start-Process -FilePath $script:ResolvedServerPath -ArgumentList @(
        '--tcp-port', "$script:TcpPort", '--http-port', "$script:HttpPort", '--data-file', $script:DataFile
    ) -WorkingDirectory (Split-Path -Parent $script:ResolvedServerPath) -WindowStyle Hidden -PassThru `
      -RedirectStandardOutput $script:Stdout -RedirectStandardError $script:Stderr
    $script:BaseUrl = "http://127.0.0.1:$script:HttpPort"
    $ready = $false
    for ($i = 0; $i -lt 100; $i++) {
        if ($script:Process.HasExited) { throw "Server exited during startup. See $script:Stderr" }
        try {
            $response = Invoke-RestMethod -Uri "$script:BaseUrl/api/stats" -TimeoutSec 1
            if ($response.ok) { $ready = $true; break }
        } catch { Start-Sleep -Milliseconds 100 }
    }
    if (-not $ready) { throw "Server did not become ready. See $script:Stderr" }
}

function Stop-TestServer {
    if ($script:Process -and -not $script:Process.HasExited) {
        Stop-Process -Id $script:Process.Id -Force -ErrorAction SilentlyContinue
        $script:Process.WaitForExit()
    }
    $script:Process = $null
}

function Get-KeyEntry($Key) {
    $response = Invoke-RestMethod -Uri "$script:BaseUrl/api/keys" -TimeoutSec 5
    return @($response.result | Where-Object { $_.key -ceq $Key }) | Select-Object -First 1
}

function Invoke-ConcurrentClient([int]$Index, [int]$Port) {
    $key = "parallel-$Index"
    $value = "value-$Index"
    $client = [System.Net.Sockets.TcpClient]::new('127.0.0.1', $Port)
    try {
        $client.ReceiveTimeout = 5000
        $stream = $client.GetStream()
        $writer = [System.IO.StreamWriter]::new($stream, [System.Text.UTF8Encoding]::new($false))
        $writer.NewLine = "`n"; $writer.AutoFlush = $true
        $reader = [System.IO.StreamReader]::new($stream, [System.Text.UTF8Encoding]::new($false))
        $writer.WriteLine("SET $key $value")
        $setReply = $reader.ReadLine()
        $writer.WriteLine("GET $key")
        $getReply = $reader.ReadLine()
        return "$setReply|$getReply"
    } finally { $client.Close() }
}

try {
    if ($ServerPath) {
        if (-not (Test-Path -LiteralPath $ServerPath -PathType Leaf)) {
            throw "Server executable not found at -ServerPath '$ServerPath'."
        }
        $script:ResolvedServerPath = (Resolve-Path -LiteralPath $ServerPath).Path
    } else {
        $candidates = @(
            (Join-Path $PSScriptRoot '..\build\mini_redis_server.exe'),
            (Join-Path $PSScriptRoot '..\build\Release\mini_redis_server.exe')
        )
        $found = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
        if (-not $found) { throw "mini_redis_server.exe not found. Build it under backend\build\ or backend\build\Release\, or pass -ServerPath." }
        $script:ResolvedServerPath = (Resolve-Path -LiteralPath $found).Path
    }

    $tag = [guid]::NewGuid().ToString('N')
    $script:DataFile = Join-Path $env:TEMP "mini-redis-test-$tag.aof"
    $script:Stdout = Join-Path $env:TEMP "mini-redis-test-$tag.out"
    $script:Stderr = Join-Path $env:TEMP "mini-redis-test-$tag.err"
    Start-TestServer
    Write-Host "Testing $script:ResolvedServerPath on TCP $script:TcpPort and HTTP $script:HttpPort"

    Write-Check 'TCP PING exact reply' { Assert-Equal (Send-TcpCommand 'PING') 'PONG' 'PING reply' }
    Write-Check 'TCP SET exact reply' { Assert-Equal (Send-TcpCommand 'SET basic one') 'OK' 'SET reply' }
    Write-Check 'TCP GET exact reply' { Assert-Equal (Send-TcpCommand 'GET basic') 'one' 'GET reply' }
    Write-Check 'TCP EXISTS exact reply' { Assert-Equal (Send-TcpCommand 'EXISTS basic') '1' 'EXISTS reply' }
    Write-Check 'TCP EXPIRE exact reply' { Send-TcpCommand 'SET expire-basic x' | Out-Null; Assert-Equal (Send-TcpCommand 'EXPIRE expire-basic 30') '1' 'EXPIRE reply' }
    Write-Check 'TCP DEL exact reply' { Assert-Equal (Send-TcpCommand 'DEL basic') '1' 'DEL reply' }
    Write-Check 'Quoted value with spaces' { Send-TcpCommand 'SET msg "hello world"' | Out-Null; Assert-Equal (Send-TcpCommand 'GET msg') 'hello world' 'Quoted value' }
    Write-Check 'Escaped quote in value' { Send-TcpCommand 'SET quote "say \"hi\""' | Out-Null; Assert-Equal (Send-TcpCommand 'GET quote') 'say "hi"' 'Escaped quote' }
    Write-Check 'Multiple keys and overwrite' { Send-TcpCommand 'SET multi-a A' | Out-Null; Send-TcpCommand 'SET multi-b B' | Out-Null; Send-TcpCommand 'SET multi-a replaced' | Out-Null; Assert-Equal (Send-TcpCommand 'GET multi-a') 'replaced' 'Overwrite'; Assert-Equal (Send-TcpCommand 'GET multi-b') 'B' 'Second key' }
    Write-Check 'Delete missing and GET missing' { Assert-Equal (Send-TcpCommand 'DEL absent') '0' 'Missing DEL'; Assert-Equal (Send-TcpCommand 'GET absent') 'ERROR: missing key' 'Missing GET' }
    Write-Check 'Unknown command error' { Assert-Equal (Send-TcpCommand 'NOPE') "ERROR: unknown command 'NOPE'" 'Unknown command' }
    Write-Check 'Wrong argument count error' { Assert-Equal (Send-TcpCommand 'SET only-key') 'ERROR: wrong number of arguments' 'Wrong count' }
    Write-Check 'Non-integer EXPIRE error' { Assert-Equal (Send-TcpCommand 'EXPIRE basic nope') 'ERROR: non-integer seconds' 'Bad EXPIRE number' }
    Write-Check 'EXPIRE missing key exact reply' { Assert-Equal (Send-TcpCommand 'EXPIRE absent 3') '0' 'Missing EXPIRE' }

    Write-Check 'HTTP stats endpoint and stats polling command count' {
        $s1 = (Invoke-RestMethod "$script:BaseUrl/api/stats").result
        for ($i = 0; $i -lt 5; $i++) { $s2 = (Invoke-RestMethod "$script:BaseUrl/api/stats").result }
        Assert-Equal $s2.status 'online' 'Stats status'
        Assert-Equal $s2.totalCommands $s1.totalCommands 'Stats polling changed totalCommands'
    }
    Write-Check 'HTTP command endpoint' { $r = Invoke-JsonPost "$script:BaseUrl/api/command" @{ command='PING' }; Assert-Equal $r.raw 'PONG' 'Command raw'; Assert-Equal $r.result 'PONG' 'Command result' }
    Write-Check 'HTTP set/get and TCP sees same value' {
        $value = 'HTTP value with "quotes"'
        $r = Invoke-JsonPost "$script:BaseUrl/api/set" @{ key='cross-mode'; value=$value }
        Assert-Equal $r.result 'OK' 'HTTP SET'
        Assert-Equal (Invoke-RestMethod "$script:BaseUrl/api/get?key=cross-mode").result $value 'HTTP GET'
        Assert-Equal (Send-TcpCommand 'GET cross-mode') $value 'TCP visibility'
    }
    Write-Check 'HTTP keys endpoint' { $entry = Get-KeyEntry 'cross-mode'; if (-not $entry -or $entry.type -ne 'string' -or $entry.value -ne 'HTTP value with "quotes"') { throw 'Keys endpoint omitted expected key/value/type' } }
    Write-Check 'HTTP exists endpoint' { if (-not (Invoke-RestMethod "$script:BaseUrl/api/exists?key=cross-mode").result) { throw 'EXISTS returned false' } }
    Write-Check 'HTTP expire endpoint' { $r = Invoke-JsonPost "$script:BaseUrl/api/expire" @{ key='cross-mode'; seconds=30 }; if (-not $r.result) { throw 'EXPIRE returned false' } }
    Write-Check 'HTTP delete endpoint' { $r = Invoke-JsonPost "$script:BaseUrl/api/del" @{ key='cross-mode' }; Assert-Equal $r.result 1 'DEL result' }
    Write-Check 'HTTP missing key returns 404' { Assert-Equal (Get-HttpStatus { Invoke-RestMethod "$script:BaseUrl/api/get?key=not-here" }) 404 'Missing GET status' }
    Write-Check 'HTTP bad input returns 400' {
        $codes = @()
        $codes += Get-HttpStatus { Invoke-JsonPost "$script:BaseUrl/api/set" @{ key=''; value='x' } }
        $codes += Get-HttpStatus { Invoke-JsonPost "$script:BaseUrl/api/set" @{ key=2; value='x' } }
        $codes += Get-HttpStatus { Invoke-JsonPost "$script:BaseUrl/api/expire" @{ key='x'; seconds=1.5 } }
        $codes += Get-HttpStatus { Invoke-JsonPost "$script:BaseUrl/api/expire" @{ key='x'; seconds=-1 } }
        $codes += Get-HttpStatus { Invoke-RestMethod "$script:BaseUrl/api/get" }
        if (@($codes | Where-Object { $_ -ne 400 }).Count) { throw "Unexpected status codes: $codes" }
    }
    Write-Check 'HTTP CORS headers and OPTIONS preflight' {
        $request = [System.Net.HttpWebRequest]::Create("$script:BaseUrl/api/stats")
        $request.Method = 'GET'; $request.Headers.Add('Origin', 'http://localhost:5173')
        $response = $request.GetResponse()
        try { Assert-Equal $response.Headers['Access-Control-Allow-Origin'] '*' 'CORS origin' } finally { $response.Close() }
        $pre = [System.Net.HttpWebRequest]::Create("$script:BaseUrl/api/set")
        $pre.Method = 'OPTIONS'; $pre.Headers.Add('Origin', 'http://localhost:5173')
        $pre.Headers.Add('Access-Control-Request-Method', 'POST')
        $response = $pre.GetResponse()
        try { if ([int]$response.StatusCode -ne 204 -or $response.Headers['Access-Control-Allow-Methods'] -notmatch 'POST') { throw 'Invalid CORS preflight response' } } finally { $response.Close() }
    }

    Write-Check 'Expiry via GET and keys endpoint' {
        Send-TcpCommand 'SET exp-access soon' | Out-Null
        Assert-Equal (Send-TcpCommand 'EXPIRE exp-access 2') '1' 'EXPIRE'
        Assert-Equal (Send-TcpCommand 'EXISTS exp-access') '1' 'Exists before expiry'
        Start-Sleep -Seconds 3
        Assert-Equal (Send-TcpCommand 'GET exp-access') 'ERROR: missing key' 'Expired GET'
        if (Get-KeyEntry 'exp-access') { throw 'Expired key remained in /api/keys' }
    }
    Write-Check 'Expiry sweeper removes untouched key' {
        Send-TcpCommand 'SET exp-sweeper soon' | Out-Null
        Assert-Equal (Send-TcpCommand 'EXPIRE exp-sweeper 2') '1' 'EXPIRE'
        Assert-Equal (Send-TcpCommand 'EXISTS exp-sweeper') '1' 'Exists before expiry'
        Start-Sleep -Seconds 3
        $stats = (Invoke-RestMethod "$script:BaseUrl/api/stats").result
        if ($stats.keyCount -gt 0 -and (Get-KeyEntry 'exp-sweeper')) { throw 'Sweeper did not remove untouched key' }
        if (Get-KeyEntry 'exp-sweeper') { throw 'Sweeper key still listed' }
    }

    Write-Check 'Five parallel clients write and read without lost writes' {
        $jobs = @()
        for ($i = 1; $i -le 6; $i++) { $jobs += Start-Job -ScriptBlock ${function:Invoke-ConcurrentClient} -ArgumentList $i, $script:TcpPort }
        try {
            $results = @($jobs | Wait-Job -Timeout 15 | Receive-Job)
            if ($results.Count -ne 6) { throw "Only $($results.Count) clients returned" }
            foreach ($i in 1..6) {
                if ($results -notcontains "OK|value-$i") { throw "Client $i returned an incorrect reply" }
                Assert-Equal (Send-TcpCommand "GET parallel-$i") "value-$i" "Lost write $i"
            }
        } finally { $jobs | Remove-Job -Force -ErrorAction SilentlyContinue }
    }
    Write-Check 'activeClients rises and returns to zero' {
        $client = [System.Net.Sockets.TcpClient]::new('127.0.0.1', $script:TcpPort)
        try {
            $observed = $false
            for ($i = 0; $i -lt 20; $i++) {
                $stats = (Invoke-RestMethod "$script:BaseUrl/api/stats").result
                if ($stats.activeClients -ge 1) { $observed = $true; break }
                Start-Sleep -Milliseconds 50
            }
            if (-not $observed) { throw 'activeClients did not rise for an open idle client' }
        } finally { $client.Close() }
        $zero = $false
        for ($i = 0; $i -lt 40; $i++) {
            if ((Invoke-RestMethod "$script:BaseUrl/api/stats").result.activeClients -eq 0) { $zero = $true; break }
            Start-Sleep -Milliseconds 50
        }
        if (-not $zero) { throw 'activeClients did not return to zero' }
    }

    Write-Check 'Persistence restart preserves values and remaining TTL' {
        Send-TcpCommand 'SET persist-long long-lived' | Out-Null
        Send-TcpCommand 'EXPIRE persist-long 30' | Out-Null
        Send-TcpCommand 'SET persist-quoted "persisted with spaces and \"quote\""' | Out-Null
        Send-TcpCommand 'SET persist-expired gone' | Out-Null
        Send-TcpCommand 'EXPIRE persist-expired 2' | Out-Null
        Send-TcpCommand 'SET persist-deleted gone' | Out-Null
        Send-TcpCommand 'DEL persist-deleted' | Out-Null
        $before = (Get-KeyEntry 'persist-long').remainingSeconds
        if ($before -lt 10) { throw "Unexpected initial TTL: $before" }
        Stop-TestServer
        Start-Sleep -Seconds 3
        Start-TestServer
        Assert-Equal (Send-TcpCommand 'GET persist-long') 'long-lived' 'Persisted value'
        $after = (Get-KeyEntry 'persist-long').remainingSeconds
        if ($after -lt 1 -or $after -ge $before) { throw "TTL was not preserved as remaining time (before $before, after $after)" }
        Assert-Equal (Send-TcpCommand 'GET persist-quoted') 'persisted with spaces and "quote"' 'Quoted persistence'
        Assert-Equal (Send-TcpCommand 'GET persist-expired') 'ERROR: missing key' 'Expired key replay'
        Assert-Equal (Send-TcpCommand 'GET persist-deleted') 'ERROR: missing key' 'Deleted key replay'
    }
} catch {
    $script:Failed++
    Write-Host "FAIL setup or remaining suite - $($_.Exception.Message)"
} finally {
    Stop-TestServer
    if ($script:DataFile) { Remove-Item -LiteralPath $script:DataFile -Force -ErrorAction SilentlyContinue }
    if ($script:Stdout) { Remove-Item -LiteralPath $script:Stdout -Force -ErrorAction SilentlyContinue }
    if ($script:Stderr) { Remove-Item -LiteralPath $script:Stderr -Force -ErrorAction SilentlyContinue }
}

Write-Host "`nBackend test summary: $script:Passed passed, $script:Failed failed."
if ($script:Failed -gt 0) { exit 1 }
exit 0

