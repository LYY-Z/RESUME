# 基于YOLOv8的家养植物常见病害检测模型

## 一、项目概述
基于YOLOv8目标检测算法，实现对5种家养植物常见病害的实时识别与定位。

## 二、数据集构建与标注
### 2.1 病害类别确定
经过文献调研和实际需求分析，目前先确定了5种家养植物最常见病害（后续会增加更多）：
powdery_mildew - 白粉病（真菌性病害）

black_spot - 黑斑病（真菌性病害）

anthracnose - 炭疽病（真菌性病害）

spider_mite - 红蜘蛛（虫害）

aphid - 蚜虫（虫害）

### 2.2 数据采集与整理
共收集150张病害图像样本（每个类别30张）
![alt text](image-1.png)

### 2.3 数据标注与预处理
- 使用labelImg工具进行精细标注

- 采用YOLO格式的边界框标注
![alt text](image.png)
- 完成所有150张图像的病害区域标注工作

- 生成对应的TXT标注文件
![alt text](image-9.png)

## 三、深度学习环境配置
### 3.1 开发环境搭建
- 安装Anaconda + CUDA深度学习环境

- 创建独立的Python虚拟环境yolo

- 配置GPU加速支持，确保训练效率
![alt text](image-2.png)

### 3.2 YOLOv8框架部署
- 下载Ultralytics YOLOv8源码

- 安装依赖库：torch, opencv-python, ultralytics等

- 验证环境完整性，确保所有组件正常工作
  ![alt text](image-3.png)

## 四、模型训练
### 4.1 数据集划分与配置
- 将数据集放在根目录下datasets\bvn
- 将原图片分为train（训练集）和val（验证集）
- 将yolo标签文件分为train（训练集）和val（验证集）
![alt text](image-5.png)
- 修改yolo-bvn.yaml配置文件，定义数据集路径和类别信息
![alt text](image-4.png)

### 4.2 模型训练代码编写与参数设置
![alt text](image-6.png)

### 4.3 训练过程监控
- 启用自动混合精度训练（AMP）
- 实时监控损失函数变化：box_loss, cls_loss, df1_loss
- 跟踪关键指标：精确率、召回率、mAP等
- 训练完成50个epoch，模型收敛良好
![alt text](image-7.png)

## 五、模型验证与测试

### 5.1 实时检测代码开发
![alt text](image-10.png)

### 5.2 检测结果

#### spider_mite 红蜘蛛病害

![alt text](<屏幕截图 2025-10-13 131943.png>)

#### anthracnose 炭疽病

![alt text](<屏幕截图 2025-10-13 131816.png>)

#### black_spot 黑斑病

![alt text](<屏幕截图 2025-10-13 131701.png>)

#### powdery_mildew 白粉病

![alt text](<屏幕截图 2025-10-13 131617.png>)

## 六、后续优化方向
#### 扩大数据集规模，提升模型泛化能力
#### 部署到香橙派