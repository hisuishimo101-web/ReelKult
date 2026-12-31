param([string]$Action = "connect", [string]$Clip)
$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = 'Tls12'
$dir = "$env:APPDATA\REELKULT"; New-Item -ItemType Directory -Force $dir | Out-Null
$key = $env:ZERNIO_API_KEY
foreach ($f in "$PSScriptRoot\.env", "$dir\.env") { if (-not $key -and (Test-Path $f)) { $key = ((Get-Content $f) -match '^ZERNIO_API_KEY=')[0] -replace '^ZERNIO_API_KEY=', '' } }
if (-not $key) { Write-Host "No ZERNIO_API_KEY found. Run Connect Instagram.bat first."; return }
$stateFile = "$dir\zernio.json"
$s = @{ profileId = ""; accountId = ""; profileKey = [guid]::NewGuid().ToString() }
if (Test-Path $stateFile) { (Get-Content $stateFile -Raw | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $s[$_.Name] = $_.Value } }
function Save { $s | ConvertTo-Json | Set-Content $stateFile }
function Api($method, $url, $body, $idem) {
  $h = @{ Authorization = "Bearer $key" }; if ($idem) { $h["Idempotency-Key"] = $idem }
  $p = @{ Method = $method; Uri = $url; Headers = $h }
  if ($body) { $p.ContentType = "application/json; charset=utf-8"; $p.Body = [Text.Encoding]::UTF8.GetBytes(($body | ConvertTo-Json -Depth 6)) }
  Invoke-RestMethod @p
}
$v2 = "https://api.zernio.com/v2"
try {
  if ($Action -eq "connect") {
    Save
    if (-not $s.profileId) { $s.profileId = (Api Post "$v2/profiles" @{ name = "REELKULT" } $s.profileKey).id; Save }
    $c = Api Post "$v2/connections" @{ platform = "instagram"; profileId = $s.profileId; redirectUrl = "https://example.com/connected" }
    Write-Host "Open this URL and approve:`n$($c.authUrl)"; Start-Process $c.authUrl
    Read-Host "Press Enter once you have approved" | Out-Null
    $c2 = Api Get "$v2/connections/$($c.id)"
    if ($c2.status -eq "awaiting_selection") {
      $i = 0; $c2.options | ForEach-Object { Write-Host "[$i] $($_ | ConvertTo-Json -Compress)"; $i++ }
      $n = [int](Read-Host "Number to connect")
      $c2 = Api Post "$v2/connections/$($c.id)/complete" @{ optionIds = @($c2.options[$n].id) }
    }
    if ($c2.status -ne "connected") { Write-Host "Connection status: $($c2.status)"; return }
    $s.accountId = $c2.accountIds[0]; Save; Write-Host "Instagram connected."; return
  }
  if (-not $s.accountId) { Write-Host "Connect Instagram first."; return }
  if ($Action -eq "image") {
    $url = Read-Host "Image URL (public https link to a JPG or PNG)"; $type = "image"
    $text = "New heat cooking in FL Studio. Sound on for the next one. #flstudio #producer #beats #beatmaker"
  } else {
    if (-not (Test-Path -LiteralPath $Clip)) { Write-Host "Clip not found."; return }
    $type = "video"; $text = "Cooked this one up in FL Studio. #flstudio #producer #beats #beatmaker"
  }
  Write-Host "`nPost:`n$text`n"
  $new = Read-Host "Press Enter to keep this caption, or type a new one"; if ($new) { $text = $new }
  if ((Read-Host "Type OK to publish to Instagram now") -cne "OK") { Write-Host "Not published."; return }
  if ($type -eq "video") {
    $m = Api Post "https://zernio.com/api/v1/media/presign" @{ filename = (Split-Path $Clip -Leaf); contentType = "video/mp4" }
    Write-Host "Uploading..."; Invoke-WebRequest -UseBasicParsing -Method Put -Uri $m.uploadUrl -InFile $Clip -ContentType "video/mp4" | Out-Null
    $url = $m.publicUrl
  }
  $post = Api Post "$v2/posts" @{ content = $text; publishNow = $true; mediaItems = @(@{ url = $url; type = $type }); platforms = @(@{ platform = "instagram"; accountId = $s.accountId }) } ([guid]::NewGuid().ToString())
  Start-Sleep 8; Write-Host "Status: $((Api Get "$v2/posts/$($post.id)").status)"
} catch { Write-Host "Error: $($_.Exception.Message)"; if ($_.ErrorDetails) { Write-Host $_.ErrorDetails.Message } }
