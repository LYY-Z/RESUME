1. x_air/src/xarm_can/examples/demo.cpp调用的是x_air/src/xarm_can/src/xarm中的xaem_can的原始函数，可以正常运行，正常控制关节电机，以及读取状态
2. x_air/src/xarm_can/sdk/examples/sdk_cpp_basic_test.cpp和sdk_python_basic_test.py调用的是封装的sdk：x_air/src/xarm_can/sdk/src/xarm_can_sdk.cpp中的函数，目前sdk中的函数可以正常控制关节电机，但是无法正常读取状态，并且程序运行到最后电机无法失能程序就退出了，对比原始代码和sdk代码，完善修改，以及修改x_air/src/xarm_can/sdk/examples/下的两个demo，在控制电机的同时，能够正确读取状态，并且输出到屏幕上，方便调试和验证功能的正确性。
3. 按照task-docs.md中的要求，输出详细的文档

1. x_air/src/xarm_can/sdk/examples/下的两个demo，最后要让关节都回零，然后失能退出，现在还是不能正常读取状态，都是0，对比源代码和封装的sdk代码，看看是不是封装的sdk本身就有问题，导致demo有问题，或者是demo有问题，一步步详细排查
2. 按照task-docs.md中的要求，输出详细的文档


1. 修改x_air/src/xarm_can/sdk/examples/下的两个demo，0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07是前七个关节电机，0x08是夹爪电机，对于关节电机的测试逻辑基本保持不变，夹爪的测试除了测试mit控制，还要测试开合控制，最后让所有电机回零失能退出，确保状态读取正常，输出到屏幕上
2. 按照task-docs.md中的要求，输出详细的文档，技术文档和学习文档中，要详细解释x_air/src/xarm_can/src/xarm，我现在基本看不懂代码和里面的逻辑，很混乱；以及详细解释sdk封装的方法以及封装后的代码和逻辑，我也基本看不懂代码和里面的逻辑