# YOLOv5 模型部署到九联 Whale 开发板完整流程

---

## 第一阶段：Linux PC环境准备

### 1.1 安装Miniconda

```bash
# 下载Miniconda
wget -c https://mirrors.bfsu.edu.cn/anaconda/miniconda/Miniconda3-latest-Linux-x86_64.sh

# 添加执行权限并安装
chmod +x Miniconda3-latest-Linux-x86_64.sh
bash Miniconda3-latest-Linux-x86_64.sh

# 安装完成后，重启终端或执行：
source ~/.bashrc
```

**注意事项：**
- 安装时选择"yes"来初始化conda
- 如果提示conda命令找不到，需要手动配置环境变量

### 1.2 创建专用Conda环境

```bash
# 创建Python 3.8环境（RKNN-Toolkit2推荐版本）
conda create -n rknn_toolkit2 python=3.8 -y

# 激活环境
conda activate rknn_toolkit2
```
![alt text](<屏幕截图 2025-11-01 134140.png>)
![alt text](<屏幕截图 2025-11-01 134149.png>)
**版本注意事项：**
- **必须使用Python 3.8**（RKNN-Toolkit2对3.9+支持不佳）
- 环境名称建议用`rknn_toolkit2`便于识别

### 1.3 安装系统依赖

```bash
# 更新系统包
sudo apt update

# 安装基础编译工具
sudo apt install -y build-essential cmake git wget

# 安装交叉编译工具链（必须）
sudo apt install -y gcc-aarch64-linux-gnu g++-aarch64-linux-gnu

# 验证交叉编译器
aarch64-linux-gnu-gcc --version
```
![alt text](<屏幕截图 2025-11-01 134221.png>)
---

## 第二阶段：安装RKNN-Toolkit2 (Linux环境)

### 2.1 从官网下载 RKNN-Toolkit2

```bash
# 下载地址（这里下载的是v1.6.0版本）
https://gitcode.com/gh_mirrors/rk/rknn-toolkit2/tree

# 进入工具包目录
cd rknn-toolkit2-v1.6.0/rknn-toolkit2
```

### 2.2 安装Python依赖

```bash
# 确保在conda环境中
conda activate rknn_toolkit2

# 查看 packages 下的安装包，选择对应 python 版本
cd packages
ls

# 安装基础依赖（使用cp38对应Python 3.8）
pip install -r requirements_cp38-1.6.0.txt

# 安装numpy（有时需要单独安装）
pip install numpy
```
![alt text](9798d1addef8516ef2115fd69f6b6dec.png)
### 2.3 安装RKNN-Toolkit2 Wheel包

```bash
# 查看可用的wheel包
ls packages/

# 安装对应的wheel包（文件名可能略有不同）(选择对应 python 版本)
pip install rknn_toolkit2-1.6.0+81f21f4d-cp38-cp38-linux_x86_64.whl
```
![alt text](b2db132ef17302844d57bb3f99f119d5.png)
**版本兼容关键点：**
- 记录你安装的RKNN-Toolkit2版本号
- 后续所有步骤都要基于这个版本

---

## 第三阶段：onnx 模型 转 rknn
### 3.1 数据准备 
#### 基于 rknn-toolkit2-v1.6.0/rknpu2/examples/ 下的 rknn_yolov5_demo 项目
- 修改 convert_rknn_demo/yolov5下的 onnx2rknn.py 文件
![alt text](image-3.png)
![alt text](image-4.png)

- platform 为 rk3588
- 将要转换的 onnx 模型放在 onnx_models 文件夹下
  ![alt text](image-5.png)
- im_file 为测试图片的路径
- 修改data.txt内容为测试图片
  ![alt text](image-2.png)

### 3.2 模型转换
```bash
python onnx2rknn.py
```
  ![alt text](image-6.png)
- 转换得到的rknn在rknn_models 文件夹下
  ![alt text](image-7.png)


## 第四阶段：程序编译

#### 也是基于 rknn-toolkit2-v1.6.0/rknpu2/examples/ 下的 rknn_yolov5_demo 项目

### 4.1 准备数据
- 将 rknn 放到 model 下的 RK3588
  ![alt text](image-8.png)
-   p5为模型测试图片
  ![alt text](image-11.png)
- 修改 coco_80_label_list.txt 为自己模型的类别
  ![alt text](image-10.png)
- 将include/postprocess.h 的 OBJ_CLASS_NUM 改为自己模型的类别数量
  ![alt text](image-18.png)

### 4.2 进入 rknn_yolov5_demo 目录
```bash
cd /home/l/catkin_ws/src/rknn-toolkit2-v1.6.0/rknpu2/examples/rknn_yolov5_demo
```

### 4.3 查看可用的编译脚本
```bash
ls build-*.sh
```
你应该看到：
- `build-linux_RK3588.sh` ← **这个就是我们要用的！**

### 4.4 修改编译脚本（如果需要）
```bash
# 查看编译脚本内容
cat build-linux_RK3588.sh
```

**检查关键配置：**
```bash
#!/bin/bash

set -e

TOOLS_DIR=$(dirname $0)
cd $TOOLS_DIR/../
mkdir -p build
cd build

# 检查这一行，确保交叉编译器路径正确
cmake -DCMAKE_TOOLCHAIN_FILE=../platforms/linux/aarch64-gnu.toolchain.cmake ..
make -j4
```

### 4.5 执行编译
```bash
# 给脚本执行权限
chmod +x build-linux_RK3588.sh

# 执行编译
./build-linux_RK3588.sh
```
![alt text](image-12.png)

- 如果编译报错如下
![alt text](<屏幕截图 2025-11-01 200020.png>)
- 查看 rknpu2/examples/3rdparty/mpp/Linux/aarch64 下的librockchip_mpp.so 的后缀是否正确，可能多了一个.a
![alt text](image-17.png)

### 4.6 验证编译结果
```bash
# 进入安装目录
cd /home/l/catkin_ws/src/rknn-toolkit2-v1.6.0/rknpu2/examples/rknn_yolov5_demo/install/rknn_yolov5_demo_Linux

# 验证文件
ls -la
```
![alt text](image-13.png)

**应该看到：**
- `rknn_yolov5_demo` (可执行文件)
- `model/` 目录（包含模型和测试图片）
- `lib/` 目录（包含运行时库）

### 4.7 验证可执行文件格式
```bash
file rknn_yolov5_demo
# 应该显示：ELF 64-bit LSB executable, ARM aarch64
```
![alt text](image-14.png)
**关键检查：**
- 必须确认是ARM aarch64格式，不是x86_64
- 如果显示x86_64，说明用了错误的编译器

---

## 第五阶段：部署到 Unionpi Whale

### 5.1 传输到 Windows
用以下任一方式将 `rknn_yolov5_demo_Linux` 传输到 Windows：
- U盘复制
- scp 命令
- 共享文件夹
- 如果是远程连接，直接下载 rknn_yolov5_demo_Linux2 文件夹到 hdc.exe 同级目录

在 Windows 上将 `rknn_yolov5_demo_Linux` 文件夹，放到与hdc.exe 同级目录下。


### 5.2 连接开发板
在 hdc.exe 所在目录下，打开终端，在 Windows cmd 中：
```cmd
# 检查连接
hdc list targets
# 应该显示设备ID
```
![alt text](image-15.png)

### 5.3 传输文件到开发板
```cmd
# 传输到开发板
hdc file send rknn_yolov5_demo_Linux /data/rknn_yolov5_demo_Linux4

# 验证传输
hdc shell "ls -la /data/rknn_yolov5_demo_Linux4"
```
![alt text](image-16.png)
---

## 第六阶段：在开发板上运行

### 6.1 运行 yolov5 家养植物病虫害识别程序
```cmd
# 进入开发板shell
hdc shell

# 进入程序目录
cd /data/rknn_yolov5_demo_Linux4

# 添加执行权限
chmod +x rknn_yolov5_demo

# 设置库路径
export LD_LIBRARY_PATH=./lib:$LD_LIBRARY_PATH

# 运行程序
./rknn_yolov5_demo ./model/RK3588/yolov5s-640-640_rk3588.rknn ./model/p5.jpg
```

### 6.2 成功结果

![alt text](image-19.png)
```bash
成功指标：
1. 模型加载成功：RKNN模型正常加载，输入输出属性正确解析
2. 推理执行正常：单次推理耗时约18.95ms
3. 后处理工作正常：检测到6个有效目标，最终保留1个
4. 检测结果正确：识别出"powdery_mildew"（白粉病），置信度57.3%
5. 性能稳定：10次循环平均耗时16.4ms
6. 输出保存成功：结果保存到./out.jpg
```

将开发板中的检测结果图片out.jpg 传输到Windows
```bash
hdc file recv /data/rknn_yolov5_demo_Linux4/out.jpg ./  //要退出开发板 shell
```
![alt text](image-21.png)


如果如图报错
![alt text](<屏幕截图 2025-11-03 225554.png>)
原因：rknn 模型和程序不匹配，程序是基于三个输出的，模型只有一个输出
- 解决方法一：用瑞芯微的yolov5 源码去转换pt->onnx，再在linux下再转换rknn，用netron看模型结构，看输出数量是否正确，要跟下图一样有三个输出
![alt text](image-20.png)
- 解决方法二：修改后处理程序，以匹配一个输出的模型（建议还是直接换模型方便一点）

