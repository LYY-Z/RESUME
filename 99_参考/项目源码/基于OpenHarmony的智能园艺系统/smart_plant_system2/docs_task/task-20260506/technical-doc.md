# 系统重构技术文档 - 智慧植物系统 v2.0

## 一、前端布局与样式重构思路 (UI/UX)

针对 "主页面的比例不对,放大缩小之后变形" 以及 "页面越来越长" 的问题，我们对 CSS 架构进行了彻底的重构：

### 1. 固定全屏布局 (Fixed Fullscreen Layout)
移除了原先会导致页面无限延长的流式布局，采用了严格的 Viewport 限制：
- **全局设限**：`html, body { height: 100%; overflow: hidden; margin: 0; }`。锁定视口，禁止整个页面出现滚动条。
- **弹性容器**：主入口 `.container` 设为 `flex-direction: column; height: 100vh;`。
- **栅格系统**：主展示区 `main.dashboard` 采用 CSS Grid 布局 `grid-template-columns: 240px 1fr 268px;`，左中右三栏结构清晰。

### 2. 局部受控滚动 (Scoped Internal Scrolling)
为了避免 `SYSTEM LOGS` (日志) 变长把 `AI INTERFACE` (侧边栏) 撑爆：
- 采用 **Flex 收缩技术**：为容器父级设置 `min-height: 0;`。
- 所有可能长高的区块（如聊天记录、决策反馈）均设置 `flex: 1; overflow-y: auto;`。
- 效果：即使产生 1000 条日志，也只会在限定区块内滚动，完全不影响外层布局。

### 3. 数据可视化区域 (VISUAL FEED) 增强
- **图片自适应**：设置 `object-fit: cover; aspect-ratio: 4/3;`，确保 RK3588 传回的病害大图在被限制高度的小框内能等比缩放且不变形。
- **无缝衔接**：通过缩小 `gap` 并调整网格配比，让 VISUAL FEED 与 AI INTERFACE 视觉上靠在一起，紧凑且专业。

### 4. Agent Lab 对比直观化
增加 `agent-lab.html` 及 `agent-lab.js` 的专有样式：
- 采用 **双列并排对比布局**，实现真正的左右分栏同步渲染。
- 新增 **路由节点动画** (`route-step`)：当数据流入时，对应被激活的智能体（如 Sensing、Care 等）会亮起并产生霓虹闪烁效果，直观展现多智能体流转过程。
- 底部增设 **指标数据栏**（Metrics Bar），明确对比新旧系统的 "LLM 调用次数" 和 "跳过率(Skip Rate)"。

---

## 二、后端多智能体逻辑修复

系统先前存在 "新旧系统都只停留在第一阶段" 且 "状态不同步" 的问题：

### 1. 多智能体管道修复与 `agent_skip` 协议
- 完善 `plant_graph.py` 中的降级分支策略。即便 LangGraph 不可用（如无密钥），系统也会依据数据触发软阈值（Care/Alert）来表现代理决策。
- 添加 **`agent_skip` 状态下发**：当 Sensing 和 Supervisor 认定当前状态均为正常时，向前端广播 `{"type": "agent_skip", "data": {"reason": "阈值未触发"}}`，前端展示 "⏭ SKIP: 状态正常"，解释为何不调用 LLM。

### 2. 数据与指令安全 (Execution Agent)
执行节点通过 `rule_engine.validate_llm_commands()` 对所有生成的控制指令做了白名单和时长锁死，确保设备安全。

---

## 三、真实环境连续模拟 (Data Simulation)

之前 "模拟数据不是乱来的,要符合实际的环境变化规律" 的需求得不到满足，导致数据剧烈跳变。

### 1. 物理环境建模 (`simulate_dual.py` 重构)
引入 `EnvironmentModel` 类接管数据生成，抛弃了单纯的 `random.uniform()`，引入真实的时序演变体系：
- **时钟自增**：定义 `self.time_of_day`，按固定步长递增模拟真实时间流逝。
- **温度-光照的日夜更替**：光照和温度在 6:00 到 18:00 呈正弦曲线（Sine Wave）升降，中午最高。
- **湿度-温度负相关**：随着温度升高，空气湿度在算法中对应降低。
- **土壤水分蒸发**：基于当前光照和温度，动态计算 `evaporation_rate` (蒸发率)，实现土壤湿度的连续自然下降 (`self.soil_moisture -= evaporation_rate`)。
- **单例数据源**：确保新系统和旧系统消费的是内存里的同一份真实模型产生的数据，达到完美对齐。

---

## 四、启动与使用指南
完整的启动教程、测试手法已抽取为专版文档：
- **运维与启动指南**：参见同目录的 `startup-guide.md` 
- **系统验证与测试**：参见同目录的 `test-methods.md` 
