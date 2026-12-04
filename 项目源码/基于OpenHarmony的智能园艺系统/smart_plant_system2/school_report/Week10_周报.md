# 第10周周报 - YOLOv5模型训练
**日期**: 2025年11月10日 - 2025年11月16日

## 一、实践内容

本周完成了YOLOv5病虫害检测模型的训练工作。下载了airockchip/yolov5 v7.0版本代码,安装了PyTorch 1.13和相关依赖。修改了代码以兼容PyTorch 2.0+版本,在`torch.load()`调用处添加了`weights_only=False`参数。使用yolov5s.pt预训练权重进行迁移学习,训练参数:`--img 640 --batch 16 --epochs 100`。训练耗时约13小时,最终在验证集上达到mAP50=0.889的精度。导出了best.pt模型,并使用`--rknpu`参数转换为ONNX格式,验证了输出为3个头。

## 二、实践收获

深入理解了YOLOv5的训练流程和超参数含义。学会了使用TensorBoard查看训练曲线,监控loss下降和mAP上升趋势,判断是否过拟合。掌握了迁移学习的原理,使用COCO预训练权重可以加速收敛,提高最终精度。理解了数据增强的作用,Mosaic、MixUp等技术可以有效防止过拟合。学会了使用`python train.py`的各种参数,如`--patience`早停、`--workers`多线程加载等。

## 三、实践体会

模型训练需要好的GPU,我使用RTX 4050训练100个epoch需要一段时间,耐心等待很重要。batch size要根据显存调整,太大会OOM,太小会影响收敛速度,我选择了16作为平衡点。训练过程中要实时监控,如果loss不下降或mAP震荡,要及时调整学习率。预训练权重很关键,从头训练(scratch)精度会低10%左右。保存训练日志和模型权重,便于后期分析和对比。

## 四、遇到的问题及解决方法

**问题1**: 训练时报错:`FutureWarning: You are using torch.load with weights_only=False`。  
**解决方法**: PyTorch 2.0+版本的安全更新导致,需要在`train.py`, `utils/general.py`, `models/experimental.py`中所有`torch.load()`处添加`weights_only=False`参数。修改后警告消失,训练正常进行。

**问题2**: 训练到50 epoch时显存溢出,进程崩溃。  
**解决方法**: 分析发现是batch size设置为32太大,RTX 4050只有6GB显存无法承受。降低batch size到16,同时减小workers数量到4,训练顺利完成。学到了硬件资源的合理配置很重要。

---
**周报日期**: 第10周  
**撰写日期**: 2025年11月16日