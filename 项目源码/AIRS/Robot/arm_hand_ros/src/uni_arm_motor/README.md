# Uni Taihu Motor

## Usage

控制左右小臂

```bash
roslaunch taihu_motor dual_forearm.launch
```

设置电机零位和ID等服务（需在电机重后使用，不可在控制左右小臂后直接使用）

```bash
roslaunch taihu_motor setup_motor.launch
```

