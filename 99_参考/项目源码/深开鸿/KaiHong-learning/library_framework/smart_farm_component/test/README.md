# Snap7 模拟PLC服务端 (snap7_mock_plc)

用于本地测试西门子S7协议插件通信功能的模拟PLC服务端工具。

## 概述

`snap7_mock_plc` 是一个独立的可执行程序，模拟西门子S7系列PLC设备的通信行为。无需真实PLC硬件，即可进行S7协议插件的开发和测试。

### 支持的功能

- ✅ S7协议通信（ISO-on-TCP，端口102）
- ✅ DB块数据读写
- ✅ M区（标志位）读写
- ✅ I区（输入）/ Q区（输出）读写
- ✅ CPU状态模拟（运行/停止）
- ✅ 交互式命令行操作
- ✅ 实时数据修改

## 编译

该程序作为 `smart_farm_component_target` 的一部分编译：

```bash
# 在OHOS编译环境中
./build.sh --product-name <product> --build-target smart_farm_component_target
```

编译产物：`out/<product>/kh_edgecomputing/kh_edgecomputing_thing_accessmanager_meta/snap7_mock_plc`

## 使用方法

### 启动服务端

```bash
# 默认监听所有网卡 (0.0.0.0:102)
./snap7_mock_plc

# 指定监听IP地址
./snap7_mock_plc 192.168.1.100

# 注意：端口102需要root权限
sudo ./snap7_mock_plc
```

### 启动界面

```
╔═══════════════════════════════════════════════════════════╗
║         Snap7 模拟PLC服务端 v1.0                          ║
║         用于西门子S7协议插件本地测试                      ║
╚═══════════════════════════════════════════════════════════╝

[INFO] 初始化数据区域...
[INFO] 启动服务器，监听地址: 0.0.0.0:102
[OK] 服务器启动成功！

预置测试数据:
  DB1.DBD0 (INT)  = 12345
  DB1.DBD4 (REAL) = 25.5
  DB1.DBX8.0 (BOOL) = true

输入 'help' 查看可用命令

PLC> 
```

## 命令参考

### 基本命令

| 命令 | 说明 |
|------|------|
| `help` / `h` | 显示帮助信息 |
| `status` / `s` | 显示服务器状态 |
| `list` / `l` | 列出所有已注册的数据区域 |
| `clear` / `c` | 清屏 |
| `quit` / `q` / `exit` | 退出程序 |

### 数据操作

#### 设置数据

```bash
# 设置整数值
PLC> set db1 0 int 12345
[OK] DB1.DBD0 = 12345

# 设置浮点值
PLC> set db1 4 real 3.14
[OK] DB1.DBD4 = 3.14

# 设置布尔值
PLC> set db1 8 bool true
[OK] DB1.DBX8.0 = true
```

#### 读取数据

```bash
# 读取整数值
PLC> get db1 0 int
DB1.DBD0 = 12345

# 读取浮点值
PLC> get db1 4 real
DB1.DBD4 = 3.14

# 读取布尔值
PLC> get db1 8 bool
DB1.DBX8.0 = true
```

#### 显示原始数据

```bash
# 显示DB1从偏移0开始的20字节
PLC> dump db1 0 20

DB1 [0 - 19]:
0000: 00 00 30 39 40 48 f5 c3 01 00 00 00 00 00 00 00
0010: 00 00 00 00
```

### DB块管理

```bash
# 添加DB块（DB2，100字节）
PLC> adddb 2 100
[OK] 已添加 DB2，大小: 100 字节

# 删除DB块
PLC> deldb 2
[OK] 已删除 DB2
```

### PLC控制

```bash
# 设置CPU为运行状态
PLC> run
[OK] CPU状态已设置为: 运行

# 设置CPU为停止状态
PLC> stop
[OK] CPU状态已设置为: 停止
```

## 测试示例

### 场景1：基本读写测试

**终端1 - 启动模拟PLC：**
```bash
$ sudo ./snap7_mock_plc
[OK] 服务器启动成功！
PLC> set db1 0 int 9999
[OK] DB1.DBD0 = 9999
```

**终端2 - 使用插件连接：**
```cpp
// 插件代码
Snap7Adapter& adapter = Snap7Adapter::GetInstance();
adapter.Connect("127.0.0.1", 0, 1);

int32_t value;
adapter.ReadInt32(1, 0, value);  // value = 9999
```

### 场景2：模拟数据变化

```bash
# 模拟温度传感器数据变化
PLC> set db1 4 real 25.0
PLC> set db1 4 real 26.5
PLC> set db1 4 real 28.0
```

### 场景3：模拟PLC状态

```bash
# 模拟PLC停止
PLC> stop

# 插件会检测到PLC状态变化，触发 PlcStatusChanged 事件

# 恢复运行
PLC> run
```

## 数据地址说明

### S7地址格式

| 地址 | 说明 | 示例 |
|------|------|------|
| DB1.DBD0 | DB1的双字（4字节），偏移0 | 整数/浮点 |
| DB1.DBW0 | DB1的字（2字节），偏移0 | 短整数 |
| DB1.DBB0 | DB1的字节，偏移0 | 字节 |
| DB1.DBX0.0 | DB1的位，字节0位0 | 布尔 |

### 默认数据区域

| 区域 | 大小 | 说明 |
|------|------|------|
| DB1 | 2000字节 | 默认数据块（覆盖生长灯地址 0x652=1618） |
| M区 | 256字节 | 标志位 |
| I区 | 128字节 | 输入映像 |
| Q区 | 128字节 | 输出映像 |

## 故障排除

### 端口被占用

```
[ERROR] 服务器启动失败！
        请检查端口102是否被占用
```

**解决方案：**
```bash
# 查看端口占用
netstat -tlnp | grep 102

# 结束占用进程或使用其他端口
```

### 权限不足

```
[ERROR] 服务器启动失败！
        是否有足够权限（可能需要sudo）
```

**解决方案：**
```bash
sudo ./snap7_mock_plc
```

### 客户端连接失败

检查事项：
1. 防火墙是否开放102端口
2. IP地址是否正确
3. 机架号/槽号是否匹配（默认 rack=0, slot=1）

## 技术规格

- **协议**: S7 over ISO-on-TCP
- **端口**: 102 (IANA标准S7通信端口)
- **支持的PLC型号模拟**: S7-300/400/1200/1500
- **最大连接数**: 256
- **数据区大小限制**: 取决于可用内存

## 相关文件

- `snap7_mock_server.h` - 模拟服务端头文件
- `snap7_mock_server.cpp` - 模拟服务端实现
- `main.cpp` - 程序入口和命令行交互
