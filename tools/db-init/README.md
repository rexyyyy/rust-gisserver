# rust-gisserver 数据库初始化工具（rgs-db-init）

Windows 下在安装服务之前，用这个 GUI 工具完成「建库 + 启用 PostGIS + 导入初始数据」。

## 为什么是独立工具

`rust-gisserver_Setup.exe` 只负责装服务、前端、配置与 NSSM 注册，不碰数据库。
数据库由用户自行安装 PostgreSQL 16 + PostGIS，再由本工具完成初始化。

工具通过 Qt SQL（`qsqlpsql.dll`，即 libpq）**直连 PostgreSQL**，
不依赖 PowerShell、psql.exe 或任何外部脚本：

1. 连接 `postgres` 维护库，检查目标库是否存在，缺则
   `CREATE DATABASE ... ENCODING 'UTF8' TEMPLATE template0`
2. 连接目标库，依次 `CREATE EXTENSION IF NOT EXISTS postgis` 与
   `CREATE EXTENSION IF NOT EXISTS postgis_topology`（拓扑）。
   **创建失败时解析 PostgreSQL 返回信息给出分析**：
   - `could not open extension control file` → 服务器未装 PostGIS 或版本与 PG 不匹配，
     提示安装匹配版本（Stack Builder / EnterpriseDB Binaries）
   - `permission denied` / `must be superuser` → 提示改用超级用户
   - `out of shared memory` → 提示调大 shared_preload_libraries / max_locks_per_transaction
   - 其他错误 → 原文展示并提示按日志排查
3. 内置 SQL 拆分器逐条执行 `system.sql` 与 `map.sql`
   （正确处理单引号字符串、行注释/块注释、`$$ ... $$` dollar-quote）
4. 执行后自动验证：postgis / postgis_topology 扩展版本 + public 下业务表数量，
   任一缺失即报验证失败并指明缺哪个

## 初始化状态检测与更新模式

「检测状态」按钮（以及测试连接成功后自动触发）会判断目标库的初始化状态，
依据三重判据：public 业务表数量、`sys_menu` 行数（system.sql 的种子数据）、
PostGIS 扩展是否存在：

| 状态 | 徽章 | 主按钮 |
| --- | --- | --- |
| 目标库不存在 | 库不存在 · 可初始化 | 初始化数据库 |
| 库存在但无业务表 | 未初始化 | 初始化数据库 |
| 有表但 `sys_menu` 无数据 | 部分初始化 | 继续初始化 |
| `sys_menu` 有数据 | 已初始化 · 仅可更新 | **更新数据库** |

**已初始化的数据库不允许再次"初始化"**：主按钮自动变为「更新数据库」，
确认后进入更新模式——不建库、不清空任何已有数据，只幂等重跑两份 SQL
（用于结构/字典升级），跑完自动刷新状态徽章并写 `db.conf`。

脚本幂等（`create table if not exists` / `on conflict do nothing`），
失败即停在出错语句并给出完整错误，修完可直接重跑。

## 功能

- 输入主机 IP、端口、用户名、密码、数据库名，支持远程数据库
- 「测试连接」：直连验证连通性与口令
- 「初始化数据库」：建库 → PostGIS 扩展 → 导入初始数据 → 自动验证
- 语言下拉：中文执行 `system.sql` / `map.sql`，英文执行 `*.en_US.sql`（二选一）
- 全过程日志可视化，成功/失败明确提示
- 成功后在 exe 同目录写出 `db.conf`（HOST/PORT/USER/NAME/PASSWORD），
  供 Setup.exe 读取，用户不必输两次密码

## SQL 初始数据审计结论（2026-12-08）

三份 SQL（`system.sql` / `map.sql` 及对应 `*.en_US.sql`）已审计：

- **无二进制数据**：无 `bytea` 列、无 `geometry`/`geography` 空间列、无 base64/hex 长字面量
- **无实际图层数据**：`sys_published_layer` 的 `meta`/`service_doc`/`grid`（jsonb）
  与 `sys_sld` 的 `sld_content`（SLD XML 文本）均只有表结构，无 INSERT 初始数据，
  全部是运行期由 manager/map-api 写入
- INSERT 初始数据全部是管理/业务配置：菜单、角色-菜单、通知公告、引擎（sys_engine）、
  工作区（sys_workspace）、字典、参数配置

## 目录结构（交付时）

```
rust-gisserver-0.8.2/
├─ 0-安装PostgreSQL与PostGIS.pdf
├─ 1-数据库初始化工具/
│  ├─ rgs-db-init.exe
│  ├─ （Qt 运行库：*.dll、platforms\、sqldrivers\、styles\ 等，与 exe 同目录）
│  ├─ db.conf                  ← 初始化成功后自动生成
│  └─ sql/
│     ├─ 01-init-database.sql  ← 保留作命令行备用，GUI 不使用
│     ├─ system.sql / map.sql
│     └─ system.en_US.sql / map.en_US.sql
├─ 2-rust-gisserver_Setup.exe
```

工具默认找 exe 同目录的 `sql\`（先找 `system.sql` 定位），也支持手动浏览指定目录。

## 构建

环境：Qt 6.8.3（`D:\Qt6.8\6.8.3\msvc2022_64`）+ VS2022 Build Tools + CMake。

```bat
cd tools\db-init
build.bat
```

产物：`build3\rgs-db-init.exe`，已由 `windeployqt` 带上 Qt 运行库与 `sqldrivers\qsqlpsql.dll`。
把 exe 和同目录的 Qt DLL / `platforms\` / `sqldrivers\` 一起拷到交付目录的
`1-数据库初始化工具\`，再把 `installscript\sql\*` 放到该目录的 `sql\` 子目录即可。

`build\`、`build2\` 是历史失败产物，可手工删除；`_*.py` 是构建/冒烟/审计辅助脚本，交付时不打包。

## 命令行等价方式（不需要 GUI 时）

GUI 不再依赖 ps1；命令行方式仍可用旧版 ps1 脚本（需 psql）：

```powershell
$env:RGS_DB_PASSWORD = "123456"
powershell -ExecutionPolicy Bypass -File sql\init_all.ps1 -DBHost 127.0.0.1 -Port 5432 -DBUser postgres -DBName mapserver-manager
```
