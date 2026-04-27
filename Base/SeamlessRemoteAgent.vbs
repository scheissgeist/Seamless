Option Explicit

Dim shell
Dim fso
Dim gameDir
Dim launchSentinel
Dim killSentinel
Dim joinScript
Dim logPath
Dim exePath
Dim startedAt

Set shell = CreateObject("WScript.Shell")
Set fso = CreateObject("Scripting.FileSystemObject")

gameDir = fso.GetParentFolderName(WScript.ScriptFullName)
launchSentinel = fso.BuildPath(gameDir, "ds2.launch")
killSentinel = fso.BuildPath(gameDir, "ds2.kill")
joinScript = fso.BuildPath(gameDir, "JoinGame.bat")
logPath = fso.BuildPath(gameDir, "remote_agent.log")
exePath = fso.BuildPath(gameDir, "DarkSoulsII.exe")
startedAt = Now

If AgentInstanceCount() > 1 Then
  WScript.Quit 0
End If

WriteAgentLog "agent start gameDir=" & gameDir

Do
  HandleLaunch ConsumeSentinel(launchSentinel)
  HandleKill ConsumeSentinel(killSentinel)
  WScript.Sleep 250
Loop

Sub HandleLaunch(ByVal stamp)
  If Not IsDate(stamp) Then
    Exit Sub
  End If
  If CDate(stamp) <= startedAt Then
    WriteAgentLog "ignore stale launch sentinel"
    Exit Sub
  End If
  If IsGameRunning() Then
    WriteAgentLog "launch ignored because DarkSoulsII already running"
    Exit Sub
  End If
  shell.CurrentDirectory = gameDir
  If fso.FileExists(joinScript) Then
    shell.Run "cmd.exe /c """ & joinScript & """", 0, False
    WriteAgentLog "launch via JoinGame.bat"
  ElseIf fso.FileExists(exePath) Then
    shell.Run """" & exePath & """", 1, False
    WriteAgentLog "launch via DarkSoulsII.exe (no JoinGame.bat present)"
  Else
    WriteAgentLog "launch failed: neither JoinGame.bat nor DarkSoulsII.exe at " & gameDir
  End If
End Sub

Sub HandleKill(ByVal stamp)
  If Not IsDate(stamp) Then
    Exit Sub
  End If
  If CDate(stamp) <= startedAt Then
    WriteAgentLog "ignore stale kill sentinel"
    Exit Sub
  End If
  If Not IsGameRunning() Then
    WriteAgentLog "kill ignored because DarkSoulsII not running"
    Exit Sub
  End If
  shell.Run "cmd.exe /c taskkill /IM DarkSoulsII.exe /F", 0, True
  WriteAgentLog "kill requested"
End Sub

Function ConsumeSentinel(ByVal path)
  ConsumeSentinel = Empty
  If Not fso.FileExists(path) Then
    Exit Function
  End If

  Dim fileObj
  Set fileObj = fso.GetFile(path)
  ConsumeSentinel = fileObj.DateLastModified
  On Error Resume Next
  fileObj.Delete True
  On Error GoTo 0
End Function

Function IsGameRunning()
  IsGameRunning = False

  Dim service
  Dim processes
  Dim proc
  Set service = GetObject("winmgmts:\\.\root\cimv2")
  Set processes = service.ExecQuery("SELECT Name FROM Win32_Process WHERE Name='DarkSoulsII.exe'")
  For Each proc In processes
    IsGameRunning = True
    Exit Function
  Next
End Function

Function AgentInstanceCount()
  AgentInstanceCount = 0

  Dim service
  Dim processes
  Dim proc
  Dim commandLine
  Set service = GetObject("winmgmts:\\.\root\cimv2")
  Set processes = service.ExecQuery("SELECT Name, CommandLine FROM Win32_Process WHERE Name='wscript.exe' OR Name='cscript.exe'")
  For Each proc In processes
    commandLine = ""
    On Error Resume Next
    commandLine = LCase(CStr(proc.CommandLine))
    On Error GoTo 0
    If InStr(commandLine, LCase("SeamlessRemoteAgent.vbs")) > 0 Then
      AgentInstanceCount = AgentInstanceCount + 1
    End If
  Next
End Function

Sub WriteAgentLog(ByVal message)
  Dim stream
  Set stream = fso.OpenTextFile(logPath, 8, True, 0)
  stream.WriteLine "[" & TimestampNow() & "] " & message
  stream.Close
End Sub

Function TimestampNow()
  TimestampNow = Pad2(Hour(Now)) & ":" & Pad2(Minute(Now)) & ":" & Pad2(Second(Now))
End Function

Function Pad2(ByVal value)
  If Len(CStr(value)) < 2 Then
    Pad2 = "0" & CStr(value)
  Else
    Pad2 = CStr(value)
  End If
End Function
