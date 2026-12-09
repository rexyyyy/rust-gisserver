; =============================================================================
;  rust-gisserver  Windows 安装程序
; -----------------------------------------------------------------------------
;  功能：
;    1) 标准白底对话框 + 天空蓝横幅页头（使用 NSIS 内置 header bitmap）
;    2) 配置页采集 map-api / manager 两个服务端口
;  3) 复制 run-env 全部文件，写入 .env 配置；读取同目录 db.conf（rgs-db-init 产物）同步数据库配置
;    4) 用 NSSM 把 map-api / manager 两个 exe 注册为 Windows 服务
;    5) 卸载时停止并删除服务，保留 logs/data/config
;
;  依赖插件（NSIS 3.x Unicode 发行版自带）：
;    nsDialogs  nsExec  System
;
;  编译： C:\ProgramData\NSIS\makensis.exe install.nsi
;  服务： installscript\nssm\nssm.exe（x64，2.24-101 及以上）
; =============================================================================

Unicode true
XPStyle on
SetCompressor /SOLID lzma
RequestExecutionLevel admin

;--------------------------------
; 产品元数据

!define APP_NAME       "rust-gisserver"
!define APP_PUBLISHER  "rust-gisserver"
!define APP_VERSION    "0.8.2.0"

; 服务名（NSSM 注册用，实际进程 mapserve.exe / manager.exe）
!define SVC_MAP_NAME   "mapserve"
!define SVC_MGR_NAME   "map-manager"

;--------------------------------
; 路径

; 源：项目的 run-env 目录（扁平化部署结构）
!define SRC "${__FILEDIR__}\..\run-env"

; SQL 初始化脚本已不在安装包内：数据库初始化是前置步骤，
; 由交付目录中的 rgs-db-init.exe 完成（内置 SqlRunner 直连 PostgreSQL 执行 SQL）。

; NSSM 位置
!define NSSM_DIR "${__FILEDIR__}\nssm"
!define NSSM_SRC "${NSSM_DIR}\nssm.exe"

;--------------------------------
; 编译期 nssm 检测

!if /FileExists "${NSSM_SRC}"
  !define HAVE_NSSM
!else
  !warning "未找到 nssm.exe，安装包将跳过 Windows 服务注册。路径: ${NSSM_SRC}"
!endif

;--------------------------------
; 安装程序属性

Name "${APP_NAME}"
OutFile "${APP_NAME}_Setup.exe"
InstallDir "d:\${APP_NAME}"
InstallDirRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "InstallLocation"

VIProductVersion "${APP_VERSION}"
VIAddVersionKey "ProductName"    "${APP_NAME}"
VIAddVersionKey "FileVersion"    "${APP_VERSION}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"
VIAddVersionKey "FileDescription" "${APP_NAME} Installer"
VIAddVersionKey "LegalCopyright" "Copyright (C) ${APP_PUBLISHER}"
VIAddVersionKey "CompanyName"    "${APP_PUBLISHER}"

!include MUI2.nsh
!include LogicLib.nsh
!include nsDialogs.nsh
!include WinMessages.nsh
!include FileFunc.nsh
!include x64.nsh

;--------------------------------
; NSSM 调用宏

!macro NSSMLOG ARGS
  nsExec::ExecToStack /TIMEOUT=5000 '"$INSTDIR\tools\nssm.exe" ${ARGS}'
  Pop $0
  Pop $1
  DetailPrint "nssm 命令执行完成（退出码 $0）"
  FileOpen $3 "$INSTDIR\logs\install.log" a
  FileWrite $3 "[nssm] exit=$0 $1$\r$\n"
  FileClose $3
!macroend

; 停止并删除服务：先向 SCM 发停止请求并轮询，避免 nssm stop 在
; PAUSED/PENDING 状态下长时间阻塞，导致安装程序看起来“卡住/退出”。
!macro RemoveService SVC
  nsExec::ExecToStack /TIMEOUT=5000 'sc.exe stop "${SVC}"'
  Pop $0
  Pop $1
  StrCpy $2 0
  ${Do}
    Sleep 500
    nsExec::ExecToStack /TIMEOUT=5000 'sc.exe query "${SVC}"'
    Pop $0
    Pop $1
    ${If} $0 != 0
      ${ExitDo}
    ${EndIf}
    nsExec::ExecToStack /TIMEOUT=5000 'cmd /c sc query "${SVC}" | find /i "STOPPED"'
    Pop $0
    Pop $1
    ${If} $0 == 0
      ${ExitDo}
    ${EndIf}
    IntOp $2 $2 + 1
    ${If} $2 >= 20
      ${ExitDo}
    ${EndIf}
  ${Loop}
  nsExec::ExecToStack 'sc.exe delete "${SVC}"'
  Pop $0
  Pop $1
  Sleep 300
  nsExec::ExecToStack /TIMEOUT=5000 'sc.exe query "${SVC}"'
  Pop $0
  Pop $1
  ${If} $0 == 0
    !insertmacro NSSMLOG 'remove "${SVC}" confirm'
  ${EndIf}
!macroend

;--------------------------------
; 界面

!define MUI_ICON          "${__FILEDIR__}\assets\rgs.ico"
!define MUI_UNICON        "${__FILEDIR__}\assets\rgs.ico"
!define MUI_ABORTWARNING
!define MUI_CUSTOMFUNCTION_GUIINIT "MyGUIInit"

; 品牌化页头（使用 png 资源生成的白底 header bitmap）
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP       "${__FILEDIR__}\assets\header.bmp"
!define MUI_HEADERIMAGE_BITMAP_NOSTRETCH
!define MUI_HEADERIMAGE_RIGHT

; 安装进度页
!define MUI_INSTFILESPAGE_PROGRESSBAR "smooth"

; 页面

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY

; 配置页（自定义）
Page custom ConfigCreate ConfigLeave

; 安装进度
!insertmacro MUI_PAGE_INSTFILES

; 完成页
Page custom FinishCreate

; 卸载页面

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

;--------------------------------
; 语言

!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

;--------------------------------
; 变量

Var MapPort        ; map-api 端口
Var MgrPort        ; manager 端口
Var WantService    ; "1"/"0"
Var WantShortcut   ; "1"/"0"
Var ErrFlag
Var VPort
Var VLabel
Var SvcErr
Var EnvExisted

; 控件句柄
Var hMapPort
Var hMgrPort
Var hChkSvc
Var hChkSc
Var hFontTitle
Var hFontBody

;--------------------------------
; 初始化

Function .onInit
  ; 单实例互斥
  System::Call 'kernel32::CreateMutexW(i 0, i 0, w "${APP_NAME}InstallerMutex") p .r0 ?e'
  Pop $0
  StrCmp $0 0 skip_mutex
    MessageBox MB_ICONEXCLAMATION "安装程序已在运行。"
    Abort
  skip_mutex:

  ; 默认配置值（与 .env 一致）
  StrCpy $MapPort "8080"
  StrCpy $MgrPort "6180"
  StrCpy $WantService "1"
  StrCpy $WantShortcut "1"

  ; 读取上次安装的值
  ReadRegStr $0 HKLM "Software\${APP_NAME}" "MapPort"
  ${If} $0 != ""
    StrCpy $MapPort $0
    ReadRegStr $0 HKLM "Software\${APP_NAME}" "MgrPort"
    StrCpy $MgrPort $0
    ReadRegStr $0 HKLM "Software\${APP_NAME}" "WantService"
    StrCpy $WantService $0
  ${EndIf}

  !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Function MyGUIInit
  InitPluginsDir
  ; 字体
  CreateFont $hFontTitle "Segoe UI" "16" "700"
  CreateFont $hFontBody  "Segoe UI" "10" "400"
FunctionEnd

;--------------------------------
; 配置页

Function ConfigCreate
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  !insertmacro MUI_HEADER_TEXT "服务配置" "设置两个服务的监听端口"

  ; 标题
  ${NSD_CreateLabel} 0 0 100% 24u "服务端口配置"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $hFontTitle 0

  ; map-api 端口
  ${NSD_CreateLabel} 0 36u 100% 16u "地图服务端口 (map-api)"
  Pop $0
  ${NSD_CreateText} 0 52u 80u 20u "$MapPort"
  Pop $hMapPort

  ; manager 端口
  ${NSD_CreateLabel} 0 82u 100% 16u "管理端端口 (manager)"
  Pop $0
  ${NSD_CreateText} 0 98u 80u 20u "$MgrPort"
  Pop $hMgrPort

  ; 说明
  ${NSD_CreateLabel} 0 128u 100% 60u "安装前请先运行本目录的 rgs-db-init.exe 完成数据库初始化（建库/扩展/初始数据）。$\n安装包不自动建库；若初始化时已生成 db.conf，安装时自动同步数据库配置到 .env。$\n首次安装随机生成 JWT 密钥，重装保留；数据库勿对所有 IP 开放。"
  Pop $0

  ; 选项
  ${NSD_CreateCheckbox} 0 196u 100% 16u "注册为 Windows 服务（开机自启，使用 NSSM）"
  Pop $hChkSvc
  ${If} $WantService == 1
    ${NSD_Check} $hChkSvc
  ${EndIf}

  ${NSD_CreateCheckbox} 0 216u 100% 16u "创建开始菜单快捷方式"
  Pop $hChkSc
  ${If} $WantShortcut == 1
    ${NSD_Check} $hChkSc
  ${EndIf}
FunctionEnd

Function ConfigLeave
  ; 采集控件
  ${NSD_GetText} $hMapPort $MapPort
  ${NSD_GetText} $hMgrPort $MgrPort
  ${NSD_GetState} $hChkSvc $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $WantService "1"
  ${Else}
    StrCpy $WantService "0"
  ${EndIf}
  ${NSD_GetState} $hChkSc $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $WantShortcut "1"
  ${Else}
    StrCpy $WantShortcut "0"
  ${EndIf}

  ; 端口校验
  StrCpy $ErrFlag 0
  StrCpy $VPort $MapPort
  StrCpy $VLabel "map-api"
  Call ValidatePort
  StrCpy $VPort $MgrPort
  StrCpy $VLabel "manager"
  Call ValidatePort
  ${If} $ErrFlag == 1
    Abort
  ${EndIf}

  ${If} $MapPort == $MgrPort
    MessageBox MB_ICONSTOP "两个服务端口不能相同（都是 $MapPort），请修改后继续。"
    Abort
  ${EndIf}

  ${If} $WantService == 1
    !ifndef HAVE_NSSM
      MessageBox MB_ICONEXCLAMATION "本安装包未找到 nssm.exe，无法注册 Windows 服务。$\n安装后可手动运行 start-manager.bat / start-mapserver.bat 启动服务。"
    !endif
  ${EndIf}
FunctionEnd

;--------------------------------
; 端口校验

Function ValidatePort
  ${If} $VPort == ""
    MessageBox MB_ICONSTOP "$VLabel 端口不能为空。"
    StrCpy $ErrFlag 1
    Return
  ${EndIf}
  StrCpy $R9 0
  ${Do}
    StrCpy $R7 $VPort 1 $R9
    ${If} $R7 == ""
      ${ExitDo}
    ${EndIf}
    ${If} $R7 < "0"
    ${OrIf} $R7 > "9"
      MessageBox MB_ICONSTOP "$VLabel 端口必须为纯数字：$VPort"
      StrCpy $ErrFlag 1
      Return
    ${EndIf}
    IntOp $R9 $R9 + 1
  ${Loop}
  ${If} $R9 > 5
    MessageBox MB_ICONSTOP "$VLabel 端口过长：$VPort"
    StrCpy $ErrFlag 1
    Return
  ${EndIf}
  IntOp $R8 $VPort + 0
  ${If} $R8 < 1
  ${OrIf} $R8 > 65535
    MessageBox MB_ICONSTOP "$VLabel 端口超出范围（1-65535）：$VPort"
    StrCpy $ErrFlag 1
  ${EndIf}
FunctionEnd

;--------------------------------
; 完成页

Function FinishCreate
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  !insertmacro MUI_HEADER_TEXT "安装完成" "rust-gisserver 已安装到系统"

  ${NSD_CreateLabel} 0 0 100% 24u "安装完成"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $hFontTitle 0

  StrCpy $1 "务必按以下顺序执行：$\n  ① 初始化数据库：运行 rgs-db-init.exe（Setup 不含 SQL，跳过会导致服务启动即崩溃）$\n  ② 安装服务：本次安装已完成$\n  ③ 配置 .env：打开 $INSTDIR\.env，核对 MANAGER_ / MAPSERVER_ 的 DB_HOST / DB_PORT / DB_PASSWORD$\n  ④ 重启服务：见下方命令$\n$\nmap-api : http://127.0.0.1:$MapPort/$\nmanager : http://127.0.0.1:$MgrPort/$\n安装位置: $INSTDIR"
  ${NSD_CreateLabel} 0 40u 100% 108u "$1"
  Pop $0
  SendMessage $0 ${WM_SETFONT} $hFontBody 0

  ${If} $WantService == 1
    ${NSD_CreateLabel} 0 152u 100% 40u "服务已注册并启动。改完 .env 必须重启服务：$\nnet stop mapserve & net stop map-manager & net start mapserve & net start map-manager$\n（或运行安装目录下的 restart_all.bat）"
    Pop $0
  ${Else}
    ${NSD_CreateLabel} 0 152u 100% 40u "未注册 Windows 服务。改完 .env 后，用 start-manager.bat / start-mapserver.bat 重启服务。"
    Pop $0
  ${EndIf}
FunctionEnd

;--------------------------------
; 安装区段

Section "InstallFiles" SEC_FILES
  SectionIn RO

  SetOutPath "$INSTDIR"
  SetOverwrite ifnewer

  ; 顶层文件：.env（密码 123456 已预置）+ 启动脚本
  ; .env 仅在不存在或为空时写入，避免覆盖用户已修改的配置
  StrCpy $EnvExisted "0"
  ${IfNot} ${FileExists} "$INSTDIR\.env"
    File "${SRC}\.env"
  ${Else}
    StrCpy $EnvExisted "1"
    ClearErrors
    FileOpen $0 "$INSTDIR\.env" r
    ${IfNot} ${Errors}
      FileRead $0 $1
      FileClose $0
      ${If} $1 == ""
        StrCpy $EnvExisted "0"
        DetailPrint ".env 为空，重新写入默认配置"
        SetOverwrite on
        File "${SRC}\.env"
        SetOverwrite ifnewer
      ${EndIf}
    ${EndIf}
  ${EndIf}
  File "${SRC}\start-manager.bat"
  File "${SRC}\start-mapserver.bat"
  ; 创建停止/重启脚本（WriteIniStr 在空 section/key 下不会写内容，改用 FileWrite）
  FileOpen $0 "$INSTDIR\stop_all.bat" w
  FileWrite $0 "@echo off$\r$\nnet stop ${SVC_MAP_NAME}$\r$\nnet stop ${SVC_MGR_NAME}$\r$\npause$\r$\n"
  FileClose $0
  FileOpen $0 "$INSTDIR\restart_all.bat" w
  FileWrite $0 "@echo off$\r$\nnet stop ${SVC_MAP_NAME}$\r$\nnet stop ${SVC_MGR_NAME}$\r$\nnet start ${SVC_MAP_NAME}$\r$\nnet start ${SVC_MGR_NAME}$\r$\npause$\r$\n"
  FileClose $0

  ; bin 目录（所有 exe + dll）
  CreateDirectory "$INSTDIR\bin"
  SetOutPath "$INSTDIR\bin"
  File "${SRC}\bin\*.exe"
  File "${SRC}\bin\*.dll"

  ; config 目录（递归）
  CreateDirectory "$INSTDIR\config"
  SetOutPath "$INSTDIR\config"
  File /r "${SRC}\config\*.*"

  ; web 目录（前端静态文件）
  CreateDirectory "$INSTDIR\web"
  SetOutPath "$INSTDIR\web"
  File /r "${SRC}\web\*.*"

  ; share\proj（PROJ 数据）
  CreateDirectory "$INSTDIR\share\proj"
  SetOutPath "$INSTDIR\share\proj"
  File "${SRC}\share\proj\*.*"

  ; data 目录
  CreateDirectory "$INSTDIR\data"
  SetOutPath "$INSTDIR\data"
  File /r "${SRC}\data\*.*"

  ; cache 目录（foyer 缓存 - 不复制占位文件，只创建空目录）
  CreateDirectory "$INSTDIR\cache"
  CreateDirectory "$INSTDIR\cache\foyer"

  ; logs 目录（空）
  CreateDirectory "$INSTDIR\logs"

  ; env 多语言配置目录（如果存在）
  ${IfNot} ${FileExists} "${SRC}\env"
  ${Else}
    CreateDirectory "$INSTDIR\env"
    SetOutPath "$INSTDIR\env"
    File /r "${SRC}\env\*.*"
  ${EndIf}

  ; NSSM
  !ifdef HAVE_NSSM
    CreateDirectory "$INSTDIR\tools"
    SetOutPath "$INSTDIR\tools"
    File "${NSSM_SRC}"
  !endif
SectionEnd

Section "Configure" SEC_CONFIG
  SectionIn RO

  ; 首次安装生成随机 JWT；重装保留，避免已有登录状态失效
  DetailPrint "生成部署配置（端口 / JWT 密钥）..."
  StrCpy $R9 "$TEMP\rgs-configure.ps1"
  FileOpen $0 $R9 w
  FileWrite $0 "$$p = '$INSTDIR\.env'$\r$\n"
  FileWrite $0 "$$c = [IO.File]::ReadAllText($$p)$\r$\n"
  FileWrite $0 "$$c = $$c -replace '(?m)^MAPSRV_PORT=.*$$', 'MAPSRV_PORT=$MapPort'$\r$\n"
  FileWrite $0 "$$c = $$c -replace '(?m)^MAPSERVER_MANAGER_URL=.*$$', 'MAPSERVER_MANAGER_URL=http://127.0.0.1:$MgrPort'$\r$\n"
  FileWrite $0 "function New-RgsKey {$\r$\n"
  FileWrite $0 "  $$b = New-Object byte[] 32$\r$\n"
  FileWrite $0 "  [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($$b)$\r$\n"
  FileWrite $0 "  return ($$b | ForEach-Object { $$_.ToString('x2') }) -join ''$\r$\n"
  FileWrite $0 "}$\r$\n"
  FileWrite $0 "$$jwtMatch = [regex]::Match($$c, '(?m)^MANAGER_JWT_SECRET=(.*)$$')$\r$\n"
  FileWrite $0 "$$oldJwt = if ($$jwtMatch.Success) { $$jwtMatch.Groups[1].Value.Trim() } else { '' }$\r$\n"
  FileWrite $0 "if ('$EnvExisted' -eq '1' -and $$oldJwt) { $$jwt = $$oldJwt } else { $$jwt = New-RgsKey }$\r$\n"
  FileWrite $0 "if ($$jwtMatch.Success) {$\r$\n"
  FileWrite $0 "  $$c = $$c -replace '(?m)^MANAGER_JWT_SECRET=.*$$', ('MANAGER_JWT_SECRET=' + $$jwt)$\r$\n"
  FileWrite $0 "} else {$\r$\n"
  FileWrite $0 "  $$c = $$c.TrimEnd() + [Environment]::NewLine + 'MANAGER_JWT_SECRET=' + $$jwt + [Environment]::NewLine$\r$\n"
  FileWrite $0 "}$\r$\n"
  FileWrite $0 "[IO.File]::WriteAllText($$p, $$c, [System.Text.UTF8Encoding]::new($$false))$\r$\n"
  FileWrite $0 "Write-Output '部署配置已生成'$\r$\n"
  FileClose $0
  nsExec::ExecToStack 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$R9"'
  Pop $0
  Pop $1
  Delete $R9
  ${If} $0 != 0
    DetailPrint "配置生成警告: $1"
  ${Else}
    DetailPrint "$1"
  ${EndIf}

  ; 读取安装程序同目录的 db.conf（rgs-db-init.exe 初始化成功后生成），
  ; 将数据库地址/端口/密码同步到 .env；找不到则保持默认并提示手工修改。
  DetailPrint "检查 db.conf（rgs-db-init 初始化产物）..."
  StrCpy $R9 "$TEMP\rgs-dbconf-sync.ps1"
  FileOpen $0 $R9 w
  FileWrite $0 "$$d = '$EXEDIR'$\r$\n"
  FileWrite $0 "$$i = '$INSTDIR\.env'$\r$\n"
  FileWrite $0 "$$conf = $$d.TrimEnd('\') + '\db.conf'$\r$\n"
  FileWrite $0 "if (-not (Test-Path $$conf)) {$\r$\n"
  FileWrite $0 "  Write-Output '未找到 db.conf：.env 保持默认密码 123456，请手工修改数据库地址与密码'$\r$\n"
  FileWrite $0 "  exit 0$\r$\n"
  FileWrite $0 "}$\r$\n"
  FileWrite $0 "$$kv = @{}$\r$\n"
  FileWrite $0 "Get-Content $$conf | ForEach-Object { $$j = $$_.IndexOf('='); if ($$j -gt 0) { $$kv[$$_.Substring(0,$$j).Trim()] = $$_.Substring($$j+1).Trim() } }$\r$\n"
  FileWrite $0 "if (-not ($$kv.ContainsKey('DB_HOST') -and $$kv.ContainsKey('DB_PORT') -and $$kv.ContainsKey('DB_PASSWORD'))) {$\r$\n"
  FileWrite $0 "  Write-Output 'db.conf 内容不完整，.env 保持默认，请手工修改'$\r$\n"
  FileWrite $0 "  exit 0$\r$\n"
  FileWrite $0 "}$\r$\n"
  FileWrite $0 "$$h = $$kv['DB_HOST']; $$pt = $$kv['DB_PORT']; $$pw = $$kv['DB_PASSWORD']$\r$\n"
  FileWrite $0 "$$c = [IO.File]::ReadAllText($$i)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MANAGER_DB_HOST=127.0.0.1', 'MANAGER_DB_HOST=' + $$h)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MAPSERVER_DB_HOST=127.0.0.1', 'MAPSERVER_DB_HOST=' + $$h)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MANAGER_DB_PORT=5432', 'MANAGER_DB_PORT=' + $$pt)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MAPSERVER_DB_PORT=5432', 'MAPSERVER_DB_PORT=' + $$pt)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MANAGER_DB_PASSWORD=123456', 'MANAGER_DB_PASSWORD=' + $$pw)$\r$\n"
  FileWrite $0 "$$c = $$c.Replace('MAPSERVER_DB_PASSWORD=123456', 'MAPSERVER_DB_PASSWORD=' + $$pw)$\r$\n"
  FileWrite $0 "[IO.File]::WriteAllText($$i, $$c, [System.Text.UTF8Encoding]::new($$false))$\r$\n"
  FileWrite $0 "Write-Output ('db.conf 已同步到 .env：DB_HOST=' + $$h + ' DB_PORT=' + $$pt)$\r$\n"
  FileClose $0
  nsExec::ExecToStack 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$R9"'
  Pop $0
  Pop $1
  Delete $R9
  ${If} $0 != 0
    DetailPrint "db.conf 同步警告: $1"
  ${Else}
    DetailPrint "$1"
  ${EndIf}
SectionEnd

Section "RegisterServices" SEC_SERVICE
  SectionIn RO
  !ifdef HAVE_NSSM
    ${If} $WantService == 1
      StrCpy $SvcErr 0

      ; nssm.exe 可能在安装过程中被杀毒软件隔离，先做存在性检查
      ${IfNot} ${FileExists} "$INSTDIR\tools\nssm.exe"
        DetailPrint "未找到 nssm.exe，跳过服务注册"
        MessageBox MB_ICONEXCLAMATION "未找到 $INSTDIR\tools\nssm.exe（可能被杀毒软件隔离）。$\n已跳过 Windows 服务注册，可手动运行 start-manager.bat / start-mapserver.bat。"
        StrCpy $SvcErr 1
        Goto svc_register_done
      ${EndIf}

      ; ---- mapserve (mapserve.exe) ----
      DetailPrint "注册服务 ${SVC_MAP_NAME} ..."
      !insertmacro RemoveService "${SVC_MAP_NAME}"
      !insertmacro NSSMLOG 'install "${SVC_MAP_NAME}" "$SYSDIR\cmd.exe"'
      ${If} $0 != 0
        DetailPrint "nssm install ${SVC_MAP_NAME} 失败（退出码 $0）"
        StrCpy $SvcErr 1
      ${Else}
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" DisplayName "mapserve"'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" Description "R GIS map engine (mapserve.exe), hosted by NSSM"'
        ; 启动命令：cmd /c start-mapserver.bat（bat 自动加载 .env 并设置 PROJ 环境）
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppParameters "/c start-mapserver.bat"'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppDirectory "$INSTDIR"'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" Start SERVICE_AUTO_START'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppStdout "$INSTDIR\logs\mapapi_out.log"'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppStderr "$INSTDIR\logs\mapapi_err.log"'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppAppendStdout true'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppExit Default Restart'
        !insertmacro NSSMLOG 'set "${SVC_MAP_NAME}" AppRestartDelay 5000'
        ; PROJ_DLL / PROJ_DATA 由 start-mapserver.bat 内部设置，无需 AppEnvironmentExtra
        DetailPrint "已注册 ${SVC_MAP_NAME}，发送启动命令..."
        !insertmacro NSSMLOG 'start "${SVC_MAP_NAME}"'
      ${EndIf}

      ; ---- map-manager ----
      DetailPrint "注册服务 ${SVC_MGR_NAME} ..."
      !insertmacro RemoveService "${SVC_MGR_NAME}"
      !insertmacro NSSMLOG 'install "${SVC_MGR_NAME}" "$SYSDIR\cmd.exe"'
      ${If} $0 != 0
        DetailPrint "nssm install ${SVC_MGR_NAME} 失败（退出码 $0）"
        StrCpy $SvcErr 1
      ${Else}
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" DisplayName "map-manager"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" Description "R GIS manager (manager.exe), hosted by NSSM"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppParameters "/c start-manager.bat"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppDirectory "$INSTDIR"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" Start SERVICE_AUTO_START'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppStdout "$INSTDIR\logs\manager_out.log"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppStderr "$INSTDIR\logs\manager_err.log"'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppAppendStdout true'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppExit Default Restart'
        !insertmacro NSSMLOG 'set "${SVC_MGR_NAME}" AppRestartDelay 5000'
        ; PROJ_DLL / PROJ_DATA 由 start-manager.bat 内部设置
        DetailPrint "已注册 ${SVC_MGR_NAME}，发送启动命令..."
        !insertmacro NSSMLOG 'start "${SVC_MGR_NAME}"'
      ${EndIf}

      svc_register_done:
      ${If} $SvcErr == 1
        MessageBox MB_ICONEXCLAMATION "部分 Windows 服务注册失败（详见安装日志）。$\n可手动运行 start-manager.bat / start-mapserver.bat 启动。"
      ${Else}
        DetailPrint "两个 Windows 服务已注册并发送启动命令（首次启动加载 PROJ 等运行库可能需 5~30 秒）。"
      ${EndIf}
    ${Else}
      DetailPrint "已取消注册 Windows 服务。"
    ${EndIf}
  !else
    DetailPrint "未打包 nssm.exe，跳过服务注册。"
  !endif
SectionEnd

Section "Shortcuts" SEC_SHORTCUTS
  SectionIn RO
  ${If} $WantShortcut == 1
    CreateDirectory "$SMPROGRAMS\${APP_NAME}"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\启动地图服务.lnk" "$INSTDIR\start-mapserver.bat"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\启动管理端.lnk" "$INSTDIR\start-manager.bat"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\停止所有服务.lnk" "$INSTDIR\stop_all.bat"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\重启所有服务.lnk" "$INSTDIR\restart_all.bat"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\卸载 ${APP_NAME}.lnk" "$INSTDIR\Uninstall.exe"
  ${EndIf}
SectionEnd

Section "-Post" SEC_POST
  ; 记录配置
  WriteRegStr   HKLM "Software\${APP_NAME}" "MapPort"   "$MapPort"
  WriteRegStr   HKLM "Software\${APP_NAME}" "MgrPort"   "$MgrPort"
  WriteRegStr   HKLM "Software\${APP_NAME}" "InstallDir" "$INSTDIR"
  WriteRegStr   HKLM "Software\${APP_NAME}" "WantService" "$WantService"

  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr   HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "DisplayName"     "${APP_NAME}"
  WriteRegStr   HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "DisplayVersion"  "${APP_VERSION}"
  WriteRegStr   HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "Publisher"       "${APP_PUBLISHER}"
  WriteRegStr   HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "InstallLocation" "$INSTDIR"
  WriteRegStr   HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "UninstallString" "$INSTDIR\Uninstall.exe"
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "NoRepair" 1
SectionEnd

;--------------------------------
; 卸载

Function un.onInit
  System::Call 'kernel32::CreateMutexW(i 0, i 0, w "${APP_NAME}UninstallMutex") p .r0 ?e'
  Pop $0
  StrCmp $0 0 skip_umutex
    MessageBox MB_ICONEXCLAMATION "卸载程序已在运行。"
    Abort
  skip_umutex:
  ReadRegStr $INSTDIR HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}" "InstallLocation"
  ${If} $INSTDIR == ""
    ReadRegStr $INSTDIR HKLM "Software\${APP_NAME}" "InstallDir"
  ${EndIf}
FunctionEnd

Section "Uninstall"
  ${If} $INSTDIR == ""
    StrCpy $INSTDIR "$PROGRAMFILES64\${APP_NAME}"
  ${EndIf}

  ; 1) 停止并删除服务（先 sc 停止轮询，避免 nssm stop 卡住）
  !insertmacro RemoveService "${SVC_MAP_NAME}"
  !insertmacro RemoveService "${SVC_MGR_NAME}"
  Sleep 800

  ; 2) 删除快捷方式
  Delete "$SMPROGRAMS\${APP_NAME}\*.lnk"
  RMDir  "$SMPROGRAMS\${APP_NAME}"

  ; 3) 删除程序文件（保留 logs/data/config/.env）
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\web"
  RMDir /r "$INSTDIR\share"
  RMDir /r "$INSTDIR\tools"
  RMDir /r "$INSTDIR\cache"
  RMDir /r "$INSTDIR\env"
  Delete "$INSTDIR\start-manager.bat"
  Delete "$INSTDIR\start-mapserver.bat"
  Delete "$INSTDIR\stop_all.bat"
  Delete "$INSTDIR\Uninstall.exe"

  MessageBox MB_ICONINFORMATION "已卸载程序组件。以下数据被保留：$\n  $INSTDIR\config$\n  $INSTDIR\data$\n  $INSTDIR\logs$\n  $INSTDIR\.env$\n$\n如需彻底删除，请手动移除 $INSTDIR。"

  ; 4) 注册表
  DeleteRegKey HKLM "Software\${APP_NAME}"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME}"
SectionEnd
