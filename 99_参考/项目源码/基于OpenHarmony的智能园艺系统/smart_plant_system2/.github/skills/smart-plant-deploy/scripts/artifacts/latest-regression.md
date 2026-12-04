# Smart Plant Regression Report

- 生成时间: 2026-05-08T18:45:19
- 总体结果: PASS

## 总览

- test-tcp-connection.py: PASS
- test-websocket.py: PASS
- test-frontend-ui.py: PASS

## TCP 探活

- 端口 5000: PASS | connected
- 端口 5001: PASS | connected

## WebSocket 广播

- new system_status: PASS | system_status
- new sensor_update: PASS | sensor_update
- old sensor_update: PASS | sensor_update
- new detection_update: PASS | detection_update
- old detection_update: PASS | detection_update
- new clear detection: PASS | detection_update
- old clear detection: PASS | detection_update

## 前端守卫

- index versioned script: PASS | index.html app.js version
- agent-lab versioned script: PASS | agent-lab.html script version
- learning status rehydration guard: PASS | agent-lab.js contains system_status learning_status handling
- empty detection helper guard: PASS | agent-lab.js contains empty detection injection path
- music play protocol guard: PASS | app.js manual play sequence
- music stop protocol guard: PASS | app.js manual stop sequence
- served index page: PASS | http://127.0.0.1:8000/index.html
- served agent-lab page: PASS | http://127.0.0.1:8000/agent-lab.html
