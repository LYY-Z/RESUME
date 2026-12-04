# 智慧植物养护系统 - YOLOv5病虫害检测模型训练文档

## 1. 概述

本文档详细介绍如何训练YOLOv5病虫害检测模型,并将其转换为RKNN格式用于RK3588 NPU推理。使用**airockchip/yolov5 v7.0**版本,该版本经过瑞芯微优化,支持直接导出3输出头的ONNX模型,可无缝转换为RKNN。

### 1.1 病虫害类别

本项目训练的模型用于检测**5类常见植物病虫害**:

| ID | 类别名称 | 中文名 | 说明 |
|----|---------|-------|------|
| 0 | powdery_mildew | 白粉病 | 叶面白色粉状物 |
| 1 | black_spot | 黑斑病 | 叶片黑色斑点 |
| 2 | anthracnose | 炭疽病 | 叶缘褐色病斑 |
| 3 | spider_mite | 红蜘蛛 | 叶背红色小虫 |
| 4 | aphid | 蚜虫 | 嫩芽绿色小虫 |

### 1.2 技术栈

| 技术 | 版本 | 说明 |
|------|------|------|
| YOLOv5 | airockchip v7.0 | 瑞芯微优化版本 |
| PyTorch | 1.13.0+ | 深度学习框架 |
| ONNX | 1.12.0+ | 模型中间格式 |
| RKNN-Toolkit2 | v1.6.0 | 模型转换工具 |
| Python | 3.8-3.10 | 开发语言 |

---

## 2. 环境准备

### 2.1 项目下载

#### 2.1.1 下载YOLOv5 (瑞芯微版本)

```bash
git clone https://github.com/airockchip/yolov5.git
cd yolov5
git checkout v7.0
```

**重要提示**: 必须使用**airockchip/yolov5**而非官方Ultralytics版本,原因:
- airockchip版本支持`--rknpu`参数导出3输出头ONNX
- 官方版本导出的ONNX不兼容RKNN-Toolkit2

#### 2.1.2 下载RKNN-Toolkit2 （在Linux用，可以在Linux下载）

```bash
git clone https://github.com/airockchip/rknn-toolkit2.git
cd rknn-toolkit2
git checkout v1.6.0
```

#### 2.1.3 下载RKNN Model Zoo (可选，在Linux用)

```bash
git clone https://github.com/airockchip/rknn_model_zoo.git
cd rknn_model_zoo
git checkout v1.6.0
```

**说明**: rknn_model_zoo提供了丰富的模型转换示例和工具脚本。

### 2.2 创建Python虚拟环境

````bash
```bash
# 创建Python 3.9环境
conda create -n yolo python=3.9 -y

# 激活环境
conda activate yolo
```
````

### 2.3 安装依赖

```bash
cd yolov5-master
pip install -r requirements.txt
```

**requirements.txt主要依赖**:
```
torch>=1.13.0
torchvision>=0.14.0
opencv-python>=4.6.0
Pillow>=9.0.0
PyYAML>=6.0
tqdm>=4.64.0
tensorboard>=2.11.0
scipy>=1.9.0
```

### 2.4 代码修改 (兼容PyTorch 2.0+)

由于PyTorch 2.0+版本的安全性更新,需要修改以下文件:

#### 2.4.1 修改train.py

找到`torch.load()`调用,添加`weights_only=False`参数:

```python
# 原代码
ckpt = torch.load(weights, map_location='cpu')

# 修改为
ckpt = torch.load(weights, map_location='cpu', weights_only=False)
```

#### 2.4.2 修改utils/general.py

同样修改`torch.load()`:

```python
# 原代码
ckpt = torch.load(checkpoint, map_location='cpu')

# 修改为
ckpt = torch.load(checkpoint, map_location='cpu', weights_only=False)
```

#### 2.4.3 修改models/experimental.py

```python
# 原代码
model = torch.load(w, map_location=torch.device('cpu'))

# 修改为
model = torch.load(w, map_location=torch.device('cpu'), weights_only=False)
```

**不修改会报错**:
```
FutureWarning: You are using `torch.load` with `weights_only=False`
```

---

## 3. 数据集准备

### 3.1 数据集目录结构

```
yolov5-master/
└── datasets/
    └── coco128/
        ├── images/
        │   ├── train/
        │   │   ├── img001.jpg
        │   │   ├── img002.jpg
        │   │   └── ...
        │   ├── val/
        │   │   ├── img101.jpg
        │   │   └── ...
        │   └── test/
        │       ├── img201.jpg
        │       └── ...
        └── labels/
            ├── train/
            │   ├── img001.txt
            │   ├── img002.txt
            │   └── ...
            └── val/
                ├── img101.txt
                └── ...
```

### 3.2 标注格式 (YOLO格式)

- 使用labelImg工具进行数据标注
- 采用YOLO格式的边界框标注

每个图片对应一个`.txt`文件,格式:

```
<class_id> <x_center> <y_center> <width> <height>
```

**参数说明**:
- `class_id`: 类别ID (0-4)
- `x_center, y_center`: 边界框中心点归一化坐标 (0-1)
- `width, height`: 边界框宽高归一化值 (0-1)

**示例** (img001.txt):
```
0 0.512 0.345 0.123 0.234
3 0.678 0.789 0.089 0.156
```

**解释**:
- 第1行: 白粉病,中心(0.512, 0.345),宽高(0.123, 0.234)
- 第2行: 红蜘蛛,中心(0.678, 0.789),宽高(0.089, 0.156)

### 3.3 配置数据集YAML

创建/修改`data/coco128.yaml`:

```yaml
# 数据集路径
path: ./datasets/coco128  # 数据集根目录
train: images/train       # 训练集 (相对于path)
val: images/val          # 验证集 (相对于path)
test: images/test        # 测试集 (可选)

# 类别定义
names:
  0: powdery_mildew  # 白粉病
  1: black_spot      # 黑斑病
  2: anthracnose     # 炭疽病
  3: spider_mite     # 红蜘蛛
  4: aphid           # 蚜虫
```
---

## 4. 模型训练

### 4.1 下载预训练权重

```bash
wget https://github.com/ultralytics/yolov5/releases/download/v7.0/yolov5s.pt
```

或从[YOLOv5 Releases](https://github.com/ultralytics/yolov5/releases/tag/v7.0)下载。

**预训练权重选择**:

| 模型 | 参数量 | 速度 | 精度 | 推荐场景 |
|------|-------|------|------|---------|
| yolov5n.pt | 1.9M | 最快 | 低 | 资源受限设备 |
| yolov5s.pt | 7.2M | 快 | 中 | **推荐用于RK3588** |
| yolov5m.pt | 21.2M | 中 | 高 | 高精度需求 |
| yolov5l.pt | 46.5M | 慢 | 很高 | 服务器端 |

### 4.2 训练命令

```bash
python train.py \
    --img 640 \
    --batch 16 \
    --epochs 100 \
    --data coco128.yaml \
    --weights yolov5s.pt \
    --workers 4 \
    --device 0
```

**参数详解**:

| 参数 | 值 | 说明 |
|------|---|------|
| `--img` | 640 | 输入图像尺寸 (640x640) |
| `--batch` | 16 | 批次大小 (根据显存调整) |
| `--epochs` | 100 | 训练轮数 |
| `--data` | coco128.yaml | 数据集配置文件 |
| `--weights` | yolov5s.pt | 预训练权重 |
| `--workers` | 4 | 数据加载线程数 |
| `--device` | 0 | GPU ID (CPU用`cpu`) |

**显存不足时调整**:
- RTX 4050 (6GB): `--batch 8 --img 416`
- RTX 3060 (12GB): `--batch 16 --img 640`
- RTX 4090 (24GB): `--batch 32 --img 640`

### 4.3 训练过程

训练启动后会输出:

```
Epoch GPU_mem  box_loss  obj_loss  cls_loss  Instances  Size
  0/99    5.2G   0.04567   0.02341   0.01234       45    640
  1/99    5.3G   0.04123   0.02189   0.01156       48    640
  ...
```

**关键指标**:
- `box_loss`: 边界框回归损失 (越小越好)
- `obj_loss`: 目标置信度损失 (越小越好)
- `cls_loss`: 分类损失 (越小越好)

### 4.4 训练结果

训练完成后,模型保存在`runs/train/exp<N>/weights/`:

```
runs/train/exp5/
├── weights/
│   ├── best.pt       # 验证集上最佳模型
│   └── last.pt       # 最后一个epoch的模型
├── results.png       # 训练曲线图
├── confusion_matrix.png  # 混淆矩阵
└── train_batch0.jpg  # 训练样本可视化
```

**选择模型**:

- 使用`best.pt`进行推理和部署 (验证集精度最高)
- `last.pt`可能过拟合,不推荐

### 4.5 超参数调优

如果首次训练效果不佳,可调整以下参数:

```bash
python train.py \
    --img 640 \
    --batch 16 \
    --epochs 150 \
    --data coco128.yaml \
    --weights yolov5s.pt \
    --hyp data/hyps/hyp.scratch-low.yaml \  # 使用低学习率配置
    --patience 20  # 早停耐心值
```

**常用超参数文件**:
- `hyp.scratch-low.yaml`: 低学习率,适合小数据集
- `hyp.scratch-med.yaml`: 中等学习率 (默认)
- `hyp.scratch-high.yaml`: 高学习率,适合大数据集

---

## 5. 模型验证

### 5.1 使用PT模型检测

```bash
python detect.py \
    --weights runs/train/exp5/weights/best.pt \
    --source datasets/coco128/images/test/ \
    --conf 0.25 \
    --iou 0.45
```

**参数说明**:
- `--conf 0.25`: 置信度阈值 (低于此值的检测被过滤)（越大越严格）
- `--iou 0.45`: NMS IOU阈值 (用于去除重叠框) （越小越严格）

**检测结果保存在**: `runs/detect/exp<N>/`

### 5.2 精度评估

```bash
python val.py \
    --weights runs/train/exp5/weights/best.pt \
    --data coco128.yaml \
    --img 640 \
    --batch 16
```

**输出指标**:
```
Class     Images  Instances      P      R  mAP50  mAP50-95
  all        160        450  0.876  0.832  0.889     0.645
  powdery_mildew  160   90  0.912  0.867  0.923     0.689
  black_spot      160   88  0.889  0.845  0.901     0.658
  anthracnose     160   92  0.865  0.824  0.879     0.632
  spider_mite     160   95  0.854  0.801  0.865     0.611
  aphid           160   85  0.862  0.823  0.878     0.635
```

**关键指标解释**:
- `P` (Precision): 精确率 = TP / (TP + FP)
- `R` (Recall): 召回率 = TP / (TP + FN)
- `mAP50`: 在IOU=0.5时的平均精度
- `mAP50-95`: IOU从0.5到0.95的平均精度 (更严格)

**目标精度**:
- mAP50 > 0.85: 良好
- mAP50 > 0.90: 优秀

---

## 6. 模型导出 (ONNX)

### 6.1 导出ONNX模型

**关键命令** (必须使用`--rknpu`参数):

```bash
python export.py \
    --rknpu \
    --weights runs/train/exp5/weights/best.pt \
    --img 640
```

**重要说明**:
- `--rknpu`: 瑞芯微专用参数,导出3输出头ONNX
- 不加此参数会导出1输出头ONNX,无法转换为RKNN

### 6.2 验证ONNX模型结构

使用[Netron](https://netron.app/)查看ONNX模型:

```bash
# 在线查看
# 访问 https://netron.app/
# 上传 best.onnx

# 或本地安装
pip install netron
netron runs/train/exp5/weights/best.onnx
```

**正确的模型结构** (3个输出头):

```mermaid
graph LR
    A[Input<br/>1x3x640x640] --> B[YOLOv5 Backbone]
    B --> C[Output1<br/>1x255x80x80]
    B --> D[Output2<br/>1x255x40x40]
    B --> E[Output3<br/>1x255x20x20]
```

**验证要点**:
- 输入: `[1, 3, 640, 640]` (NCHW格式)
- 输出: 3个张量,形状分别为:
  - `[1, 255, 80, 80]` (大目标检测)
  - `[1, 255, 40, 40]` (中目标检测)
  - `[1, 255, 20, 20]` (小目标检测)
- 255 = (5 + 5) × 3 = 30 (每个anchor: 5个类别 + 5个bbox参数, 3个anchor)

**错误示例** (1个输出头):
```
Output: [1, 25200, 10]  # 错误!无法转RKNN
```

### 6.3 使用ONNX模型检测

```bash
python detect.py \
    --weights runs/train/exp5/weights/best.onnx \
    --source datasets/coco128/images/test/ \
    --dnn
```

**参数说明**:
- `--dnn`: 使用OpenCV DNN后端进行ONNX推理

**检测速度对比**:

| 模型格式 | 推理时间 (CPU) | 推理时间 (GPU) |
|---------|--------------|--------------|
| PT | 80ms | 15ms |
| ONNX | 120ms | 25ms |
| RKNN (NPU) | - | **28ms** |

---

## 7. 常见问题与解决方案

### 7.1 CUDA out of memory

**问题**: `RuntimeError: CUDA out of memory`

**解决方案**:
```bash
# 减小batch size
python train.py --batch 8 ...

# 减小图片尺寸
python train.py --img 416 ...

# 使用更小的模型
python train.py --weights yolov5n.pt ...
```

### 7.2 Loss不收敛

**问题**: loss始终很高,不下降

**解决方案**:
1. 检查数据集标注是否正确
2. 降低学习率: `--hyp data/hyps/hyp.scratch-low.yaml`
3. 增加训练轮数: `--epochs 200`
4. 使用预训练权重: `--weights yolov5s.pt`

### 7.3 ONNX模型输出错误

**问题**: ONNX模型只有1个输出头

**原因**: 未使用`--rknpu`参数导出

**解决方案**:
```bash
# 正确命令
python export.py --rknpu --weights best.pt
```

---

## 8. 训练流程图

```mermaid
graph TD
    A[开始训练] --> B[加载预训练权重<br/>yolov5s.pt]
    B --> C[加载数据集<br/>coco128.yaml]
    C --> D[数据增强<br/>Mosaic/MixUp/Flip]
    D --> E[前向传播<br/>计算预测值]
    E --> F[计算损失<br/>box_loss + obj_loss + cls_loss]
    F --> G[反向传播<br/>更新权重]
    G --> H{验证集评估}
    H -->|mAP提升| I[保存best.pt]
    H -->|mAP下降| J[继续训练]
    I --> K{达到epochs?}
    J --> K
    K -->|否| D
    K -->|是| L[训练完成<br/>保存last.pt]
    L --> M[导出ONNX<br/>--rknpu]
    M --> N[转换RKNN<br/>rknn-toolkit2]
    N --> O[部署到RK3588]
```

---

## 9. 模型转换流程图

```mermaid
graph LR
    A[训练完成<br/>best.pt] --> B[导出ONNX<br/>--rknpu参数]
    B --> C[验证ONNX结构<br/>3个输出头]
    C --> D[准备量化数据集<br/>dataset.txt]
    D --> E[RKNN配置<br/>target=rk3588<br/>quantize=True]
    E --> F[构建RKNN模型<br/>INT8量化]
    F --> G[导出RKNN文件<br/>.rknn]
    G --> H[上传到RK3588<br/>C++推理]
```

---

## 10. 总结

本文档详细介绍了基于airockchip/yolov5训练病虫害检测模型的完整流程,关键要点:

1. **使用airockchip/yolov5 v7.0版本**,而非官方版本
2. **导出ONNX时必须使用`--rknpu`参数**,确保3输出头结构
3. **模型仅检测5类病虫害**,不包含植物种类识别
4. **RKNN转换需要RKNN-Toolkit2 v1.6.0**,版本必须匹配
5. **量化校准数据集至少50张**,覆盖各种场景

**训练建议**:
- 数据集: 每类至少100张,总计500+张
- 训练轮数: 100-150 epochs
- 预训练权重: yolov5s.pt (平衡精度和速度)
- 图片尺寸: 640x640 (RK3588可承受)

**部署流程**:
```
PT训练 → ONNX导出(--rknpu) → RKNN转换 → RK3588推理
```

---

## 附录

### 附录A: 数据标注工具推荐

| 工具 | 特点 | 链接 |
|------|------|------|
| labelImg | 简单易用,YOLO格式 | https://github.com/tzutalin/labelImg |
| labelme | 多边形标注 | https://github.com/wkentaro/labelme |
| CVAT | 在线协作标注 | https://cvat.org/ |

### 附录B: YOLOv5目录结构

```
yolov5/
├── data/               # 数据集配置
│   ├── coco128.yaml
│   └── hyps/          # 超参数配置
├── models/            # 模型定义
│   ├── yolov5s.yaml
│   └── common.py
├── utils/             # 工具函数
├── train.py           # 训练脚本
├── val.py             # 验证脚本
├── detect.py          # 检测脚本
├── export.py          # 导出脚本
└── requirements.txt   # 依赖列表
```

### 附录C: 完整训练命令示例

```bash
# 基础训练
python train.py --img 640 --batch 16 --epochs 100 \
    --data coco128.yaml --weights yolov5s.pt

# 高级训练 (自定义超参数)
python train.py --img 640 --batch 16 --epochs 150 \
    --data coco128.yaml --weights yolov5s.pt \
    --hyp data/hyps/hyp.scratch-low.yaml \
    --patience 20 --device 0 --workers 8

# 从断点恢复训练
python train.py --resume runs/train/exp5/weights/last.pt

# 多GPU训练
python -m torch.distributed.run --nproc_per_node 2 train.py \
    --img 640 --batch 32 --epochs 100 \
    --data coco128.yaml --weights yolov5s.pt --device 0,1
```

