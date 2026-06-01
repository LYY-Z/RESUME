# LeetCode Hot 100 完整题解

> 面向嵌入式/C++开发岗位的算法专项训练  
> 涵盖 LeetCode 热题 100 全部题目，按题型分类，附完整 C++ 题解、思路解析与复杂度分析  
> 建议学习顺序：先看题目 → 自己思考 10 分钟 → 看解题思路 → 手写代码 → 对照参考答案

---

## 目录

- [📑 目录](#目录)
- [一、哈希表（3 题）](#一哈希表3题)
- [二、双指针（4 题）](#二双指针4题)
- [三、滑动窗口（2 题）](#三滑动窗口2题)
- [四、子串技巧（3 题）](#四子串技巧3题)
- [五、普通数组（5 题）](#五普通数组5题)
- [六、矩阵（4 题）](#六矩阵4题)
- [七、链表（14 题）](#七链表14题)
- [八、二叉树（15 题）](#八二叉树15题)
- [九、图论（4 题）](#九图论4题)
- [十、回溯（8 题）](#十回溯8题)
- [十一、二分查找（6 题）](#十一二分查找6题)
- [十二、栈（5 题）](#十二栈5题)
- [十三、堆（优先队列）（3 题）](#十三堆优先队列3题)
- [十四、贪心算法（4 题）](#十四贪心算法4题)
- [十五、动态规划（10 题）](#十五动态规划10题)
- [十六、多维动态规划（5 题）](#十六多维动态规划5题)
- [十七、技巧题（5 题）](#十七技巧题5题)
- [附录：嵌入式面试算法考察重点](#附录嵌入式面试算法考察重点)

---

## 一、哈希表（3 题）

> **核心思想**：用哈希表以 O(1) 时间代替 O(n) 线性查找，以空间换时间。
> **C++ 工具**：`unordered_map<K,V>`（哈希映射）、`unordered_set<V>`（哈希集合）

---

### 1. 两数之和 【简单】

**题目**：给定整数数组 nums 和目标值 target，返回两个数之和等于 target 的下标。

```
输入：nums = [2,7,11,15], target = 9
输出：[0,1]（因为 nums[0]+nums[1]=2+7=9）
```

**解题思路**：
- 暴力：两层循环，O(n²)
- 哈希表（最优）：遍历时，记录"我已经见过哪些数"，对于当前数 x，找 target-x 是否见过

```cpp
class Solution {
public:
    vector<int> twoSum(vector<int>& nums, int target) {
        unordered_map<int, int> seen;  // 值 → 下标
        for (int i = 0; i < nums.size(); i++) {
            int complement = target - nums[i];
            if (seen.count(complement)) {
                return {seen[complement], i};  // 找到了
            }
            seen[nums[i]] = i;  // 记录当前数
        }
        return {};  // 题目保证有解，不会到这里
    }
};
```

**复杂度**：时间 O(n)，空间 O(n)

---

### 2. 字母异位词分组 【中等】

**题目**：给定字符串数组，将字母异位词（字母相同但顺序不同）分在一组。

```
输入：strs = ["eat","tea","tan","ate","nat","bat"]
输出：[["bat"],["nat","tan"],["ate","eat","tea"]]
```

**解题思路**：
- 字母异位词的特征：排序后字符串相同
- 以排序后的字符串为 key，建立哈希表分组

```cpp
class Solution {
public:
    vector<vector<string>> groupAnagrams(vector<string>& strs) {
        unordered_map<string, vector<string>> groups;
        for (const string& s : strs) {
            string key = s;
            sort(key.begin(), key.end());  // 排序作为 key
            groups[key].push_back(s);
        }
        vector<vector<string>> result;
        for (auto& [key, words] : groups) {
            result.push_back(words);
        }
        return result;
    }
};
```

**进阶**：也可以用字母频次（26个字母计数数组）做 key，避免排序，O(n) 时间。

**复杂度**：时间 O(n·k·log k)（k为字符串最大长度），空间 O(n·k)

---

### 3. 最长连续序列 【中等】

**题目**：给定未排序的整数数组，找出数字连续（1,2,3,4...）的最长序列长度。要求 O(n) 时间。

```
输入：nums = [100,4,200,1,3,2]
输出：4（序列 1,2,3,4）
```

**解题思路**：
- 关键：每个序列只从其起点（n-1不在集合中的n）开始计数，避免重复枚举
- 先把所有数放入哈希集合，然后找序列起点扩展

```cpp
class Solution {
public:
    int longestConsecutive(vector<int>& nums) {
        unordered_set<int> numSet(nums.begin(), nums.end());
        int maxLen = 0;
        for (int n : numSet) {
            // 只从序列起点开始（n-1不存在说明n是起点）
            if (!numSet.count(n - 1)) {
                int cur = n, len = 1;
                while (numSet.count(cur + 1)) {
                    cur++;
                    len++;
                }
                maxLen = max(maxLen, len);
            }
        }
        return maxLen;
    }
};
```

**为什么 O(n)**：每个数最多被遍历两次（外层一次，内层 while 一次），总 O(2n)=O(n)

**复杂度**：时间 O(n)，空间 O(n)

---

## 二、双指针（4 题）

> **核心思想**：用两个指针缩小问题范围，通常用于有序数组或特定约束。
> **变形**：同向双指针（快慢指针）、相向双指针（对撞指针）

---

### 4. 移动零 【简单】

**题目**：将数组中所有 0 移到末尾，非零元素保持相对顺序，原地操作。

```
输入：[0,1,0,3,12] → [1,3,12,0,0]
```

**解题思路**：慢指针 left 指向下一个非零数应放的位置，快指针 right 扫描数组

```cpp
class Solution {
public:
    void moveZeroes(vector<int>& nums) {
        int left = 0;  // 指向下一个非零数应放的位置
        for (int right = 0; right < nums.size(); right++) {
            if (nums[right] != 0) {
                swap(nums[left], nums[right]);
                left++;
            }
        }
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)

---

### 5. 盛最多水的容器 【中等】

**题目**：给定高度数组 height，height[i] 代表第 i 条线高度，找两条线使容器最大。

**解题思路**：相向双指针，从两端向中间收缩
- 容量 = min(h[left], h[right]) × (right - left)
- 每次移动**更矮的那根**线（移动高的一定不会更大）

```cpp
class Solution {
public:
    int maxArea(vector<int>& height) {
        int left = 0, right = height.size() - 1;
        int maxWater = 0;
        while (left < right) {
            int water = min(height[left], height[right]) * (right - left);
            maxWater = max(maxWater, water);
            if (height[left] < height[right]) left++;   // 移动更矮的
            else right--;
        }
        return maxWater;
    }
};
```

**为什么移动矮的**：若移动高的，宽度-1，高度只可能更小或不变，面积一定减小；移动矮的，至少有可能找到更高的线提升面积。

**复杂度**：时间 O(n)，空间 O(1)

---

### 6. 三数之和 【中等】

**题目**：给定数组，找出所有和为 0 的三元组（不重复）。

**解题思路**：排序 + 双指针（枚举第一个数，对剩余用双指针）

```cpp
class Solution {
public:
    vector<vector<int>> threeSum(vector<int>& nums) {
        sort(nums.begin(), nums.end());
        vector<vector<int>> res;
        int n = nums.size();
        for (int i = 0; i < n - 2; i++) {
            if (nums[i] > 0) break;  // 已排序，第一个数>0则不可能为0
            if (i > 0 && nums[i] == nums[i-1]) continue;  // 去重
            int left = i + 1, right = n - 1;
            while (left < right) {
                int sum = nums[i] + nums[left] + nums[right];
                if (sum == 0) {
                    res.push_back({nums[i], nums[left], nums[right]});
                    while (left < right && nums[left] == nums[left+1]) left++;   // 去重
                    while (left < right && nums[right] == nums[right-1]) right--; // 去重
                    left++;
                    right--;
                } else if (sum < 0) left++;
                else right--;
            }
        }
        return res;
    }
};
```

**复杂度**：时间 O(n²)，空间 O(1)（忽略结果）

---

### 7. 接雨水 【困难】

**题目**：给定柱形图，计算能接多少雨水。

**解题思路（双指针法，最优）**：
- 每个位置能接的水 = min(左边最高, 右边最高) - 当前高度
- 用 maxLeft, maxRight 维护两端最大值，双指针向中间收缩

```cpp
class Solution {
public:
    int trap(vector<int>& height) {
        int left = 0, right = height.size() - 1;
        int maxLeft = 0, maxRight = 0;
        int water = 0;
        while (left < right) {
            if (height[left] < height[right]) {
                // 决定左边：左边的最大值决定此处水量
                if (height[left] >= maxLeft) maxLeft = height[left];
                else water += maxLeft - height[left];  // 能接水
                left++;
            } else {
                if (height[right] >= maxRight) maxRight = height[right];
                else water += maxRight - height[right];
                right--;
            }
        }
        return water;
    }
};
```

**为什么这样工作**：当 height[left] < height[right] 时，右边最高一定 ≥ height[right] > height[left]，所以瓶颈在左边，左边的水量只取决于 maxLeft。

**复杂度**：时间 O(n)，空间 O(1)

---

## 三、滑动窗口（2 题）

> **核心思想**：维护一个动态窗口[left, right]，通过条件控制窗口扩张/收缩。
> **适用**：求满足某条件的最长/最短子数组、子字符串

---

### 8. 无重复字符的最长子串 【中等】

**题目**：找字符串中不含重复字符的最长子串的长度。

```
输入："abcabcbb" → 3（"abc"）
```

**解题思路**：滑动窗口 + 哈希集合记录窗口内字符

```cpp
class Solution {
public:
    int lengthOfLongestSubstring(string s) {
        unordered_set<char> window;
        int left = 0, maxLen = 0;
        for (int right = 0; right < s.size(); right++) {
            // 若出现重复，收缩左边直到没有重复
            while (window.count(s[right])) {
                window.erase(s[left]);
                left++;
            }
            window.insert(s[right]);
            maxLen = max(maxLen, right - left + 1);
        }
        return maxLen;
    }
};
```

**复杂度**：时间 O(n)，空间 O(min(n,字符集大小))

---

### 9. 找到字符串中所有字母异位词 【中等】

**题目**：在 s 中找出 p 的所有字母异位词的起始索引。

```
输入：s = "cbaebabacd", p = "abc"
输出：[0,6]（s[0..2]="cba", s[6..8]="bac" 是 "abc" 的异位词）
```

**解题思路**：固定大小（|p|）的滑动窗口，比较字符频次

```cpp
class Solution {
public:
    vector<int> findAnagrams(string s, string p) {
        if (s.size() < p.size()) return {};
        vector<int> pCount(26, 0), wCount(26, 0);
        for (char c : p) pCount[c-'a']++;
        
        vector<int> result;
        int n = p.size();
        
        // 初始化第一个窗口
        for (int i = 0; i < n; i++) wCount[s[i]-'a']++;
        if (wCount == pCount) result.push_back(0);
        
        // 滑动窗口
        for (int i = n; i < s.size(); i++) {
            wCount[s[i]-'a']++;           // 右端加入
            wCount[s[i-n]-'a']--;         // 左端移出
            if (wCount == pCount) result.push_back(i - n + 1);
        }
        return result;
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)（字母表固定26个）

---

## 四、子串技巧（3 题）

---

### 10. 和为 K 的子数组 【中等】

**题目**：给定整数数组和 k，统计和为 k 的子数组个数（连续）。

**解题思路**：前缀和 + 哈希表
- 前缀和：prefix[i] = nums[0]+...+nums[i-1]
- 子数组 [j,i] 的和 = prefix[i] - prefix[j]
- 要找 prefix[i] - prefix[j] = k，即 prefix[j] = prefix[i] - k

```cpp
class Solution {
public:
    int subarraySum(vector<int>& nums, int k) {
        unordered_map<int, int> prefixCount;
        prefixCount[0] = 1;  // 前缀和为0有1种（空数组）
        int prefixSum = 0, count = 0;
        for (int num : nums) {
            prefixSum += num;
            // 查找有多少个前缀和等于 prefixSum - k
            count += prefixCount[prefixSum - k];
            prefixCount[prefixSum]++;
        }
        return count;
    }
};
```

**复杂度**：时间 O(n)，空间 O(n)

---

### 11. 滑动窗口最大值 【困难】

**题目**：给定数组和窗口大小 k，返回每个大小为 k 的滑动窗口中的最大值。

**解题思路**：单调递减双端队列（deque）
- 维护一个单调递减的队列（存的是下标）
- 队首始终是当前窗口的最大值
- 新元素入队前，弹出所有比它小的元素（它们不可能是未来的最大值）

```cpp
class Solution {
public:
    vector<int> maxSlidingWindow(vector<int>& nums, int k) {
        deque<int> dq;  // 存下标，单调递减（队首最大）
        vector<int> result;
        for (int i = 0; i < nums.size(); i++) {
            // 移除超出窗口的队首
            while (!dq.empty() && dq.front() <= i - k) dq.pop_front();
            // 保持单调递减：移除比 nums[i] 小的队尾
            while (!dq.empty() && nums[dq.back()] < nums[i]) dq.pop_back();
            dq.push_back(i);
            // 窗口已满，记录最大值
            if (i >= k - 1) result.push_back(nums[dq.front()]);
        }
        return result;
    }
};
```

**复杂度**：时间 O(n)，空间 O(k)

---

### 12. 最小覆盖子串 【困难】

**题目**：在 s 中找包含 t 中所有字符的最小子串。

**解题思路**：滑动窗口，维护"已满足的字符数 formed"

```cpp
class Solution {
public:
    string minWindow(string s, string t) {
        unordered_map<char, int> need, window;
        for (char c : t) need[c]++;
        int left = 0, right = 0;
        int valid = 0;  // window 中已满足 need 的字符种数
        int start = 0, minLen = INT_MAX;
        while (right < s.size()) {
            char c = s[right++];
            if (need.count(c)) {
                window[c]++;
                if (window[c] == need[c]) valid++;  // 该字符已满足
            }
            // 已覆盖 t 的所有字符，尝试收缩左边
            while (valid == need.size()) {
                if (right - left < minLen) {
                    start = left;
                    minLen = right - left;
                }
                char d = s[left++];
                if (need.count(d)) {
                    if (window[d] == need[d]) valid--;
                    window[d]--;
                }
            }
        }
        return minLen == INT_MAX ? "" : s.substr(start, minLen);
    }
};
```

**复杂度**：时间 O(n)，空间 O(n)

---

## 五、普通数组（5 题）

---

### 13. 最大子数组和 【中等】（Kadane 算法）

**题目**：给定整数数组，找出和最大的连续子数组。

```
输入：[-2,1,-3,4,-1,2,1,-5,4] → 6（[4,-1,2,1]）
```

**解题思路**：Kadane 算法 - 如果前面的和是负数，就不带上它从当前重新开始

```cpp
class Solution {
public:
    int maxSubArray(vector<int>& nums) {
        int curSum = nums[0], maxSum = nums[0];
        for (int i = 1; i < nums.size(); i++) {
            curSum = max(nums[i], curSum + nums[i]);  // 要么重新开始，要么继续
            maxSum = max(maxSum, curSum);
        }
        return maxSum;
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)

---

### 14. 合并区间 【中等】

**题目**：给出一组区间，合并所有重叠区间。

```
输入：[[1,3],[2,6],[8,10],[15,18]] → [[1,6],[8,10],[15,18]]
```

**解题思路**：排序后贪心合并

```cpp
class Solution {
public:
    vector<vector<int>> merge(vector<vector<int>>& intervals) {
        sort(intervals.begin(), intervals.end());  // 按起点排序
        vector<vector<int>> res;
        for (auto& interval : intervals) {
            // 若当前区间与结果末尾重叠，合并（更新末尾的右端）
            if (!res.empty() && interval[0] <= res.back()[1]) {
                res.back()[1] = max(res.back()[1], interval[1]);
            } else {
                res.push_back(interval);
            }
        }
        return res;
    }
};
```

**复杂度**：时间 O(n log n)，空间 O(n)

---

### 15. 轮转数组 【中等】

**题目**：将数组元素向右轮转 k 步。

```
输入：[1,2,3,4,5,6,7], k=3 → [5,6,7,1,2,3,4]
```

**解题思路**：三次翻转
- 翻转全部 → [7,6,5,4,3,2,1]
- 翻转前 k 个 → [5,6,7,4,3,2,1]
- 翻转后 n-k 个 → [5,6,7,1,2,3,4]

```cpp
class Solution {
public:
    void rotate(vector<int>& nums, int k) {
        int n = nums.size();
        k %= n;  // 防止 k > n
        reverse(nums.begin(), nums.end());
        reverse(nums.begin(), nums.begin() + k);
        reverse(nums.begin() + k, nums.end());
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)

---

### 16. 除自身以外数组的乘积 【中等】

**题目**：返回数组 answer，answer[i] 等于 nums 中除 nums[i] 之外所有元素的乘积。不使用除法。

**解题思路**：左侧乘积 × 右侧乘积

```cpp
class Solution {
public:
    vector<int> productExceptSelf(vector<int>& nums) {
        int n = nums.size();
        vector<int> answer(n);
        // 第一遍：answer[i] = nums[0..i-1] 的乘积
        answer[0] = 1;
        for (int i = 1; i < n; i++) answer[i] = answer[i-1] * nums[i-1];
        // 第二遍：从右向左，乘上 nums[i+1..n-1] 的乘积
        int right = 1;
        for (int i = n - 1; i >= 0; i--) {
            answer[i] *= right;
            right *= nums[i];
        }
        return answer;
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)（结果数组不算）

---

### 17. 缺失的第一个正数 【困难】

**题目**：给定未排序整数数组，找出最小的未出现正整数。要求 O(n) 时间，O(1) 空间。

**解题思路**：将数组作为哈希表 - 把数字 x 放到下标 x-1 的位置

```cpp
class Solution {
public:
    int firstMissingPositive(vector<int>& nums) {
        int n = nums.size();
        // 原地哈希：将 nums[i] 放到 nums[nums[i]-1] 的位置
        for (int i = 0; i < n; i++) {
            while (nums[i] > 0 && nums[i] <= n && nums[nums[i]-1] != nums[i]) {
                swap(nums[i], nums[nums[i]-1]);
            }
        }
        // 找第一个位置不对的
        for (int i = 0; i < n; i++) {
            if (nums[i] != i + 1) return i + 1;
        }
        return n + 1;
    }
};
```

**复杂度**：时间 O(n)，空间 O(1)

---

## 六、矩阵（4 题）

---

### 18. 矩阵置零 【中等】

**题目**：如果矩阵某元素为 0，则将其整行整列置 0。

**解题思路**：用第一行第一列作为标记（O(1) 额外空间）

```cpp
class Solution {
public:
    void setZeroes(vector<vector<int>>& matrix) {
        int m = matrix.size(), n = matrix[0].size();
        bool rowZero = false, colZero = false;
        // 检查第一行和第一列是否有0
        for (int j = 0; j < n; j++) if (matrix[0][j] == 0) rowZero = true;
        for (int i = 0; i < m; i++) if (matrix[i][0] == 0) colZero = true;
        // 用第一行/列记录其他行列是否有0
        for (int i = 1; i < m; i++)
            for (int j = 1; j < n; j++)
                if (matrix[i][j] == 0) { matrix[i][0] = 0; matrix[0][j] = 0; }
        // 根据标记置零
        for (int i = 1; i < m; i++)
            for (int j = 1; j < n; j++)
                if (matrix[i][0] == 0 || matrix[0][j] == 0) matrix[i][j] = 0;
        if (rowZero) for (int j = 0; j < n; j++) matrix[0][j] = 0;
        if (colZero) for (int i = 0; i < m; i++) matrix[i][0] = 0;
    }
};
```

---

### 19. 螺旋矩阵 【中等】

**题目**：按螺旋顺序返回矩阵中的所有元素。

**解题思路**：模拟四个方向，维护边界

```cpp
class Solution {
public:
    vector<int> spiralOrder(vector<vector<int>>& matrix) {
        int top = 0, bottom = matrix.size()-1;
        int left = 0, right = matrix[0].size()-1;
        vector<int> res;
        while (top <= bottom && left <= right) {
            for (int j = left; j <= right; j++) res.push_back(matrix[top][j]);
            top++;
            for (int i = top; i <= bottom; i++) res.push_back(matrix[i][right]);
            right--;
            if (top <= bottom) {
                for (int j = right; j >= left; j--) res.push_back(matrix[bottom][j]);
                bottom--;
            }
            if (left <= right) {
                for (int i = bottom; i >= top; i--) res.push_back(matrix[i][left]);
                left++;
            }
        }
        return res;
    }
};
```

---

### 20. 旋转图像 【中等】

**题目**：将 n×n 矩阵顺时针旋转 90 度（原地）。

**解题思路**：先转置（对角线交换），再翻转每行（左右翻转）

```cpp
class Solution {
public:
    void rotate(vector<vector<int>>& matrix) {
        int n = matrix.size();
        // 转置
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++)
                swap(matrix[i][j], matrix[j][i]);
        // 每行左右翻转
        for (int i = 0; i < n; i++)
            reverse(matrix[i].begin(), matrix[i].end());
    }
};
```

---

### 21. 搜索二维矩阵 II 【中等】

**题目**：在行列均排序的矩阵中搜索目标值。

**解题思路**：从右上角出发，大了往左，小了往下（Z 字形搜索）

```cpp
class Solution {
public:
    bool searchMatrix(vector<vector<int>>& matrix, int target) {
        int m = matrix.size(), n = matrix[0].size();
        int row = 0, col = n - 1;
        while (row < m && col >= 0) {
            if (matrix[row][col] == target) return true;
            else if (matrix[row][col] > target) col--;
            else row++;
        }
        return false;
    }
};
```

**复杂度**：时间 O(m+n)，空间 O(1)

---

## 七、链表（14 题）

> **注意**：链表题容易出错的点：哑节点（dummy node）简化头节点处理、快慢指针、递归

---

### 22. 相交链表 【简单】

**解题思路**：两指针走完各自链表后走对方链表，相遇点就是交点（路径等长）

```cpp
class Solution {
public:
    ListNode *getIntersectionNode(ListNode *headA, ListNode *headB) {
        ListNode *a = headA, *b = headB;
        while (a != b) {
            a = a ? a->next : headB;  // 走完自己走对方
            b = b ? b->next : headA;
        }
        return a;
    }
};
```

---

### 23. 反转链表 【简单】

```cpp
class Solution {
public:
    ListNode* reverseList(ListNode* head) {
        ListNode *prev = nullptr, *cur = head;
        while (cur) {
            ListNode *next = cur->next;
            cur->next = prev;
            prev = cur;
            cur = next;
        }
        return prev;
    }
};
```

---

### 24. 回文链表 【简单】

**解题思路**：快慢指针找中点，反转后半部分，比较

```cpp
class Solution {
public:
    bool isPalindrome(ListNode* head) {
        // 找中点
        ListNode *slow = head, *fast = head;
        while (fast && fast->next) { slow = slow->next; fast = fast->next->next; }
        // 反转后半部分
        ListNode *prev = nullptr, *cur = slow;
        while (cur) { ListNode *nxt = cur->next; cur->next = prev; prev = cur; cur = nxt; }
        // 比较
        ListNode *p1 = head, *p2 = prev;
        while (p2) { if (p1->val != p2->val) return false; p1 = p1->next; p2 = p2->next; }
        return true;
    }
};
```

---

### 25. 环形链表 【简单】

**解题思路**：快慢指针（Floyd 判圈），快指针一次走2步，慢指针1步

```cpp
class Solution {
public:
    bool hasCycle(ListNode *head) {
        ListNode *slow = head, *fast = head;
        while (fast && fast->next) {
            slow = slow->next;
            fast = fast->next->next;
            if (slow == fast) return true;
        }
        return false;
    }
};
```

---

### 26. 环形链表 II 【中等】

**解题思路**：Floyd 算法找环入口
- 快慢指针相遇后，一个指针从头出发，另一个从相遇点出发，步长都为1，再次相遇即为入口

```cpp
class Solution {
public:
    ListNode *detectCycle(ListNode *head) {
        ListNode *slow = head, *fast = head;
        while (fast && fast->next) {
            slow = slow->next; fast = fast->next->next;
            if (slow == fast) {
                ListNode *ptr = head;
                while (ptr != slow) { ptr = ptr->next; slow = slow->next; }
                return ptr;
            }
        }
        return nullptr;
    }
};
```

**数学证明**：设链表头到入口距离 a，环长 b，相遇时慢指针走了 a+c（c为入口到相遇点），快指针走了 2(a+c)。由于快慢差距是环长的整数倍：2(a+c) - (a+c) = nb，即 a+c = nb，a = nb - c，所以从头走 a 步和从相遇点走 a 步（实际是 nb-c 步）会在入口相遇。

---

### 27. 合并两个有序链表 【简单】

```cpp
class Solution {
public:
    ListNode* mergeTwoLists(ListNode* l1, ListNode* l2) {
        ListNode dummy(0);
        ListNode *cur = &dummy;
        while (l1 && l2) {
            if (l1->val <= l2->val) { cur->next = l1; l1 = l1->next; }
            else { cur->next = l2; l2 = l2->next; }
            cur = cur->next;
        }
        cur->next = l1 ? l1 : l2;
        return dummy.next;
    }
};
```

---

### 28. 两数相加 【中等】

**题目**：两个逆序链表（个位→高位）相加，返回结果链表。

```cpp
class Solution {
public:
    ListNode* addTwoNumbers(ListNode* l1, ListNode* l2) {
        ListNode dummy(0);
        ListNode *cur = &dummy;
        int carry = 0;
        while (l1 || l2 || carry) {
            int sum = carry;
            if (l1) { sum += l1->val; l1 = l1->next; }
            if (l2) { sum += l2->val; l2 = l2->next; }
            carry = sum / 10;
            cur->next = new ListNode(sum % 10);
            cur = cur->next;
        }
        return dummy.next;
    }
};
```

---

### 29. 删除链表的倒数第 N 个结点 【中等】

**解题思路**：快指针先走 n+1 步，然后快慢同步，慢指针停在要删除节点的前一个

```cpp
class Solution {
public:
    ListNode* removeNthFromEnd(ListNode* head, int n) {
        ListNode dummy(0, head);
        ListNode *fast = &dummy, *slow = &dummy;
        for (int i = 0; i <= n; i++) fast = fast->next;  // 快走 n+1 步
        while (fast) { fast = fast->next; slow = slow->next; }
        slow->next = slow->next->next;  // 删除
        return dummy.next;
    }
};
```

---

### 30. 两两交换链表中的节点 【中等】

```cpp
class Solution {
public:
    ListNode* swapPairs(ListNode* head) {
        ListNode dummy(0, head);
        ListNode *prev = &dummy;
        while (prev->next && prev->next->next) {
            ListNode *first = prev->next, *second = prev->next->next;
            first->next = second->next;
            second->next = first;
            prev->next = second;
            prev = first;
        }
        return dummy.next;
    }
};
```

---

### 31. K 个一组翻转链表 【困难】

**解题思路**：每次找 k 个节点，翻转这段，再连接到结果上

```cpp
class Solution {
public:
    ListNode* reverseKGroup(ListNode* head, int k) {
        ListNode dummy(0, head);
        ListNode *prev = &dummy;
        while (true) {
            // 找第 k 个节点
            ListNode *end = prev;
            for (int i = 0; i < k; i++) { end = end->next; if (!end) return dummy.next; }
            ListNode *nxt = end->next;
            // 翻转 [prev->next, end]
            ListNode *cur = prev->next, *p = nxt;
            while (cur != nxt) { ListNode *tmp = cur->next; cur->next = p; p = cur; cur = tmp; }
            // 连接
            ListNode *tail = prev->next;
            prev->next = end;
            tail->next = nxt;
            prev = tail;
        }
    }
};
```

---

### 32. 随机链表的复制 【中等】

**解题思路**：哈希表映射旧节点→新节点，两遍扫描

```cpp
class Solution {
public:
    Node* copyRandomList(Node* head) {
        unordered_map<Node*, Node*> map;
        Node *cur = head;
        while (cur) { map[cur] = new Node(cur->val); cur = cur->next; }
        cur = head;
        while (cur) {
            map[cur]->next   = map[cur->next];
            map[cur]->random = map[cur->random];
            cur = cur->next;
        }
        return map[head];
    }
};
```

---

### 33. 排序链表 【中等】

**解题思路**：归并排序（链表版）- 快慢指针找中点，递归排序，合并

```cpp
class Solution {
public:
    ListNode* sortList(ListNode* head) {
        if (!head || !head->next) return head;
        // 找中点（断开）
        ListNode *slow = head, *fast = head->next;
        while (fast && fast->next) { slow = slow->next; fast = fast->next->next; }
        ListNode *mid = slow->next; slow->next = nullptr;
        // 递归排序
        ListNode *left = sortList(head), *right = sortList(mid);
        // 合并
        ListNode dummy(0);
        ListNode *cur = &dummy;
        while (left && right) {
            if (left->val <= right->val) { cur->next = left; left = left->next; }
            else { cur->next = right; right = right->next; }
            cur = cur->next;
        }
        cur->next = left ? left : right;
        return dummy.next;
    }
};
```

---

### 34. 合并 K 个升序链表 【困难】

**解题思路**：最小堆（priority_queue）

```cpp
class Solution {
public:
    ListNode* mergeKLists(vector<ListNode*>& lists) {
        // 最小堆：存节点，按值排序
        auto cmp = [](ListNode* a, ListNode* b) { return a->val > b->val; };
        priority_queue<ListNode*, vector<ListNode*>, decltype(cmp)> pq(cmp);
        for (auto l : lists) if (l) pq.push(l);
        ListNode dummy(0);
        ListNode *cur = &dummy;
        while (!pq.empty()) {
            ListNode *node = pq.top(); pq.pop();
            cur->next = node;
            cur = cur->next;
            if (node->next) pq.push(node->next);
        }
        return dummy.next;
    }
};
```

**复杂度**：时间 O(n log k)（n 为总节点数，k 为链表数），空间 O(k)

---

### 35. LRU 缓存 【中等】

**解题思路**：双向链表（维护访问顺序）+ 哈希表（O(1)查找）

```cpp
class LRUCache {
    int capacity;
    list<pair<int,int>> cache;  // {key, val}，头部最近
    unordered_map<int, list<pair<int,int>>::iterator> map;  // key → 迭代器
public:
    LRUCache(int cap) : capacity(cap) {}
    int get(int key) {
        if (!map.count(key)) return -1;
        cache.splice(cache.begin(), cache, map[key]);  // 移到头部
        return map[key]->second;
    }
    void put(int key, int value) {
        if (map.count(key)) {
            map[key]->second = value;
            cache.splice(cache.begin(), cache, map[key]);
        } else {
            if (cache.size() == capacity) {
                map.erase(cache.back().first);
                cache.pop_back();  // 移除最久未用
            }
            cache.push_front({key, value});
            map[key] = cache.begin();
        }
    }
};
```

---

## 八、二叉树（15 题）

> **核心**：递归是解决树问题的神器。分清"前序/中序/后序"，理解递归语义。

---

### 36. 二叉树的中序遍历 【简单】

```cpp
// 递归版
void inorder(TreeNode* root, vector<int>& res) {
    if (!root) return;
    inorder(root->left, res);
    res.push_back(root->val);
    inorder(root->right, res);
}
// 迭代版（用栈）
vector<int> inorderTraversal(TreeNode* root) {
    vector<int> res;
    stack<TreeNode*> st;
    TreeNode *cur = root;
    while (cur || !st.empty()) {
        while (cur) { st.push(cur); cur = cur->left; }
        cur = st.top(); st.pop();
        res.push_back(cur->val);
        cur = cur->right;
    }
    return res;
}
```

---

### 37. 二叉树的最大深度 【简单】

```cpp
int maxDepth(TreeNode* root) {
    if (!root) return 0;
    return 1 + max(maxDepth(root->left), maxDepth(root->right));
}
```

---

### 38. 翻转二叉树 【简单】

```cpp
TreeNode* invertTree(TreeNode* root) {
    if (!root) return nullptr;
    swap(root->left, root->right);
    invertTree(root->left);
    invertTree(root->right);
    return root;
}
```

---

### 39. 对称二叉树 【简单】

```cpp
bool isSymmetric(TreeNode* root) {
    function<bool(TreeNode*, TreeNode*)> check = [&](TreeNode* l, TreeNode* r) -> bool {
        if (!l && !r) return true;
        if (!l || !r) return false;
        return l->val == r->val && check(l->left, r->right) && check(l->right, r->left);
    };
    return check(root->left, root->right);
}
```

---

### 40. 二叉树的直径 【简单】

**解题思路**：最长路径 = 某节点的左子树深度 + 右子树深度，遍历所有节点取最大

```cpp
int diameterOfBinaryTree(TreeNode* root) {
    int ans = 0;
    function<int(TreeNode*)> depth = [&](TreeNode* node) -> int {
        if (!node) return 0;
        int left = depth(node->left), right = depth(node->right);
        ans = max(ans, left + right);  // 路径不必经过根
        return 1 + max(left, right);
    };
    depth(root);
    return ans;
}
```

---

### 41. 二叉树的层序遍历 【中等】

```cpp
vector<vector<int>> levelOrder(TreeNode* root) {
    if (!root) return {};
    queue<TreeNode*> q;
    q.push(root);
    vector<vector<int>> res;
    while (!q.empty()) {
        int sz = q.size();
        vector<int> level;
        for (int i = 0; i < sz; i++) {
            TreeNode *node = q.front(); q.pop();
            level.push_back(node->val);
            if (node->left)  q.push(node->left);
            if (node->right) q.push(node->right);
        }
        res.push_back(level);
    }
    return res;
}
```

---

### 42-43. 验证/搜索二叉搜索树

```cpp
// 验证 BST：中序遍历应递增
bool isValidBST(TreeNode* root) {
    long prev = LONG_MIN;
    function<bool(TreeNode*)> inorder = [&](TreeNode* node) -> bool {
        if (!node) return true;
        if (!inorder(node->left)) return false;
        if (node->val <= prev) return false;
        prev = node->val;
        return inorder(node->right);
    };
    return inorder(root);
}

// BST 中第 K 小：中序遍历，数到第 k 个
int kthSmallest(TreeNode* root, int k) {
    int result = 0, count = 0;
    function<void(TreeNode*)> inorder = [&](TreeNode* node) {
        if (!node || count >= k) return;
        inorder(node->left);
        if (++count == k) result = node->val;
        inorder(node->right);
    };
    inorder(root);
    return result;
}
```

---

### 44. 二叉树的右视图 【中等】

**解题思路**：层序遍历，每层取最后一个节点

```cpp
vector<int> rightSideView(TreeNode* root) {
    if (!root) return {};
    queue<TreeNode*> q; q.push(root);
    vector<int> res;
    while (!q.empty()) {
        int sz = q.size();
        for (int i = 0; i < sz; i++) {
            TreeNode *node = q.front(); q.pop();
            if (i == sz - 1) res.push_back(node->val);  // 最后一个
            if (node->left)  q.push(node->left);
            if (node->right) q.push(node->right);
        }
    }
    return res;
}
```

---

### 45. 二叉树的最近公共祖先 【中等】

```cpp
TreeNode* lowestCommonAncestor(TreeNode* root, TreeNode* p, TreeNode* q) {
    if (!root || root == p || root == q) return root;
    TreeNode *left  = lowestCommonAncestor(root->left, p, q);
    TreeNode *right = lowestCommonAncestor(root->right, p, q);
    if (left && right) return root;  // p 和 q 分别在左右子树
    return left ? left : right;
}
```

---

### 46. 二叉树中的最大路径和 【困难】

```cpp
int maxPathSum(TreeNode* root) {
    int ans = INT_MIN;
    function<int(TreeNode*)> gain = [&](TreeNode* node) -> int {
        if (!node) return 0;
        int left  = max(0, gain(node->left));   // 负收益不要
        int right = max(0, gain(node->right));
        ans = max(ans, node->val + left + right);  // 经过此节点的路径
        return node->val + max(left, right);        // 返回给父节点的贡献
    };
    gain(root);
    return ans;
}
```

---

## 九、图论（4 题）

---

### 47. 岛屿数量 【中等】

**解题思路**：DFS/BFS，遇到'1'就淹掉整个岛（把相连的'1'改为'0'）

```cpp
class Solution {
    void dfs(vector<vector<char>>& grid, int r, int c) {
        if (r < 0 || r >= grid.size() || c < 0 || c >= grid[0].size() || grid[r][c] != '1') return;
        grid[r][c] = '0';  // 标记已访问
        dfs(grid, r+1, c); dfs(grid, r-1, c);
        dfs(grid, r, c+1); dfs(grid, r, c-1);
    }
public:
    int numIslands(vector<vector<char>>& grid) {
        int count = 0;
        for (int i = 0; i < grid.size(); i++)
            for (int j = 0; j < grid[0].size(); j++)
                if (grid[i][j] == '1') { dfs(grid, i, j); count++; }
        return count;
    }
};
```

---

### 48. 腐烂的橘子 【中等】

**解题思路**：多源 BFS（所有腐烂橘子同时扩散）

```cpp
class Solution {
public:
    int orangesRotting(vector<vector<int>>& grid) {
        int m = grid.size(), n = grid[0].size();
        queue<pair<int,int>> q;
        int fresh = 0;
        for (int i = 0; i < m; i++)
            for (int j = 0; j < n; j++) {
                if (grid[i][j] == 2) q.push({i, j});
                if (grid[i][j] == 1) fresh++;
            }
        if (fresh == 0) return 0;
        int dirs[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
        int minutes = 0;
        while (!q.empty() && fresh > 0) {
            int sz = q.size(); minutes++;
            for (int k = 0; k < sz; k++) {
                auto [r, c] = q.front(); q.pop();
                for (auto& d : dirs) {
                    int nr = r + d[0], nc = c + d[1];
                    if (nr >= 0 && nr < m && nc >= 0 && nc < n && grid[nr][nc] == 1) {
                        grid[nr][nc] = 2; fresh--; q.push({nr, nc});
                    }
                }
            }
        }
        return fresh == 0 ? minutes : -1;
    }
};
```

---

### 49. 课程表 【中等】（拓扑排序/检测环）

```cpp
class Solution {
public:
    bool canFinish(int numCourses, vector<vector<int>>& prerequisites) {
        vector<vector<int>> graph(numCourses);
        vector<int> inDegree(numCourses, 0);
        for (auto& p : prerequisites) {
            graph[p[1]].push_back(p[0]);
            inDegree[p[0]]++;
        }
        queue<int> q;
        for (int i = 0; i < numCourses; i++) if (inDegree[i] == 0) q.push(i);
        int done = 0;
        while (!q.empty()) {
            int cur = q.front(); q.pop(); done++;
            for (int next : graph[cur]) if (--inDegree[next] == 0) q.push(next);
        }
        return done == numCourses;  // 若有环，环中节点入度永远不为0
    }
};
```

---

## 十、回溯（8 题）

> **核心模板**：
> ```
> 选择 → 递归 → 撤销选择
> ```
> 回溯 = 枚举所有可能，在不满足条件时剪枝

---

### 51. 全排列 【中等】

```cpp
class Solution {
public:
    vector<vector<int>> permute(vector<int>& nums) {
        vector<vector<int>> res;
        vector<int> path;
        vector<bool> used(nums.size(), false);
        function<void()> bt = [&]() {
            if (path.size() == nums.size()) { res.push_back(path); return; }
            for (int i = 0; i < nums.size(); i++) {
                if (used[i]) continue;
                used[i] = true; path.push_back(nums[i]);
                bt();
                used[i] = false; path.pop_back();
            }
        };
        bt();
        return res;
    }
};
```

---

### 52. 子集 【中等】

```cpp
class Solution {
public:
    vector<vector<int>> subsets(vector<int>& nums) {
        vector<vector<int>> res;
        vector<int> path;
        function<void(int)> bt = [&](int start) {
            res.push_back(path);  // 每个状态都是一个子集
            for (int i = start; i < nums.size(); i++) {
                path.push_back(nums[i]);
                bt(i + 1);
                path.pop_back();
            }
        };
        bt(0);
        return res;
    }
};
```

---

### 53. 组合总和 【中等】

```cpp
class Solution {
public:
    vector<vector<int>> combinationSum(vector<int>& candidates, int target) {
        vector<vector<int>> res;
        vector<int> path;
        function<void(int, int)> bt = [&](int start, int remain) {
            if (remain == 0) { res.push_back(path); return; }
            for (int i = start; i < candidates.size(); i++) {
                if (candidates[i] > remain) continue;  // 剪枝
                path.push_back(candidates[i]);
                bt(i, remain - candidates[i]);  // 可以重复选同一个
                path.pop_back();
            }
        };
        bt(0, target);
        return res;
    }
};
```

---

### 54. 括号生成 【中等】

```cpp
class Solution {
public:
    vector<string> generateParenthesis(int n) {
        vector<string> res;
        function<void(string, int, int)> bt = [&](string s, int open, int close) {
            if (s.size() == 2 * n) { res.push_back(s); return; }
            if (open < n)  bt(s + '(', open + 1, close);
            if (close < open) bt(s + ')', open, close + 1);
        };
        bt("", 0, 0);
        return res;
    }
};
```

---

### 55. N 皇后 【困难】

```cpp
class Solution {
public:
    vector<vector<string>> solveNQueens(int n) {
        vector<vector<string>> res;
        vector<int> queens(n, -1);  // queens[i] = 第i行皇后所在列
        set<int> cols, diag1, diag2;
        function<void(int)> bt = [&](int row) {
            if (row == n) {
                vector<string> board(n, string(n, '.'));
                for (int i = 0; i < n; i++) board[i][queens[i]] = 'Q';
                res.push_back(board);
                return;
            }
            for (int col = 0; col < n; col++) {
                if (cols.count(col) || diag1.count(row-col) || diag2.count(row+col)) continue;
                queens[row] = col;
                cols.insert(col); diag1.insert(row-col); diag2.insert(row+col);
                bt(row + 1);
                cols.erase(col); diag1.erase(row-col); diag2.erase(row+col);
            }
        };
        bt(0);
        return res;
    }
};
```

---

## 十一、二分查找（6 题）

> **核心**：二分的本质是**在有序（或单调）空间中缩小查找范围**。
> **模板**：
> ```cpp
> int left = 0, right = n - 1;
> while (left <= right) {
>     int mid = left + (right - left) / 2;  // 防止溢出
>     if (nums[mid] == target) return mid;
>     else if (nums[mid] < target) left = mid + 1;
>     else right = mid - 1;
> }
> ```

---

### 57. 搜索旋转排序数组 【中等】

**解题思路**：二分时先判断哪半边是有序的，再决定搜索哪边

```cpp
class Solution {
public:
    int search(vector<int>& nums, int target) {
        int left = 0, right = nums.size() - 1;
        while (left <= right) {
            int mid = left + (right - left) / 2;
            if (nums[mid] == target) return mid;
            if (nums[left] <= nums[mid]) {  // 左半有序
                if (nums[left] <= target && target < nums[mid]) right = mid - 1;
                else left = mid + 1;
            } else {  // 右半有序
                if (nums[mid] < target && target <= nums[right]) left = mid + 1;
                else right = mid - 1;
            }
        }
        return -1;
    }
};
```

---

### 58. 寻找两个正序数组的中位数 【困难】

**解题思路**：二分分割两数组，保证左侧都小于右侧

```cpp
class Solution {
public:
    double findMedianSortedArrays(vector<int>& nums1, vector<int>& nums2) {
        if (nums1.size() > nums2.size()) swap(nums1, nums2);
        int m = nums1.size(), n = nums2.size();
        int left = 0, right = m;
        while (left <= right) {
            int i = (left + right) / 2;  // nums1 的分割点
            int j = (m + n + 1) / 2 - i;  // nums2 的分割点
            int maxLeft1  = i == 0 ? INT_MIN : nums1[i-1];
            int minRight1 = i == m ? INT_MAX : nums1[i];
            int maxLeft2  = j == 0 ? INT_MIN : nums2[j-1];
            int minRight2 = j == n ? INT_MAX : nums2[j];
            if (maxLeft1 <= minRight2 && maxLeft2 <= minRight1) {
                if ((m + n) % 2 == 1) return max(maxLeft1, maxLeft2);
                return (max(maxLeft1, maxLeft2) + min(minRight1, minRight2)) / 2.0;
            } else if (maxLeft1 > minRight2) right = i - 1;
            else left = i + 1;
        }
        return 0;
    }
};
```

---

## 十二、栈（5 题）

---

### 59. 有效的括号 【简单】

```cpp
bool isValid(string s) {
    stack<char> st;
    for (char c : s) {
        if (c == '(' || c == '[' || c == '{') st.push(c);
        else {
            if (st.empty()) return false;
            char top = st.top(); st.pop();
            if ((c == ')' && top != '(') || (c == ']' && top != '[') || (c == '}' && top != '{'))
                return false;
        }
    }
    return st.empty();
}
```

---

### 60. 每日温度 【中等】（单调栈）

**解题思路**：单调递减栈，存下标，遇到更大的温度就弹出并计算距离

```cpp
vector<int> dailyTemperatures(vector<int>& temperatures) {
    int n = temperatures.size();
    vector<int> ans(n, 0);
    stack<int> st;  // 存下标，单调递减
    for (int i = 0; i < n; i++) {
        while (!st.empty() && temperatures[i] > temperatures[st.top()]) {
            int j = st.top(); st.pop();
            ans[j] = i - j;
        }
        st.push(i);
    }
    return ans;
}
```

---

### 61. 柱状图中最大的矩形 【困难】

**解题思路**：单调栈 - 找每根柱子左右第一个更矮的柱子

```cpp
int largestRectangleArea(vector<int>& heights) {
    heights.push_back(0);  // 哨兵，确保最后清空栈
    stack<int> st;
    int maxArea = 0;
    for (int i = 0; i < heights.size(); i++) {
        while (!st.empty() && heights[i] < heights[st.top()]) {
            int h = heights[st.top()]; st.pop();
            int w = st.empty() ? i : i - st.top() - 1;
            maxArea = max(maxArea, h * w);
        }
        st.push(i);
    }
    return maxArea;
}
```

---

## 十三、堆（优先队列）（3 题）

---

### 62. 数组中的第 K 个最大元素 【中等】

**方法1：小顶堆（维护大小为 k 的堆）**

```cpp
int findKthLargest(vector<int>& nums, int k) {
    priority_queue<int, vector<int>, greater<int>> pq;  // 小顶堆
    for (int n : nums) {
        pq.push(n);
        if (pq.size() > k) pq.pop();  // 保持堆大小为 k
    }
    return pq.top();  // 堆顶就是第 k 大
}
```

**方法2：快速选择（O(n) 平均）**

```cpp
// 快速选择：O(n) 平均，O(n²) 最差
int findKthLargest(vector<int>& nums, int k) {
    int n = nums.size();
    // 找第 n-k 小（即第 k 大）
    function<int(int, int, int)> select = [&](int l, int r, int target) -> int {
        int pivot = nums[r], i = l;
        for (int j = l; j < r; j++) if (nums[j] <= pivot) swap(nums[i++], nums[j]);
        swap(nums[i], nums[r]);
        if (i == target) return nums[i];
        return i < target ? select(i+1, r, target) : select(l, i-1, target);
    };
    return select(0, n-1, n-k);
}
```

---

### 63. 前 K 个高频元素 【中等】

```cpp
vector<int> topKFrequent(vector<int>& nums, int k) {
    unordered_map<int, int> freq;
    for (int n : nums) freq[n]++;
    // 小顶堆（按频次）
    priority_queue<pair<int,int>, vector<pair<int,int>>, greater<>> pq;
    for (auto& [val, cnt] : freq) {
        pq.push({cnt, val});
        if (pq.size() > k) pq.pop();
    }
    vector<int> res;
    while (!pq.empty()) { res.push_back(pq.top().second); pq.pop(); }
    return res;
}
```

---

### 64. 数据流的中位数 【困难】

**解题思路**：大顶堆（存较小的一半）+ 小顶堆（存较大的一半），保持两堆大小差 ≤ 1

```cpp
class MedianFinder {
    priority_queue<int> maxHeap;                          // 较小的一半
    priority_queue<int, vector<int>, greater<int>> minHeap;  // 较大的一半
public:
    void addNum(int num) {
        maxHeap.push(num);
        minHeap.push(maxHeap.top()); maxHeap.pop();  // 平衡
        if (minHeap.size() > maxHeap.size()) { maxHeap.push(minHeap.top()); minHeap.pop(); }
    }
    double findMedian() {
        return maxHeap.size() > minHeap.size() ? maxHeap.top()
               : (maxHeap.top() + minHeap.top()) / 2.0;
    }
};
```

---

## 十四、贪心算法（4 题）

> **核心**：每步都选局部最优，证明局部最优能推出全局最优。

---

### 65. 买卖股票的最佳时机 【简单】

```cpp
int maxProfit(vector<int>& prices) {
    int minPrice = INT_MAX, maxProfit = 0;
    for (int p : prices) {
        minPrice = min(minPrice, p);
        maxProfit = max(maxProfit, p - minPrice);
    }
    return maxProfit;
}
```

---

### 66. 跳跃游戏 【中等】

```cpp
bool canJump(vector<int>& nums) {
    int maxReach = 0;
    for (int i = 0; i < nums.size(); i++) {
        if (i > maxReach) return false;  // 当前位置不可达
        maxReach = max(maxReach, i + nums[i]);
    }
    return true;
}
```

---

### 67. 跳跃游戏 II 【中等】

**解题思路**：每次跳到当前能到达范围内的最远位置（贪心）

```cpp
int jump(vector<int>& nums) {
    int jumps = 0, curEnd = 0, farthest = 0;
    for (int i = 0; i < nums.size() - 1; i++) {
        farthest = max(farthest, i + nums[i]);
        if (i == curEnd) {  // 到达当前跳的边界，必须再跳一次
            jumps++;
            curEnd = farthest;
        }
    }
    return jumps;
}
```

---

## 十五、动态规划（10 题）

> **核心**：找子问题，定义状态，写出状态转移方程，确定初始值和遍历顺序。

---

### 68. 爬楼梯 【简单】（斐波那契）

```cpp
int climbStairs(int n) {
    if (n <= 2) return n;
    int a = 1, b = 2;
    for (int i = 3; i <= n; i++) { int c = a + b; a = b; b = c; }
    return b;
}
```

---

### 69. 打家劫舍 【中等】

```cpp
int rob(vector<int>& nums) {
    int prev2 = 0, prev1 = 0;
    for (int n : nums) {
        int cur = max(prev1, prev2 + n);
        prev2 = prev1; prev1 = cur;
    }
    return prev1;
}
```

---

### 70. 零钱兑换 【中等】（完全背包）

**题目**：给定硬币面额数组和目标金额，求最少用多少枚硬币。

```cpp
int coinChange(vector<int>& coins, int amount) {
    vector<int> dp(amount + 1, INT_MAX);
    dp[0] = 0;
    for (int i = 1; i <= amount; i++) {
        for (int coin : coins) {
            if (coin <= i && dp[i - coin] != INT_MAX)
                dp[i] = min(dp[i], dp[i - coin] + 1);
        }
    }
    return dp[amount] == INT_MAX ? -1 : dp[amount];
}
```

---

### 71. 最长递增子序列 【中等】（LIS）

```cpp
// O(n log n) 版本（patience sorting 思想）
int lengthOfLIS(vector<int>& nums) {
    vector<int> tails;  // tails[i] = 长度为 i+1 的递增子序列的最小末尾
    for (int n : nums) {
        auto it = lower_bound(tails.begin(), tails.end(), n);
        if (it == tails.end()) tails.push_back(n);
        else *it = n;
    }
    return tails.size();
}
```

---

### 72. 分割等和子集 【中等】（0/1背包）

**题目**：判断数组是否能分成两个等和子集。

```cpp
bool canPartition(vector<int>& nums) {
    int sum = accumulate(nums.begin(), nums.end(), 0);
    if (sum % 2) return false;
    int target = sum / 2;
    vector<bool> dp(target + 1, false);
    dp[0] = true;
    for (int n : nums)
        for (int j = target; j >= n; j--)  // 0/1 背包：从大到小遍历
            dp[j] = dp[j] || dp[j - n];
    return dp[target];
}
```

---

### 73. 最长有效括号 【困难】

```cpp
int longestValidParentheses(string s) {
    int n = s.size(), ans = 0;
    vector<int> dp(n, 0);  // dp[i] = 以 s[i] 结尾的最长有效括号长度
    for (int i = 1; i < n; i++) {
        if (s[i] == ')') {
            if (s[i-1] == '(') {
                dp[i] = (i >= 2 ? dp[i-2] : 0) + 2;
            } else if (dp[i-1] > 0) {
                int j = i - dp[i-1] - 1;
                if (j >= 0 && s[j] == '(')
                    dp[i] = dp[i-1] + 2 + (j > 0 ? dp[j-1] : 0);
            }
            ans = max(ans, dp[i]);
        }
    }
    return ans;
}
```

---

## 十六、多维动态规划（5 题）

---

### 74. 最长回文子串 【中等】

```cpp
string longestPalindrome(string s) {
    int n = s.size(), start = 0, maxLen = 1;
    auto expand = [&](int l, int r) {
        while (l >= 0 && r < n && s[l] == s[r]) { l--; r++; }
        if (r - l - 1 > maxLen) { maxLen = r - l - 1; start = l + 1; }
    };
    for (int i = 0; i < n; i++) { expand(i, i); expand(i, i+1); }  // 奇偶中心
    return s.substr(start, maxLen);
}
```

---

### 75. 最长公共子序列 【中等】（LCS）

```cpp
int longestCommonSubsequence(string text1, string text2) {
    int m = text1.size(), n = text2.size();
    vector<vector<int>> dp(m+1, vector<int>(n+1, 0));
    for (int i = 1; i <= m; i++)
        for (int j = 1; j <= n; j++) {
            if (text1[i-1] == text2[j-1]) dp[i][j] = dp[i-1][j-1] + 1;
            else dp[i][j] = max(dp[i-1][j], dp[i][j-1]);
        }
    return dp[m][n];
}
```

---

### 76. 编辑距离 【中等】

**题目**：给两个字符串，求将一个转换为另一个需要的最少操作数（插入/删除/替换）。

```cpp
int minDistance(string word1, string word2) {
    int m = word1.size(), n = word2.size();
    vector<vector<int>> dp(m+1, vector<int>(n+1));
    for (int i = 0; i <= m; i++) dp[i][0] = i;
    for (int j = 0; j <= n; j++) dp[0][j] = j;
    for (int i = 1; i <= m; i++)
        for (int j = 1; j <= n; j++) {
            if (word1[i-1] == word2[j-1]) dp[i][j] = dp[i-1][j-1];
            else dp[i][j] = 1 + min({dp[i-1][j],    // 删除
                                      dp[i][j-1],    // 插入
                                      dp[i-1][j-1]}); // 替换
        }
    return dp[m][n];
}
```

---

## 十七、技巧题（5 题）

---

### 77. 只出现一次的数字 【简单】（位运算）

```cpp
int singleNumber(vector<int>& nums) {
    int ans = 0;
    for (int n : nums) ans ^= n;  // 相同数异或为0，0异或任何数为本身
    return ans;
}
```

---

### 78. 多数元素 【简单】（Boyer-Moore 投票）

```cpp
int majorityElement(vector<int>& nums) {
    int candidate = nums[0], count = 1;
    for (int i = 1; i < nums.size(); i++) {
        if (count == 0) { candidate = nums[i]; count = 1; }
        else if (nums[i] == candidate) count++;
        else count--;
    }
    return candidate;
}
```

---

### 79. 下一个排列 【中等】

**解题思路**：
1. 从右向左找第一个下降位置 i（nums[i] < nums[i+1]）
2. 从右向左找第一个大于 nums[i] 的位置 j，交换
3. 翻转 i+1 到末尾

```cpp
void nextPermutation(vector<int>& nums) {
    int n = nums.size(), i = n - 2;
    while (i >= 0 && nums[i] >= nums[i+1]) i--;  // 找下降点
    if (i >= 0) {
        int j = n - 1;
        while (nums[j] <= nums[i]) j--;
        swap(nums[i], nums[j]);
    }
    reverse(nums.begin() + i + 1, nums.end());
}
```

---

### 80. 寻找重复数 【中等】（Floyd 判圈，O(1)空间）

**解题思路**：将数组转化为链表（nums[i] 作为下一个节点），因为有重复数必然有环

```cpp
int findDuplicate(vector<int>& nums) {
    int slow = nums[0], fast = nums[0];
    do { slow = nums[slow]; fast = nums[nums[fast]]; } while (slow != fast);
    slow = nums[0];
    while (slow != fast) { slow = nums[slow]; fast = nums[fast]; }
    return slow;
}
```

---

## 附录：嵌入式面试算法考察重点

### 高频题型（嵌入式岗更关注）

| 题型 | 考察原因 | 代表题目 |
|------|---------|---------|
| **链表操作** | 嵌入式中无法用 STL，手写链表 | 反转链表、LRU 缓存 |
| **位运算** | 硬件寄存器操作，位字段 | 只出现一次的数字 |
| **环形缓冲区** | UART/CAN DMA 缓冲区经典实现 | 自己实现 ring buffer |
| **排序** | 传感器数据排序、优先级调度 | 快排、归并、堆排 |
| **二分查找** | 参数表查找、校准表插值 | 搜索旋转排序数组 |
| **状态机** | FreeRTOS 任务状态管理 | 括号生成、字符串解析 |

### 手写无锁环形缓冲区（面试必考）

```cpp
// SPSC (Single Producer Single Consumer) 无锁环形缓冲区
// 用于 ISR(生产者) 和 任务(消费者) 之间的数据传递
template<typename T, size_t N>
class RingBuffer {
    T buf[N];
    std::atomic<size_t> head{0};  // 读指针（消费者更新）
    std::atomic<size_t> tail{0};  // 写指针（生产者更新）
public:
    bool push(const T& item) {
        size_t t = tail.load(std::memory_order_relaxed);
        size_t next = (t + 1) % N;
        if (next == head.load(std::memory_order_acquire)) return false;  // 满
        buf[t] = item;
        tail.store(next, std::memory_order_release);
        return true;
    }
    bool pop(T& item) {
        size_t h = head.load(std::memory_order_relaxed);
        if (h == tail.load(std::memory_order_acquire)) return false;  // 空
        item = buf[h];
        head.store((h + 1) % N, std::memory_order_release);
        return true;
    }
    bool empty() { return head.load() == tail.load(); }
    bool full()  { return (tail.load() + 1) % N == head.load(); }
};
```

### 快速排序手写（面试常考）

```cpp
// 随机化快排（防止最坏情况）
int partition(vector<int>& nums, int l, int r) {
    int pivot_idx = l + rand() % (r - l + 1);
    swap(nums[pivot_idx], nums[r]);
    int pivot = nums[r], i = l - 1;
    for (int j = l; j < r; j++)
        if (nums[j] <= pivot) swap(nums[++i], nums[j]);
    swap(nums[++i], nums[r]);
    return i;
}

void quickSort(vector<int>& nums, int l, int r) {
    if (l >= r) return;
    int mid = partition(nums, l, r);
    quickSort(nums, l, mid - 1);
    quickSort(nums, mid + 1, r);
}
```

### 二叉树遍历迭代版（面试手写）

```cpp
// 迭代后序遍历（最难，用两个栈或一个栈+标记）
vector<int> postorderTraversal(TreeNode* root) {
    vector<int> res;
    stack<TreeNode*> st;
    TreeNode *prev = nullptr;
    while (root || !st.empty()) {
        while (root) { st.push(root); root = root->left; }
        root = st.top(); st.pop();
        if (!root->right || root->right == prev) {
            res.push_back(root->val);
            prev = root; root = nullptr;
        } else {
            st.push(root);
            root = root->right;
        }
    }
    return res;
}
```

---

> 文档版本：v1.0 | 创建日期：2026-06-01  
> 内容：LeetCode Hot 100 全部题目 C++ 题解，按题型分类，含思路分析+复杂度分析+嵌入式专项
