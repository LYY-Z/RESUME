1. 阅读xarm_teleop的三个文档，学习xarm_teleop模块的SDK改造过程、问题排查与解决方案，以及发布流程的优化。
2. 现在修改完publish下的代码，xarm_teleop模块可以运行，但是publish是由src下运行build_publish_all.sh，从install复制来的，所以主要是要修改src下的代码，使得build_publish_all.sh脚本能够正确地从install目录复制文件，并且在运行时能够正确地找到这些文件。
3. 现在xarm_teleop模块虽然能正常运行，但是运行结果有问题，leader和follower的控制不是并行的，而是串行的，运行一段时间甚至会失控，导致控制效果不理想。需要分析这个问题的原因，并且提出解决方案，使得leader和follower能够真正并行地进行控制。
4. /home/nvidia/lyy_ws/catkin_ws/src/xarm_ros2_ws/src/xarm_teleop下的代码为未经过SDK改造的源代码，可以供参考，/home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/scripts下的代码恢复成不依赖start_xarm_teleop.sh脚本的版本，可以在publish下直接运行进行测试，可以通过start_xarm_teleop.sh脚本、也可以直接通过scripts下的脚本进行测试
5. 解决以上的问题，并且新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。

1. 现在xarm_teleop模块的脚本都可以运行了，但运行的效果不理想，leader和follower的控制刚开始是并行的，但是抖动有点严重，运行一段时间后甚至会失控，导致控制效果不理想。需要分析这个问题的原因，并且提出解决方案，使得leader和follower能够真正并行地进行控制，并且控制效果稳定。
2. 未经过SDK改造的源代码是可以正常运行的，用未经过SDK改造的源代码进行对比分析，看看是否有改动导致了控制效果不理想的问题，或者是否有改动引入了新的问题。


1. 现在运行publish下的脚本，strart_xarm_teleop.sh、scripts下的脚本不能正常运行，检查一下
2.解决以上问题，和之前解决的抖动和失控问题一起，新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。

1. 现在xarm_teleop的运行效果还是有问题，前半段是正常的，但是在要到达初始位置时，两支手臂开始过冲，迅速的失控运动
2. 现在publish下的modules/src下的xarm_ros2、xarm_teleop等等这些都是需要编译的，现在的检测到已编译环境，跳过构建：/home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/../../../../install/setup.bash，会在我编译完ros2之后就失效了，不会编译，并且现在xarm_teleop的编译产物是单独放在prebuilt下的，可以和ros2等其他模块统一一下，放在一起，在start_xarm_teleop脚本中就不负责编译了，只负责运行吧，参考02_xarm_ros2使用文档
3. 解决以上问题，新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。


1. 现在xarm_teleop的运行效果还是有问题，前半段是正常的，但是在要到零点位置时，两支手臂开始过冲，迅速的失控运动，请参考原始代码，认真思考分析这个问题，一次性解决
2. 解决以上问题，新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。

1. 现在xarm_teleop的运行效果还是有问题，前半段是正常的，但是在要到零点位置时，两支手臂都往更大的角度快速的运动，不是往零度过冲，请参考原始代码，认真思考分析这个问题，一次性解决
2. 现在publish下的xarm_teleop模块没有隐藏src下的代码，全暴露了，src下只保留sdk的cpp即可
3. 解决以上问题，新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。
4. 修改docs下对应的xarm_teleop文档，特别是使用文档，修改怎么编译，怎么运行不同的脚本

1. /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/src下的源码，除了sdk的cpp，其他都要隐藏，有prebuilt下的.so就行了
2. 现在的运行状态还是有问题，现象是第一个和第五个关节在要到达零点位置时，正常是要停下来的，但是它们不停止，开始往更大的角度快速的运动，不是往零度过冲，请参考原始代码，认真思考分析这个问题，一次性解决
3. 之前我说的过冲失控，其实都是往更大角度快速运动的现象，不是往零度，可能是因为之前的描述不够准确，导致理解有偏差，请注意区分
4. 解决以上问题，新生成详细的过程文档，包括问题、问题分析的所有完整过程（包括终端运行的所有命令和结果）、解决方案的所有完整过程、最终验证的过程和结果，以及关键文件修改清单等内容，形成一个完整的文档，供后续参考和使用。


1. /home/nvidia/lyy_ws/catkin_ws/src/x_air/publish/modules/src/xarm_teleop/src下的源码，除了sdk的cpp，其他都要隐藏，包括hpp文件
2. 现在失控问题解决了，解决方案是将xarm_teleop_sdk_impl中的双向同步改为单向同步，只是把leader的状态赋给follower，而不把follower的状态赋给leader
```
inline void sync_references(TeleopSession &sess) {
    auto leader_arm_resp = sess.leader_state->arm_state().get_all_responses();
    auto follower_arm_resp = sess.follower_state->arm_state().get_all_responses();

    auto leader_hand_resp = sess.leader_state->hand_state().get_all_responses();
    auto follower_hand_resp = sess.follower_state->hand_state().get_all_responses();

    // sess.leader_state->arm_state().set_all_references(follower_arm_resp);
    // sess.leader_state->hand_state().set_all_references(follower_hand_resp);

    sess.follower_state->arm_state().set_all_references(leader_arm_resp);
    sess.follower_state->hand_state().set_all_references(leader_hand_resp);
}
```
3. 同时还把源代码中的一个问题：当左臂是主臂，右臂是从臂时，左右臂初始化阶段是正常的，但是在进入控制循环后，左臂和右臂会突然快速地往零度运动，导致失控，但是这个问题在SDK化后的代码已经解决了，但是源代码还是有这个问题
4. 分析SDK化后的代码和源代码，生成一个文档，说明为什么单向同步可以解决SDK化后代码的失控问题，同时分析说明为什么SDK化后的代码两个臂都可以正常运动，是如何修复源代码的问题的，两份代码有什么区别
5. 只操作1的需求，需求2、3、4只分析代码，并给出完整的结论在文档中

1. x_air/publish/modules/src/xarm_teleop下不要有编译产物，同时src下也不要有controller和xarm_port的文件夹，只保留xarm_teleop_sdk_impl.cpp即可
1. 但是源代码中的问题是，两支臂都同时快速往零点运动，不只是follow臂，同时分析一下源代码是双向同步还是单向同步
2. 进一步完善一下04_xarm_teleop使用文档，主要是完善新 SDK 接口调用部分，可以参考01_xarm_can_SDK使用文档里对SDK的使用说明，同时调整一下文档的逻辑顺序，以及其他的一些部分，让文档更完整详细有逻辑

1. 不是的，prebuildt下的.so要留着，要删掉build、install、log这些编译产物，以及.vscode也要删掉
2. 但是/home/nvidia/lyy_ws/catkin_ws/src/x_air_chage下的源码与xarm_ros2_ws的源码是差不多的，但是这个源代码都是可以正常运行的，详细分析一下是为什么，生成新的文档说明SDK化的失控问题和解决，以及源代码问题以及解决方案

1. /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/script下的脚本，运行./build_publish_all.sh脚本后，在publish下的xarm_teleop模块中只保留launch_unilateral.sh和launch_unbilateral_ros2.sh这两个脚本，其他脚本都不要复制到publish下
2. /home/nvidia/lyy_ws/catkin_ws/src/x_air/src/xarm_teleop/control下的cpp，运行./build_publish_all.sh脚本后，在publish下的xarm_teleop模块中只保留xarm_unilateral_control.cpp和launch_unilateral_ros2.cpp这两个cpp，其他cpp都不要复制到publish下
3. /home/nvidia/lyy_ws/catkin_ws/src/x_air/src下的模块，运行./build_publish_all.sh脚本后，在publish/modules下的模块中只保留xarm_teleop、xarm_description、xarm_ros2模块，其他模块都不要复制到publish下
4. 修改完以上三点之后，系统测试publish下的xarm_can的examples程序、modules下的xarm_ros2的程序、xarm_teleop下的launch_unilateral.sh和launch_unbilateral_ros2.sh这两个脚本，看看是否都能正常运行，改bug并且重试，直到都能正常运行为止，记录下测试的过程和结果，以及遇到的问题和解决方案，生成新的文档说明这个过程
5. 完善04_xarm_teleop使用文档，参考01_xarm_can_SDK使用文档里对SDK的使用说明，以及参考02_xarm_ros2_SDK使用文档。同时调整一下文档的逻辑顺序，以及其他的一些部分，让文档更完整详细有逻辑，同时修改完善06_xarm_teleop改造详细说明、05_xarm_teleop源码分析说明文档
6. 将文档18和19合并成一个新的文档，说明x_arm_teleop的过冲失控问题和解决方案，以及与x_air_chage的对比分析，内容可以优化，但不要删减
7. 将文档14、15、16、17合并成一个新的文档，说明x_arm_teleop的发布架构问题和解决方案，以及与未改造源码的对比分析，内容可以优化，但不要删减
8. 根据现在的SDK改造情况，以及参考现有的文档，重新写SDK化改造的总文档，从最初的xarm_can到src下的所有模块的SDK化改造，发布架构的设计与优化，遇到的问题和解决方案，以及xarm_teleop的过冲失控问题和解决方案，形成一个完整的文档，供后续参考和使用。
9. 以上所有的文档都要完整详细，内容充实有逻辑


1. 运行xarm_teleop模块下的两个脚本，按CTRL+C停止运行，无法正常停止，需要强制关闭终端才能停止，分析一下这个问题的原因，并且提出解决方案，进行修改
2. 继续完善文档23_SDK化改造总文档，除了publish下的三个模块要说明如何改造，其他模块也要说明，比如xarm_ik、xarm_ui、lerobot_collector等等这些模块的改造情况，可以参考已有的文档和12_SDK化改造方案文档，同时要在最开始列一个表格，说明那些模块是依赖原始can库的，哪些模块是需要隐藏源码的，改造了哪些模块
3. 04_xarm_teleop使用文档中，6. 对外 SDK 二次开发的部分，对API的说明不够详细，排版也不好看，参照01_xarm_can_SDK使用文档中对SDK的使用说明，以及参考xarm_teleop_sdk.h,重新写一下这个部分，说明每个API的功能、参数、返回值，以及使用示例，同时调整一下排版，让文档更清晰易读
4. 00_x_air整体使用文档总结一下docs下的所有文档，完善提供文档入口

1. 测试lerobot_collector、multi_realsense模块能否正常运行，如果不能正常运行，分析一下原因，并且提出解决方案，进行修改
2. 测试可以运行之后，因为lerobot_collector内部的文件xarm_deploy_direct依赖了原来的can库，为了不暴露can库源码，需要将其依赖的can库编成二进制文件，与xarm_deploy_direct放在一起发布，将lerobot_collector、multi_realsense模块也发布到publish，同时要保证在publish下可运行

1. 不要在lerobot_collector中加脚本，直接运行py文件，现在py文件不管在src下还是publish下都无法正常运行，继续检查改错，直到都可以正常运行
2. 将这次和上次的修改的过程和结果记录下来，生成新的文档说明这个过程，包括遇到的问题和解决方案，以及最终验证的过程和结果
3. 生成新的说明文档，说明lerobot_collector模块的功能、架构、与xarm_teleop的关系，以及如何使用这个模块，包括如何运行py文件，如何将其依赖的can库编成二进制文件等等，同时说明这个模块的发布情况，以及与原始代码的区别和改动情况，都详细说明，我完全不清楚
4. 生成新的说明文档，说明multi_realsense模块的功能、架构，以及如何使用这个模块，包括如何运行文件等等，同时说明这个模块的发布情况，以及与原始代码的区别和改动情况，都详细说明，我完全不清楚