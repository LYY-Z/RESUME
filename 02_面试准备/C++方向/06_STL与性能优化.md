# C++ 方向 · 06 · STL 与性能优化

> **覆盖简历条目**：STL 容器选型、缓存局部性优化、性能剖析（perf/gprof）
> **难度**：⭐⭐⭐ 中高频考点，容器/迭代器必问

---

## 目录

- [一、常用容器与时间复杂度](#一常用容器与时间复杂度)
- [二、迭代器](#二迭代器)
- [三、算法库](#三算法库)
- [四、容器选型指南](#四容器选型指南)
- [五、性能优化技术](#五性能优化技术)
- [六、性能剖析工具](#六性能剖析工具)
- [七、面试高频问答](#七面试高频问答)

---

## 一、常用容器与时间复杂度

### 1.1 顺序容器

```cpp
#include <vector>
#include <deque>
#include <list>
#include <array>

// std::vector：连续内存，随机访问 O(1)，尾部插入/删除均摊 O(1)
// 中间插入/删除 O(n)（需要移动元素）
std::vector<int> v;
v.reserve(1000);      // 预分配容量（避免频繁扩容/拷贝）
v.push_back(42);      // O(1)
v.insert(v.begin(), 1);  // O(n) 慎用！
v.erase(v.begin());   // O(n)
// 扩容机制：容量不够时，分配新空间（通常2倍），拷贝所有元素
// 注意：扩容后所有迭代器/指针/引用失效！

// std::deque：双端队列，两端插入/删除 O(1)，随机访问 O(1)
// 分段连续内存，不支持 reserve，比 vector 多一次间接寻址
std::deque<int> dq;
dq.push_front(1);  // O(1)
dq.push_back(2);   // O(1)

// std::list：双向链表，任意位置插入/删除 O(1)（已有迭代器时）
// 不支持随机访问，缓存局部性差，小对象性能通常不如 vector
std::list<int> lst;
auto it = lst.begin();
lst.insert(it, 42);  // O(1)

// std::array：固定大小数组，栈上分配，没有动态分配开销
std::array<int, 10> arr;
arr.fill(0);
arr[5] = 42;  // 运行时越界检查：arr.at(5)
```

### 1.2 关联容器

```cpp
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

// std::map：红黑树实现，有序，insert/find/erase O(log n)
std::map<std::string, int> joint_map;
joint_map["shoulder"] = 90;
joint_map["elbow"]    = 45;
auto it = joint_map.find("shoulder");  // O(log n)
if (it != joint_map.end()) {
    it->second += 1;  // 修改值
}

// std::unordered_map：哈希表，平均 O(1) 的 find/insert
// 最坏 O(n)（全部哈希冲突），不有序
std::unordered_map<std::string, int> uhm;
uhm.reserve(100);     // 预分配桶（减少 rehash）
uhm["key"] = 42;
uhm.count("key");     // 1 或 0（比 find 简洁）

// 什么时候用 map vs unordered_map：
// - 需要有序遍历 → map
// - 只需要查找，追求速度 → unordered_map
// - 键是自定义类型，难以写哈希函数 → map（只需 operator<）

// std::set / unordered_set：和 map/unordered_map 类似，但只存键
std::set<int> s = {3, 1, 4, 1, 5};  // 自动去重、有序：{1, 3, 4, 5}
s.insert(2);
s.erase(4);
```

### 1.3 容器适配器

```cpp
#include <stack>
#include <queue>
#include <priority_queue>

// std::stack（默认用 deque 实现）：LIFO
std::stack<int> stk;
stk.push(1); stk.push(2);
int top = stk.top();  // 2（不弹出）
stk.pop();            // 弹出

// std::queue（默认用 deque 实现）：FIFO
std::queue<int> q;
q.push(1); q.push(2);
int front = q.front();  // 1
q.pop();

// std::priority_queue（默认最大堆）
std::priority_queue<int> pq;
pq.push(3); pq.push(1); pq.push(4);
std::cout << pq.top() << "\n";  // 4（最大）

// 最小堆：
std::priority_queue<int, std::vector<int>, std::greater<int>> min_pq;
```

---

## 二、迭代器

```cpp
// 迭代器类别（决定可用的操作和算法）：
// InputIterator  → 只能向前读（单次遍历）
// ForwardIterator → 可以多次向前读
// BidirectionalIterator → 可以向前向后（list, map）
// RandomAccessIterator → 支持 +n, -n, [], < 比较（vector, deque, array）

// 迭代器失效规则（重要！）
std::vector<int> v = {1, 2, 3, 4};
auto it = v.begin() + 2;  // 指向 3

v.push_back(5);  // 如果触发扩容，it 失效（悬空）！
// v.reserve(100) 后 push_back 不扩容，it 有效

v.insert(v.begin(), 0);  // 插入点及之后的迭代器失效
v.erase(v.begin());      // 擦除点及之后的迭代器失效

// 正确的删除循环（避免迭代器失效）
std::vector<int> nums = {1, 2, 3, 4, 5};

// 方法1：erase 返回下一个有效迭代器
for (auto it = nums.begin(); it != nums.end(); ) {
    if (*it % 2 == 0) {
        it = nums.erase(it);  // erase 返回下一个，不要 ++it
    } else {
        ++it;
    }
}

// 方法2：erase-remove 惯用法（更高效）
nums.erase(
    std::remove_if(nums.begin(), nums.end(), [](int x) { return x % 2 == 0; }),
    nums.end()
);
```

---

## 三、算法库

```cpp
#include <algorithm>
#include <numeric>

std::vector<int> v = {3, 1, 4, 1, 5, 9, 2, 6};

// 排序
std::sort(v.begin(), v.end());                           // 默认升序
std::sort(v.begin(), v.end(), std::greater<int>());      // 降序
std::sort(v.begin(), v.end(), [](int a, int b) {
    return std::abs(a) < std::abs(b);  // 按绝对值排序
});

// 查找
auto it = std::find(v.begin(), v.end(), 5);
auto it2 = std::find_if(v.begin(), v.end(), [](int x) { return x > 4; });

// 二分查找（需要已排序）
std::sort(v.begin(), v.end());
bool found = std::binary_search(v.begin(), v.end(), 4);
auto lower = std::lower_bound(v.begin(), v.end(), 4);  // 第一个 >= 4 的位置
auto upper = std::upper_bound(v.begin(), v.end(), 4);  // 第一个 > 4 的位置

// 变换
std::vector<int> result(v.size());
std::transform(v.begin(), v.end(), result.begin(), [](int x) { return x * 2; });

// 聚合
int sum = std::accumulate(v.begin(), v.end(), 0);
int max = *std::max_element(v.begin(), v.end());

// 在你的控制代码中：
std::vector<double> joint_angles = {0.1, 0.2, -0.3, 0.4};
// 限幅：所有关节角度限制在 [-π, π]
std::transform(joint_angles.begin(), joint_angles.end(), joint_angles.begin(),
    [](double a) { return std::clamp(a, -M_PI, M_PI); });
```

---

## 四、容器选型指南

```
问题1：需要随机访问（index）吗？
  → 是：vector 或 array（连续内存，最快）
  → 否：根据其他需求选择

问题2：主要操作是什么？
  → 尾部增删：vector（最优）
  → 两端增删：deque
  → 任意位置增删（有迭代器）：list（但缓存局部性差）
  → 频繁查找：unordered_map（O(1) 平均）

问题3：需要有序吗？
  → 需要按键有序遍历：map/set（红黑树）
  → 不需要有序，只需快速查找：unordered_map/set（哈希表）

经验法则（你的机器人代码）：
- 关节角度数组、时间序列：vector（连续内存 + SIMD 友好）
- CAN 消息 ID → 回调函数：unordered_map
- 任务调度队列：priority_queue
- 电机 ID 集合（查找存在性）：unordered_set
- 按关节名有序打印状态：map
```

---

## 五、性能优化技术

### 5.1 缓存局部性

```cpp
// 内存访问模式对性能影响巨大
// L1 缓存 ~4ns，L2 ~12ns，L3 ~40ns，内存 ~100ns
// 尽量让访问模式顺序，减少缓存 miss

// 行优先 vs 列优先（矩阵乘法示例）
const int N = 1000;
double a[N][N], b[N][N], c[N][N];

// 低效（列优先访问 b，缓存 miss 严重）
for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++)
        for (int k = 0; k < N; k++)
            c[i][j] += a[i][k] * b[k][j];  // b[k][j] 跨行访问，miss 率高

// 高效（交换 j/k 循环，顺序访问）
for (int i = 0; i < N; i++)
    for (int k = 0; k < N; k++)
        for (int j = 0; j < N; j++)
            c[i][j] += a[i][k] * b[k][j];  // 内层 j 循环：b[k][j] 顺序访问

// 结构体数组（AoS）vs 数组结构体（SoA）
// 你的 AIRS 机械臂：7 自由度，控制循环只用位置和速度

struct JointAoS {  // 数组结构体（AoS）
    double position;
    double velocity;
    double torque;   // 控制循环不用，但每次读 position 时也把 torque 加载进缓存（浪费）
};
JointAoS joints[7];

struct JointsSoA {  // 结构体数组（SoA）
    double positions[7];  // 控制循环只读这里，连续内存，缓存高效
    double velocities[7];
    double torques[7];    // 不用时不加载
};
JointsSoA joints_soa;
// SIMD 指令可以一次处理 4 个 double（256-bit AVX2），SoA 格式是前提
```

### 5.2 移动语义减少拷贝

```cpp
// 返回值优化（RVO/NRVO）：编译器直接在调用方的内存构造返回值
std::vector<int> make_vector() {
    std::vector<int> result;
    result.reserve(1000);
    for (int i = 0; i < 1000; i++) result.push_back(i);
    return result;  // 编译器通常启用 NRVO，直接构造在调用方，零拷贝
}

// 不需要手动 std::move 返回值（会阻止 NRVO！）
// 错误：
std::vector<int> bad_make() {
    std::vector<int> result = {...};
    return std::move(result);  // 阻止了 NRVO，反而可能更慢
}
// 正确：直接 return result;，让编译器做 NRVO
```

---

## 六、性能剖析工具

```bash
# 编译时加调试符号（不加无法看函数名）
g++ -O2 -g my_program.cpp -o my_program

# perf（Linux 性能剖析，你的 RK3588 上可用）
# 采样程序的 CPU 时间分布
perf record -g ./my_program  # -g 记录调用栈
perf report                   # 交互式查看热点

# 输出示例：
# Overhead  Command  Symbol
#   45.2%    my_prog  matrix_multiply()  ← 热点函数
#   30.1%    my_prog  sensor_processing()
#    8.7%    my_prog  __memmove_avx2     ← 很多内存拷贝？

# gprof（GCC 内置剖析器）
g++ -pg -O2 my_program.cpp -o my_program
./my_program
gprof my_program gmon.out > analysis.txt

# Valgrind callgrind（更精确，但更慢）
valgrind --tool=callgrind ./my_program
callgrind_annotate callgrind.out.* | head -50

# 手动计时（快速定位）
auto t0 = std::chrono::high_resolution_clock::now();
expensive_function();
auto t1 = std::chrono::high_resolution_clock::now();
auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1-t0).count();
std::cout << "Cost: " << us << " us\n";
```

---

## 七、面试高频问答

---

**Q1：vector 扩容时发生了什么？为什么扩容因子是2（或1.5）？**

A：当 size == capacity 时，push_back 触发扩容：
1. 申请新的更大内存块（通常是当前容量 * 2）
2. 把所有元素移动（C++11后是移动，旧元素有移动构造函数时）/拷贝到新内存
3. 释放旧内存
4. 所有迭代器、指针、引用失效

均摊复杂度分析：每次扩容 2 倍，n 次 push_back 的总拷贝次数 ≈ 1+2+4+...+n = 2n，均摊 O(1)。如果每次只+1，则总拷贝次数为 O(n²)。因子 1.5（libstdc++ MSVC 用此）会稍微节省内存但扩容更频繁；因子 2（GNU libstdc++/Clang）性能更好但内存浪费更多。

---

**Q2：map 和 unordered_map 的区别？什么时候各用哪个？**

A：
- `map`：红黑树，有序（按键的 < 运算符排列），所有操作 O(log n)，内存按需分配（节点）
- `unordered_map`：哈希表，无序，平均 O(1) 查找/插入，最坏 O(n)（所有键哈希碰撞），需要哈希函数和相等比较函数

选择原则：
- 需要按键顺序遍历（如打印所有关节按名称排序）→ map
- 高频查找，键是 string/int，不需要排序 → unordered_map（快 3-10 倍）
- 键是自定义类型，不好写哈希函数 → map（只需 operator<）

---

**Q3：如何实现一个线程安全的单例模式？**

A：C++11 之后，局部静态变量初始化是线程安全的（标准保证）：

```cpp
class Singleton {
public:
    static Singleton &instance() {
        static Singleton inst;  // C++11 起，保证只初始化一次，线程安全
        return inst;
    }
    
private:
    Singleton() = default;
    Singleton(const Singleton &) = delete;
    Singleton &operator=(const Singleton &) = delete;
};
```

旧的 double-checked locking（C++11 前有 bug）已不推荐。

---

**Q4：如何优化一个热点循环的性能？**

A：步骤：
1. 先用 perf/gprof 确认这是热点（不要过早优化）
2. **算法优化**：O(n²) → O(n log n)，效果最大
3. **减少内存分配**：预 reserve，对象池，避免循环内 new
4. **提高缓存局部性**：顺序访问内存，SoA 数据布局
5. **移动语义**：容器中存对象时用移动而非拷贝
6. **编译器优化**：`-O2` 或 `-O3`，`-march=native`（允许用 AVX2 等指令）
7. **SIMD**：向量化计算（通常编译器自动做，SoA 格式有助）

你在 AIRS 项目中：把 120ms 的推理延迟优化到 35ms：
- INT8 量化（精度损失 < 1%，速度 4x）
- RKNN 并行流水线（输入预处理 + 推理 + 后处理并行）
- V4L2 MMAP 零拷贝（去掉摄像头数据的 memcpy）

---

## 推荐学习资源

| 资料 | 说明 |
|---|---|
| 《Effective STL》Scott Meyers | STL 50 条最佳实践 |
| cppreference.com/containers | 所有容器复杂度参考 |
| 《Computer Systems: A Programmer's Perspective》| 缓存/内存层次深度讲解 |
| perf 官方 wiki | perf.wiki.kernel.org |
