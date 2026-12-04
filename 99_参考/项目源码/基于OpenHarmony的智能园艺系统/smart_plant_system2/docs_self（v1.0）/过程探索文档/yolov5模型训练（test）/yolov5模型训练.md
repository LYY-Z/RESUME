### 要下载瑞芯微的yolov5 7.0版本,不要用yolo官方的
yolov5-master: 训练模型、实现模型从 PT 到 ONNX 的转换
下载地址：https://github.com/airockchip/yolov5 （下载7.0版本）
![alt text](image-19.png)

### 下载rknn_model_zoo项目 
rknn_model_zoo：执行rknn_model_zoo中的py文件，进行模型转换，得到 RKNN 模型。

下载地址：https://gitcode.com/gh_mirrors/rk/rknn_model_zoo/tree （与 rknn-toolkit2 用同一版本，这里用v1.6.0版本）

### 下载rknn-toolkit2项目 
rknn-toolkit2：用来配置模型 ONNX 转 RKNN 的环境

下载地址：https://gitcode.com/gh_mirrors/rk/rknn-toolkit2/tree （与 rknn_model_zoo 用同一版本，这里用v1.6.0版本）

### 数据集放在 datasets\coco128 下
![alt text](image.png)

### 修改 data\coco128.yaml 的配置
![alt text](<屏幕截图 2025-11-03 152151.png>)

#### 修改为自制数据集的路径，以及对应类别
![alt text](image-1.png)

### 在虚拟环境下安装依赖
```bash
pip install -r requirements.txt
```
![alt text](image-2.png)

在 train.py 找到 `ckpt = torch.load(weights, map_location='cpu')`,添加参数`weights_only=False`
![alt text](image-14.png)

\utils\general.py 和 models\experimental.py 也同train.py 一样修改
![alt text](image-17.png)
![alt text](<屏幕截图 2025-11-05 150501.png>)
![alt text](image-18.png)
![alt text](<屏幕截图 2025-11-05 151056.png>)

不然会因为pytorch版本太低，报错
![alt text](image-15.png)




### 训练模型
```bash
python train.py --img 640 --batch 8 --epochs 100 --data coco128.yaml --weights yolov5s.pt --workers 4 //根据自己的电脑调整 batch 和 epochs
```
## 参数详细解释

### `--img 640`
- **作用**: 设置输入图片的尺寸
- **说明**: 将图片统一缩放到640x640像素
- **建议**: 
  - 值越大，检测精度可能越高，但显存消耗越大
  - 常用值: 320, 416, 640, 1280
  - 你的4050显卡建议使用416或640

### `--batch 16`
- **作用**: 批次大小，一次训练处理的图片数量
- **说明**: 
  - batch=16 表示每次前向传播处理16张图片
  - 影响训练速度和显存使用
- **重要**: 这是**最容易导致内存不足**的参数

### `--epochs 3`
- **作用**: 训练轮数
- **说明**: 
  - 整个训练集遍历3次
  - epoch数越多，模型训练越充分，但可能过拟合
- **建议**: 至少50-100个epoch才能有较好效果

### `--data coco128.yaml`
- **作用**: 指定数据集配置文件
- **说明**: 
  - 包含训练/验证集路径、类别数、类别名称等信息
  - coco128.yaml对应COCO数据集的128张样本

### `--weights yolov5s.pt`
- **作用**: 指定预训练权重
- **说明**: 
  - 使用在COCO数据集上预训练的yolov5s权重
  - 可以加速收敛，提高最终精度
  - 
**可修改参数，多次训练，得到最好的训练结果**
![alt text](image-7.png)
![alt text](image-8.png)
- 训练得到的 pt 模型会放在 runs\train\exp4\weights 文件夹下（不一定是exp4，看运行日志最后）

### 用 best.pt 模型检测测试数据集的图片
```bash
python detect.py --weights runs/train/exp5/weights/best.pt --source datasets/coco128/images/test/   
```
![alt text](image-12.png)

### 将训练得到的模型转换成 onnx 
```bash
python export.py --rknpu --weight runs\train\exp5\weights\best.pt
```
![alt text](image-5.png)
![alt text](image-6.png)
- 转换后的onnx模型会放在 runs\train\exp5\weights 文件夹下（不一定是exp5，看运行日志最后）

用 netron 看 onnx 模型结构
有三个输出通道，才正确
![alt text](image-16.png)

### 用 best.onnx 模型检测测试数据集的图片
```bash
python detect.py --weights runs/train/exp5/weights/best.onnx --source datasets/coco128/images/test/ --dnn
```
![alt text](image-13.png)

