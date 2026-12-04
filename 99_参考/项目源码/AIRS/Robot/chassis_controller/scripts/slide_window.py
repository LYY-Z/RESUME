#!/usr/bin/env python3
import random
from collections import deque
from typing import Union, Optional

class SlidingWindow:
    """
    高效的固定容量滑动窗口求和与统计工具。

    该类维护一个最多包含 `capacity` 个元素的先进先出（FIFO）窗口，
    支持 O(1) 时间复杂度的元素添加、窗口和、均值及最新值查询。
    适用于实时数据流处理、移动平均计算、传感器平滑等场景。

    特点：
        - 使用双端队列（deque）实现高效的头部弹出与尾部追加；
        - 显式维护当前元素数量（_size）和总和（_current_sum），避免重复计算；
        - 均值（mean）基于当前窗口中实际元素数量（动态分母），而非固定容量；
        - 支持 Python 内置的 len() 和布尔判断（__len__, __bool__）。

    示例：
        >>> sw = SlidingWindow(capacity=3)
        >>> sw.add(1)  # sum=1, mean=1.0
        >>> sw.add(2)  # sum=3, mean=1.5
        >>> sw.add(3)  # sum=6, mean=2.0
        >>> sw.add(4)  # sum=9 (1 被移出), mean=3.0
    """

    def __init__(self, capacity: int) -> None:
        """
        初始化滑动窗口。

        参数:
            capacity (int): 窗口的最大容量，必须为正整数。

        异常:
            ValueError: 当 capacity <= 0 时抛出。
        """
        if capacity <= 0:
            raise ValueError("Window capacity must be a positive integer.")
        self._capacity: int = capacity
        self.window: deque = deque()
        self._current_sum: float = 0.0
        self._size: int = 0  # 当前窗口中实际元素数量，用于避免频繁调用 len()

    def add(self, value: float) -> float:
        """
        向窗口尾部添加一个新值，并自动维护窗口容量。

        如果窗口已满（元素数量等于 capacity），则自动移除最旧的元素（窗口头部），
        然后将新值加入尾部，并更新当前总和。

        参数:
            value (float): 要加入窗口的数值（支持 int 或 float）。

        返回:
            float: 添加后当前窗口内所有元素的总和。
        """
        self.window.append(value)
        self._current_sum += value
        self._size += 1

        if self._size > self._capacity:
            removed = self.window.popleft()
            self._current_sum -= removed
            self._size -= 1

        return self._current_sum

    @property
    def sum(self) -> float:
        """
        获取当前窗口中所有元素的总和。

        返回:
            float: 窗口元素之和；若窗口为空，返回 0.0。
        """
        return self._current_sum

    @property
    def mean(self) -> float:
        """
        获取当前窗口中元素的算术平均值。

        平均值基于当前窗口中**实际存在的元素数量**（即动态分母），
        而非窗口的最大容量。例如，若 capacity=5 但只添加了 2 个数，
        则 mean = (a + b) / 2。

        返回:
            float: 当前平均值；若窗口为空，返回 0.0。
        """
        return self._current_sum / self._size if self._size > 0 else 0.0

    @property
    def last(self) -> Optional[float]:
        """
        获取窗口中最新加入的元素（即最近一次通过 add() 添加的值）。

        返回:
            float 或 None: 若窗口非空，返回最新元素；否则返回 None。
        """
        return self.window[-1] if self._size > 0 else None

    def __len__(self) -> int:
        """
        返回当前窗口中实际包含的元素数量。

        该值满足：0 <= len(self) <= self._capacity。

        返回:
            int: 当前元素个数。
        """
        return self._size

    def __bool__(self) -> bool:
        """
        支持布尔判断：当窗口非空时返回 True，否则返回 False。

        示例:
            if sliding_window:
                print("已有数据")
        """
        return self._size > 0
    

def test_sliding_window():
    # 多组测试参数
    test_cases = [
        (1, 10),
        (3, 5),
        (5, 20),
        (10, 50),
        (100, 1000)
    ]
    
    for window_size, total_elements in test_cases:
        print(f"Testing window_size={window_size}, total_elements={total_elements}")
        
        # 生成随机数据
        data = [random.randint(-100, 100) for _ in range(total_elements)]
        
        sw = SlidingWindow(window_size)
        
        for i, val in enumerate(data):
            # 使用滑动窗口方法计算
            sw_sum = sw.add(val)
            
            # 直接求和验证（取最后 window_size 个元素）
            direct_sum = sum(data[max(0, i - window_size + 1): i + 1])
            
            if sw_sum != direct_sum:
                print(f"❌ Mismatch at index {i}: sliding_window={sw_sum}, direct_sum={direct_sum}")
                print(f"Window: {list(sw.window)}")
                print(f"Expected slice: {data[max(0, i - window_size + 1): i + 1]}")
                return False
        
        print(f"✅ All tests passed for window_size={window_size}")
    
    # 边界测试：窗口大小为0（虽然可能不常见，但可以处理）
    print("\nTesting edge cases...")
    
    # 单元素窗口
    sw_single = SlidingWindow(1)
    sw_single.add(10)
    sw_single.add(20)
    if sw_single.sum != 20:
        print(f"❌ Single element window test failed")
        return False
    print("✅ Single element window test passed")
    
    print("\n🎉 All tests passed!")
    return True

# 运行测试
test_sliding_window()