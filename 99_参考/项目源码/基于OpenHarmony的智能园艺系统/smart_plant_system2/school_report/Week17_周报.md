# 第17周周报 - 语音交互集成
**日期**: 2025年12月29日 - 2026年1月4日

## 一、实践内容

本周完成了语音交互功能的集成开发。在前端使用getUserMedia API调用浏览器麦克风,录制用户语音(WebM格式)。在服务器端集成了FFmpeg工具,将WebM转换为华为云ASR要求的WAV格式(16kHz单声道)。调用华为云语音识别API,将语音转换为文本。集成了智谱AI GLM-4模型,实现植物拟人化对话,根据传感器数据和病虫害检测结果生成回复。调用华为云TTS语音合成API,将AI回复转换为语音。前端接收WAV音频数据并播放,完成语音交互闭环。

## 二、实践收获

掌握了浏览器音视频API的使用,getUserMedia需要HTTPS或localhost才能调用,这是浏览器安全策略。学会了FFmpeg命令行工具的使用,能够进行音频格式转换:`ffmpeg -i input.webm -ac 1 -ar 16000 output.wav`。理解了华为云API的调用流程:IAM认证获取Token→携带Token调用业务API。学会了设计AI对话的System Prompt,让AI扮演特定角色(智能植物)并根据上下文回复。掌握了二进制音频数据在WebSocket中的传输方法。

## 三、实践体会

语音交互涉及多个环节,任何一个环节出问题都会导致整体失败,调试要逐个模块验证。浏览器安全限制很严格,getUserMedia在HTTP下无法使用,开发时要用localhost或配置HTTPS。华为云API的文档要仔细阅读,参数格式、编码方式都有严格要求。AI对话的Prompt设计很关键,好的Prompt能大幅提升回复质量。临时文件要及时清理,避免磁盘空间占满。

## 四、遇到的问题及解决方法

**问题1**: 使用局域网IP访问前端时,麦克风权限被拒绝。  
**解决方法**: 浏览器安全策略限制,getUserMedia只能在HTTPS或localhost下使用。临时解决方案:使用localhost访问,或在Chrome中设置Flag(`chrome://flags/#unsafely-treat-insecure-origin-as-secure`)将局域网IP加入白名单。正式部署时配置HTTPS证书。

**问题2**: 华为云ASR识别失败,返回"音频格式不支持"错误。  
**解决方法**: 排查发现浏览器录制的WebM格式华为云不支持,需要转换为WAV。集成FFmpeg进行格式转换,参数:`-ac 1`(单声道),`-ar 16000`(16kHz采样率),转换后识别成功。学会了使用subprocess模块调用外部程序。

---
**周报日期**: 第17周  
**撰写日期**: 2026年1月4日
