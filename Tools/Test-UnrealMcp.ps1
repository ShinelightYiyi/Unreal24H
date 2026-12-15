#Requires -Version 7.0
# 从项目的有效 Codex 配置读取地址，只查询本工程的 UE 编辑器。
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = (Get-Item -LiteralPath (Join-Path $root 'EmptyProject.uproject')).FullName
Push-Location -LiteralPath $root
try {
    $server = codex mcp get unreal --json | ConvertFrom-Json
    if ($LASTEXITCODE -ne 0 -or !$server.enabled) {
        throw 'Codex 未启用 unreal。检查项目是否受信任及 .codex/config.toml。'
    }
} finally {
    Pop-Location
}

$url = $server.transport.url
if ($url -notmatch '^http://127\.0\.0\.1:\d+/mcp$') {
    throw "只检查本机 Unreal MCP，请核对配置地址 $url"
}
$headers = @{ Accept = 'application/json, text/event-stream' }
$http = @{ Uri = $url; Headers = $headers; NoProxy = $true; TimeoutSec = 12; MaximumRedirection = 0 }

function Invoke-UnrealRpc([string]$Method, [hashtable]$Params, [int]$Id) {
    $message = @{ jsonrpc = '2.0'; method = $Method; params = $Params }
    if ($Id) { $message.id = $Id }
    $body = ConvertTo-Json -InputObject $message -Depth 8 -Compress
    $reply = Invoke-RestMethod @http -Method Post -ContentType 'application/json' -Body $body -ResponseHeadersVariable responseHeaders
    if ($Method -eq 'initialize') {
        $headers['Mcp-Session-Id'] = $responseHeaders['Mcp-Session-Id'] | Select-Object -First 1
        $headers['MCP-Protocol-Version'] = $reply.result.protocolVersion
    }
    if ($reply.error) { throw "$Method $($reply.error.message)" }
    if ($reply.result.isError) { throw $reply.result.content[0].text }
    return $reply.result
}

try {
    $init = Invoke-UnrealRpc 'initialize' @{
        protocolVersion = '2025-11-25'
        capabilities = @{}
        clientInfo = @{ name = 'unreal24h-check'; version = '1.0' }
    } 1
    $instance = $init._meta.'com.epicgames.unrealengine/instance'
    if (!$instance.projectFile -or [IO.Path]::GetFullPath($instance.projectFile) -ne $project) {
        throw "MCP 返回的项目 '$($instance.projectFile)' 与 '$project' 不符，停止检查。"
    }
    $null = Invoke-UnrealRpc 'notifications/initialized' @{}
    $level = Invoke-UnrealRpc 'tools/call' @{
        name = 'call_tool'
        arguments = @{ toolset_name = 'EditorToolset.LevelToolset'; tool_name = 'GetCurrentLevel' }
    } 2
    $pie = Invoke-UnrealRpc 'tools/call' @{
        name = 'call_tool'
        arguments = @{ toolset_name = 'EditorToolset.EditorAppToolset'; tool_name = 'IsPIERunning' }
    } 3
    if ($null -eq $level.structuredContent.returnValue -or $null -eq $pie.structuredContent.returnValue) {
        throw 'UE 未返回预期的关卡或 PIE 状态。'
    }
    [pscustomobject]@{
        Endpoint = $url
        Engine = $instance.engineVersion
        ProcessId = $instance.processId
        Project = $instance.projectFile
        Level = $level.structuredContent.returnValue
        PIE = $pie.structuredContent.returnValue
    }
} finally {
    if ($headers['Mcp-Session-Id']) {
        try { $null = Invoke-RestMethod @http -Method Delete }
        catch { Write-Warning "无法关闭本次检查的 MCP 会话。$_" }
    }
}
