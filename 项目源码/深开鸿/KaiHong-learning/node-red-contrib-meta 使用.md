# node-red-contrib-meta 使用

> 透传插件的协议说明详见：[《网关类设备透传插件协议》](https://alidocs.dingtalk.com/i/nodes/NZQYprEoWoQpvqKgSD5OmdewJ1waOeDk?utm_scene=person_space)

## 一、适用范围与目标

本文档适用于 node-red-contrib-meta 自定义节点包，目标是：

*   在 Node-RED 中统一管理 TSL（物模型）与地址映射（Map）
    
*   用可视化节点替代大量 function/switch 手写逻辑，并且统一调用分流、属性写入、上报与应答格式
    
*   保障云端下发配置后，重启 Node-RED 仍可恢复数据
    

## 二、部署教程

### 2.1 环境要求

*   Node.js >= 18
    
*   Node-RED >= 3.0
    
*   若部署到 KaihongOS 设备，需可用 hdc
    

### 2.2 本地部署（标准 Node-RED）

在包目录执行：

```java
npm run deploy
```

或手动安装 tgz：

```java
cd ~/.node-red
npm install /path/to/node-red-contrib-meta-0.2.3.tgz # 本文以版本 0.2.3 为例
```

### 2.3 开发板部署（KaihongOS）

在包目录执行：

```shell
npm run deploy:hdc
```

安装验证：

```shell
hdc shell "grep version /data/node-red/data/node_modules/node-red-contrib-meta/package.json"
```

### 2.4 持久化说明

从 v0.2.2 开始，Set 节点使用直接 JSON 文件持久化，不依赖 settings.js 的 contextStorage。

持久化目录（KaihongOS）：

```shell
/data/node-red/data/meta-persist/file/deviceConfigAll.json
/data/node-red/data/meta-persist/file/deviceAddressMap.json
```

## 三、节点说明

### 3.1 Set TSL Profile（meta-set-tsl-profile）

![1780640499970_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/3b6f7522-4871-4254-9644-9179ab81010a.png)

**作用：**保存 TSL 到全局变量（默认 deviceConfigAll）并持久化。

**关键点：**

*   输入触发时保存（优先 msg.fullData）
    
*   配置 Context Store=file 与 Restore On Deploy
    

**常用输入：**

*   msg.fullData：TSL JSON（字符串或对象）
    
*   msg.variableName / msg.varName：覆盖变量名
    
*   msg.contextStore：覆盖存储名
    

**示例使用：**

![1780640615623_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/aad0c41b-3510-4b05-a832-824204d3754b.png)

可导入 flow：

[请至钉钉文档查看附件《meta-set-tsl-profile.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0k2fafpc53r9n1yg&utm_scene=person_space)

在节点内可以配置 TSL 数据：

![1780640731309_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/1ec73458-0ab0-4f0c-a228-48e5856e6cc3.png)

> **注意：**应郑阳要求，此物的 TSL 数据设计为超级设备的物模型 Profile 文件，从此处获得：

> ![image.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/b3ee276b-3efd-4523-bd16-f1809aba380e.png)

### 3.2 Get TSL Profile（meta-get-tsl-profile）

![1780641006436_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/4be77dce-effe-4b91-93ab-3e3a3f41e78a.png)

**作用：**读取全局 TSL（默认 deviceConfigAll）并输出到 msg.payload。

**示例使用：**

![1780641210292_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/da39a72c-cd8c-4baf-b160-b3f98a919315.png)

可导入 flow：

[请至钉钉文档查看附件《meta-get-tsl-profile.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0k254sga7xmrr697n&utm_scene=person_space)

### 3.3 Set Device Map（meta-set-device-map）

![1780641198732_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/c673aff7-8118-44da-abe0-c68176fae2d1.png)

**作用：**保存地址映射到全局变量（默认 deviceAddressMap）并持久化。

**关键点：**

*   输入触发时保存（优先 msg.mappingData）
    
*   支持 replace / merge
    
*   配置 Context Store=file 与 Restore On Deploy
    

**常用输入：**

*   msg.mappingData：映射 JSON
    
*   msg.mergeMode：replace 或 merge
    
*   msg.variableName / msg.contextStore
    

**示例使用：**

![1780641025035_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/f229444c-377f-427a-9928-b9a7ab2d1dc2.png)

可导入 flow：

[请至钉钉文档查看附件《meta-set-device-map.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0k1sj934r62vti8mr&utm_scene=person_space)

在节点内可以配置 Map 映射数据：

映射数据由使用者自定义，如用于配置设备实际的 MAC 与平台抽象设备的 deviceId 的映射，以及如设备所属房间号等其他字段。示例如下：

```json
[
    {
        "address": "54ef4410002d1f60_L", 
        "deviceId": "2058742889906536448", 
        "productId": "2058737961599336448", 
        "note": "左灯", 
        "roomId": 101
    }, 
    {
        "address": "54ef4410002d1f60_R", 
        "deviceId": "2058742889906536444", 
        "productId": "2058737961599336448", 
        "note": "右灯", 
        "roomId": 102
    }
]
```

### 3.4 Get Device Map（meta-get-device-map）

![1780641506666_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/8dbd2522-5791-4823-8eb3-7c43215a1128.png)

**作用：**读取全局映射并输出到 msg.payload。

**示例使用：**

![1780641520643_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/79d4f55d-70be-4cef-9a49-a26d73a0575c.png)

可导入 flow：

[请至钉钉文档查看附件《meta-get-device-map.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0k1hfu7d1ag43q6k&utm_scene=person_space)

### 3.5 Report Property（meta-report-property）

![1780641823745_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/7fd9d41e-a118-4a94-95e1-ef0f8a7e2a63.png)

**作用：**组装属性上报消息，输出标准 payload/topic，节点会自动组装发布的 topic 话题。

**示例使用：**

![1780641810249_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/bbd3d452-f018-4725-a202-73cb711ab330.png)

可导入 flow：

[请至钉钉文档查看附件《meta-report-property.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0k9bx8wt3libe18v&utm_scene=person_space)

节点内可以选择需要上报属性的设备及其能力，填写能力下的属性以及属性的数据源。

![1780642109150_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/e9dbecd4-9589-4f8d-b120-b932b49b213c.png)

### 3.6 Report Event（meta-report-event）

![1780642165226_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/9968300a-d2aa-4f52-a17f-0419bc2e2a96.png)

**作用：**组装事件上报消息，输出标准 payload/topic，节点会自动组装发布的 topic 话题。

**示例使用：**

![1780642146996_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/b90c048f-8080-4ebb-ac0c-651372bdd915.png)

可导入 flow：

[请至钉钉文档查看附件《meta-report-event.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0ke1bjt3pxukws4vg&utm_scene=person_space)

节点内可以选择需要上报事件的设备及其能力，填写能力下的事件，并可添加事件的参数。

![1780642232082_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/7b3d2370-9ba5-4620-809a-de86da8fdc43.png)

### 3.7 Action Invoke（meta-action-invoke）

![1780642343991_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/2bb25979-d1dd-400b-aa49-cb3ce8e48d64.png)

**作用：**根据动作名将消息路由到不同输出口（替代 switch 和手动输入匹配方法名）。

**默认动作读取路径：**`payload.abilities[0].action`

**示例使用：**

![1780642620557_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/9524dc28-e9bf-4a39-a952-8ac15c92ca4b.png)

可导入 flow：

[请至钉钉文档查看附件《meta-action-invoke.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0kiilb65g0sxlhdu5&utm_scene=person_space)

节点内可以选择设备及其能力，节点自动生成每个方法的匹配出口。

![1780642478559_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/855c4377-89da-4b7f-a83f-7ff06614bde9.png)

### 3.8 Action Invoke Reply（meta-action-invoke-reply）

![1780642562811_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/820af9e8-673c-4140-b32e-0f074588fc7d.png)

**作用：**生成功能调用应答包（成功/失败分支常用）。

**示例使用：**

![1780642604473_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/09d25db0-6122-4eb7-b961-bf7b34de0f7a.png)

可导入 flow：

[请至钉钉文档查看附件《meta-action-invoke-reply.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0klkj430fkvaoyh12&utm_scene=person_space)

节点内可以选择设备及其能力，填写返回码和错误信息，节点会自动拼装后续的 http 路径。

![1780642720018_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/077f1a3d-3b23-4a3a-83bc-97af96ad1c71.png)

### 3.9 Property Write（meta-property-write）

![1780642884756_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/4cb12a2c-78b4-44e1-bd06-e8d4af4b8d14.png)

**作用：**按属性 key 分发写属性请求到不同输出口。

**默认属性读取路径：**`payload.abilities[0].properties`

**示例使用：**

![1780642871557_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/0ba03728-8c3d-450c-ac24-efdb7ed5cf34.png)

可导入 flow：

[请至钉钉文档查看附件《meta-property-write.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0ktqgw2k3e5fuv9cz&utm_scene=person_space)

节点内可以选择设备及其能力，节点自动生成每个属性的匹配出口。

![1780642960148_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/baa804f4-e328-4aef-a2b9-c37afd74dd77.png)

### 3.10 Property Write Reply（meta-property-write-reply）

![1780643775695_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/bc0ccce6-c7ff-4393-a899-fc249c3ab222.png)

**作用：**生成属性写入应答包。

**示例使用：**

![1780643041549_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/8763c637-e8dd-4a53-9860-9868240348d1.png)

可导入 flow：

[请至钉钉文档查看附件《meta-property-write-reply.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0kwdf3edqv1016roq&utm_scene=person_space)

节点内可以选择设备及其能力，填写返回码和错误信息，节点会自动拼装后续的 http 路径。

![1780643078807_d.png](https://alidocs.oss-cn-zhangjiakou.aliyuncs.com/res/8K4nyeZogPr13nLb/img/bacb38a5-790c-4cb0-80df-bc3bc3a04e7a.png)

## 附：雅慧会议室全流程 Flow

[请至钉钉文档查看附件《meta-yahui.json》。](https://alidocs.dingtalk.com/i/nodes/Obva6QBXJwQ0XMNzS20GYqy2Wn4qY5Pr?doc_type=wiki_doc&iframeQuery=anchorId%3DX02mq0l041z00ccrbtddrndd&utm_scene=person_space)